#include "backend/Paths.hpp"

#include <limits>
#include <queue>

#include "core/Parallel.hpp"

namespace {

struct Direction { int x, z; };
constexpr Direction kDirections[] = {{1, 0}, {0, 1}, {1, 1}, {-1, 1}, {-1, 0}, {0, -1}, {-1, -1}, {1, -1}};
constexpr int kDirectionCount = 8;
constexpr float kAvoidCost = 1.5f;
constexpr float kShore = 0.4f;  // above the sea: feet stay dry

float linkLength(int direction) { return kDirections[direction].x && kDirections[direction].z ? 1.414f : 1.0f; }

using Open = std::pair<float, int>;  // cost, cell
using OpenQueue = std::priority_queue<Open, std::vector<Open>, std::greater<>>;

}  // namespace

Paths::Paths(const Terrain& terrain, float seaLevel, float maxSlopeDegrees)
    : terrain_(terrain), seaLevel_(seaLevel), half_(terrain.size() / 2), size_(int(terrain.size() / kSpacing)),
      links_(size_t(size_) * size_t(size_)), regions_(links_.size()) {
    const float rise = 2 * std::tan(radians(maxSlopeDegrees));  // over two meters
    maxRise_ = rise * rise;

    std::vector<uint8_t> walkable(links_.size());
    parallelRows(size_, [&](int z) {
        for (int x = 0; x < size_; ++x) walkable[size_t(z * size_ + x)] = isWalkable(center(z * size_ + x));
    });
    parallelRows(size_, [&](int z) {
        for (int x = 0; x < size_; ++x)
            for (int d = 0; d < kDirectionCount; ++d) {
                const int cell = z * size_ + x, nx = x + kDirections[d].x, nz = z + kDirections[d].z;
                if (nx < 0 || nz < 0 || nx >= size_ || nz >= size_) continue;
                const int other = nz * size_ + nx;
                if (walkable[size_t(cell)] && walkable[size_t(other)] && isLineWalkable(center(cell), center(other)))
                    links_[size_t(cell)] = uint8_t(links_[size_t(cell)] | (1 << d));
            }
    });
    findRegions();
}

bool Paths::isWalkable(Vec2 p) const {
    if (std::max(std::abs(p.x), std::abs(p.z)) > half_ - 5) return false;
    if (terrain_.surface(p.x, p.z) < seaLevel_ + kShore) return false;
    const float dx = terrain_.surface(p.x + 1, p.z) - terrain_.surface(p.x - 1, p.z);
    const float dz = terrain_.surface(p.x, p.z + 1) - terrain_.surface(p.x, p.z - 1);
    return dx * dx + dz * dz < maxRise_;
}

bool Paths::isLineWalkable(Vec2 from, Vec2 to) const {
    const int steps = int(std::ceil(length(to - from) - 0.01f));
    for (int i = 1; i < steps; ++i)
        if (!isWalkable(from + (to - from) * (float(i) / float(steps)))) return false;
    return true;
}

bool Paths::isLineDry(Vec2 from, Vec2 to) const {
    const int steps = int(std::ceil(length(to - from)));
    for (int i = 1; i < steps; ++i) {
        const Vec2 p = from + (to - from) * (float(i) / float(steps));
        if (terrain_.surface(p.x, p.z) <= seaLevel_) return false;
    }
    return true;
}

int Paths::next(int cell, int direction) const {
    return cell + kDirections[direction].z * size_ + kDirections[direction].x;
}

std::optional<int> Paths::nearestCell(Vec2 point, int region, bool onFoot) const {
    const int reach = onFoot ? 2 : 10;  // in cells
    const int x = int((point.x + half_) / kSpacing), z = int((point.z + half_) / kSpacing);
    std::optional<int> nearest;
    float best = std::numeric_limits<float>::max();
    for (int nz = std::max(0, z - reach); nz <= std::min(size_ - 1, z + reach); ++nz)
        for (int nx = std::max(0, x - reach); nx <= std::min(size_ - 1, x + reach); ++nx) {
            const int cell = nz * size_ + nx;
            const float distance = length(center(cell) - point);
            if (distance >= best || links_[size_t(cell)] == 0 || (region != 0 && regions_[size_t(cell)] != region) ||
                !(onFoot ? isLineWalkable(point, center(cell)) : isLineDry(point, center(cell))))
                continue;
            best = distance;
            nearest = cell;
        }
    return nearest;
}

void Paths::findRegions() {
    std::vector<int> largest;
    int region = 0;
    for (int first = 0; first < int(links_.size()); ++first) {
        if (links_[size_t(first)] == 0 || regions_[size_t(first)] != 0) continue;
        regions_[size_t(first)] = ++region;
        std::vector<int> cells{first};
        for (size_t i = 0; i < cells.size(); ++i)
            for (int d = 0; d < kDirectionCount; ++d) {
                const int cell = cells[i];
                if (!(links_[size_t(cell)] & (1 << d))) continue;
                const int other = next(cell, d);
                if (regions_[size_t(other)] != 0) continue;
                regions_[size_t(other)] = region;
                cells.push_back(other);
            }
        if (cells.size() <= largest.size()) continue;
        largest = std::move(cells);
        mainRegion_ = region;
    }
    for (const int cell : largest) mainLand_.push_back(center(cell));
}

PathSearch::PathSearch(const Paths& paths)
    : paths_(paths), costs_(paths.links_.size()), previous_(paths.links_.size()), stamps_(paths.links_.size()) {}

std::deque<Vec2> PathSearch::find(Vec2 from, Vec2 to, const std::function<bool(Vec2)>& avoid,
                                  const std::function<bool(Vec2)>& allowed) {
    const auto goal = paths_.nearestCell(to, 0, true);
    if (!goal) return {};
    // From a small ledge without any way out, one climbs to the nearest place that leads to the goal.
    const int region = paths_.regions_[size_t(*goal)];
    auto start = paths_.nearestCell(from, region, true);
    if (!start) start = paths_.nearestCell(from, region, false);
    if (!start) return {};

    // Not all the known ground when there is no known way.
    const float longest = allowed ? 5 * length(to - from) + 200 : std::numeric_limits<float>::max();
    ++search_;
    OpenQueue open;
    const auto reach = [&](int cell, int previous, float cost) {
        stamps_[size_t(cell)] = search_;
        costs_[size_t(cell)] = cost;
        previous_[size_t(cell)] = previous;
        // Slightly in favour of the cells near the goal: much faster, for a path almost as short.
        open.push({cost + 1.3f * length(to - paths_.center(cell)), cell});
    };
    reach(*start, -1, 0);
    while (!open.empty()) {
        const int cell = open.top().second;
        open.pop();
        if (cell == *goal) return straighten(from, to, *goal, allowed);
        for (int d = 0; d < kDirectionCount; ++d) {
            if (!(paths_.links_[size_t(cell)] & (1 << d))) continue;
            const int next = paths_.next(cell, d);
            if (allowed && next != *goal && !allowed(paths_.center(next))) continue;
            float cost = costs_[size_t(cell)] + linkLength(d) * Paths::kSpacing;
            if (avoid && avoid(paths_.center(next))) cost += kAvoidCost * Paths::kSpacing;
            if (cost > longest) continue;
            if (stamps_[size_t(next)] != search_ || cost < costs_[size_t(next)] - 0.01f) reach(next, cell, cost);
        }
    }
    return {};
}

std::optional<Vec2> PathSearch::findBest(Vec2 from, float effort, float highest, const std::function<bool(Vec2)>& allowed,
                                         const std::function<float(Vec2)>& value) {
    auto start = paths_.nearestCell(from, paths_.mainRegion_, true);
    if (!start) start = paths_.nearestCell(from, paths_.mainRegion_, false);
    if (!start) return std::nullopt;

    ++search_;
    OpenQueue open;
    const auto reach = [&](int cell, float cost) {
        stamps_[size_t(cell)] = search_;
        costs_[size_t(cell)] = cost;
        open.push({cost, cell});
    };
    reach(*start, 0);
    std::optional<Vec2> found;
    float best = 0;
    while (!open.empty()) {
        const auto [cost, cell] = open.top();
        open.pop();
        if (cost > costs_[size_t(cell)]) continue;  // reached by a shorter way since
        if (highest / (cost + effort) <= best) break;
        // One place out of four is enough.
        if ((cell % paths_.size_) % 2 == 0 && (cell / paths_.size_) % 2 == 0) {
            const float score = value(paths_.center(cell)) / (cost + effort);
            if (score > best) best = score, found = paths_.center(cell);
        }
        for (int d = 0; d < kDirectionCount; ++d) {
            if (!(paths_.links_[size_t(cell)] & (1 << d))) continue;
            const int next = paths_.next(cell, d);
            const float nextCost = cost + linkLength(d) * Paths::kSpacing;
            if (stamps_[size_t(next)] == search_ && nextCost >= costs_[size_t(next)] - 0.01f) continue;
            if (allowed(paths_.center(next))) reach(next, nextCost);
        }
    }
    return found;
}

// Removes the points that can be skipped by walking straight.
std::deque<Vec2> PathSearch::straighten(Vec2 from, Vec2 to, int goal, const std::function<bool(Vec2)>& allowed) const {
    const auto isLineAllowed = [&](Vec2 a, Vec2 b) {
        const int steps = allowed ? int(length(b - a) / checkStep_) : 0;
        for (int i = 1; i < steps; ++i)
            if (!allowed(a + (b - a) * (float(i) / float(steps)))) return false;
        return true;
    };
    std::deque<Vec2> points{to};
    for (int cell = goal; cell >= 0; cell = previous_[size_t(cell)]) points.push_front(paths_.center(cell));
    std::deque<Vec2> path;
    Vec2 current = from;
    for (size_t i = 0; i + 1 < points.size(); ++i) {
        if (paths_.isLineWalkable(current, points[i + 1]) && isLineAllowed(current, points[i + 1])) continue;
        current = points[i];
        path.push_back(current);
    }
    path.push_back(to);
    return path;
}
