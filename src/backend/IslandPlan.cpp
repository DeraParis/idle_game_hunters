#include "backend/IslandPlan.hpp"

#include <limits>

#include "core/Parallel.hpp"

namespace {

constexpr int kAttempts = 24;          // plans drawn from one seed, until one is good enough
constexpr float kMargin = 0.79f;      // part of the half grid that the land may use
constexpr float kOutlineStep = 14;     // meters between two samples
constexpr float kCheckStep = 12;
constexpr int kMountains = 5;          // apart from each other, for the goats
constexpr float kMountainArea = 1700;  // the smallest that counts, square meters
constexpr float kRoomPerTree = 2.8f;      // fertile ground for each tree, in squares of 'min_spacing'

Vec2 polar(float angle, float distance) { return directionOf(angle) * distance; }

// The smaller of two distances, with a round joint of this size.
float softMin(float a, float b, float joint) {
    const float h = std::max(0.0f, joint - std::abs(a - b)) / joint;
    return std::min(a, b) - h * h * joint / 4;
}

}  // namespace

std::vector<bool> largestPiece(int side, const std::function<bool(size_t)>& isLand) {
    std::vector<bool> seen(size_t(side) * size_t(side)), piece(seen.size());
    std::vector<int> cells, largest;
    for (int first = 0; first < side * side; ++first) {
        if (seen[size_t(first)] || !isLand(size_t(first))) continue;
        cells.assign(1, first);
        seen[size_t(first)] = true;
        for (size_t i = 0; i < cells.size(); ++i) {
            const int cell = cells[i], x = cell % side;
            for (const int next : {x > 0 ? cell - 1 : -1, x + 1 < side ? cell + 1 : -1, cell - side, cell + side})
                if (next >= 0 && next < side * side && !seen[size_t(next)] && isLand(size_t(next))) seen[size_t(next)] = true, cells.push_back(next);
        }
        if (cells.size() > largest.size()) std::swap(cells, largest);
    }
    for (const int cell : largest) piece[size_t(cell)] = true;
    return piece;
}

IslandPlan::IslandPlan(const Parameters& p) : p_(p) {
    if (!p.terrain.varied_shapes) {
        roundIsland();
        return;
    }
    Random random(uint64_t(p.terrain.seed) * 1000u + 3);
    // Chosen once: the kinds that are harder to draw must not be rarer.
    shape_ = random.integer(0, 4);
    relief_ = random.integer(0, 3);
    float best = -1;
    uint64_t chosen = 0;
    for (int attempt = 0; attempt < kAttempts && best < 1; ++attempt) {
        const uint64_t number = random.next();
        Random own(number);
        draw(own);
        if (const float q = measure(); q > best) best = q, chosen = number;
    }
    Random own(chosen);
    draw(own);
    quality_ = best;
}

// The only shape of the first versions: a disc, with mountains everywhere.
void IslandPlan::roundIsland() {
    const auto& m = p_.mountains;
    const float radius = p_.terrain.island_radius;
    noise_ = uint32_t(p_.terrain.seed) * 1000u;
    lands_ = {{{0, 0}, radius}};
    coast_ = p_.terrain.coast_irregularity;
    hills_ = p_.terrain.hill_height;
    ridgeScale_ = m.ridge_noise_scale;
    rivers_ = p_.rivers.count;
    Random random(noise_ + 1);
    for (int i = 0; i < m.count; ++i) {
        // Best of a few candidates keeps the peaks apart from each other.
        Peak best{};
        float bestDistance = -1;
        for (int attempt = 0; attempt < 12; ++attempt) {
            const float angle = random.range(0, 2 * kPi);
            const float r = std::sqrt(random.uniform()) * m.spread * radius;
            const Peak c{{std::cos(angle) * r, std::sin(angle) * r}, m.height * (1 - m.height_variation * random.uniform()), m.radius};
            float nearest = std::numeric_limits<float>::max();
            for (const Peak& o : peaks_) nearest = std::min(nearest, std::hypot(c.top.x - o.top.x, c.top.z - o.top.z));
            if (nearest > bestDistance) best = c, bestDistance = nearest;
        }
        peaks_.push_back(best);
    }
}

void IslandPlan::draw(Random& random) {
    noise_ = uint32_t(random.next());
    coast_ = p_.terrain.coast_irregularity * random.range(0.6f, 1.3f);
    hills_ = p_.terrain.hill_height * random.range(0.5f, 1.6f);
    ridgeScale_ = p_.mountains.ridge_noise_scale * random.range(0.75f, 1.4f);
    rough_ = random.range(0.6f, 1.1f);
    rivers_ = p_.rivers.count <= 0 ? 0 : std::max(1, p_.rivers.count + random.integer(-2, 4));
    drawOutline(random);
    fitOutline(random);
    drawMountains(random);
}

void IslandPlan::drawOutline(Random& random) {
    const float size = p_.terrain.island_radius;
    lands_.clear(), bays_.clear();
    joint_ = size * random.range(0.12f, 0.35f);
    warp_ = size * random.range(0.1f, 0.3f);
    const float turn = random.range(0, 2 * kPi);
    switch (shape_) {
        case 0:  // one block, with capes
            lands_.push_back({{0, 0}, size * 0.8f});
            for (int i = random.integer(1, 4); i > 0; --i)
                lands_.push_back({polar(random.range(0, 2 * kPi), size * random.range(0.6f, 0.95f)), size * random.range(0.2f, 0.45f)});
            break;
        case 1: {  // long, straight or bent like a moon
            const float bend = random.range(-0.62f, 0.62f);
            Vec2 at{0, 0};
            for (int i = 0; i < 6; ++i) {
                lands_.push_back({at, size * random.range(0.34f, 0.55f)});
                at = at + polar(turn + bend * float(i), size * 0.42f);
            }
            break;
        }
        case 2: {  // a star
            const int arms = random.integer(3, 5);
            lands_.push_back({{0, 0}, size * random.range(0.35f, 0.5f)});
            for (int arm = 0; arm < arms; ++arm) {
                const float angle = turn + 2 * kPi * (float(arm) + random.range(-0.25f, 0.25f)) / float(arms), reach = random.range(0.75f, 1.2f);
                for (const float part : {0.5f, 1.0f})
                    lands_.push_back({polar(angle, size * reach * part), size * random.range(0.22f, 0.36f)});
            }
            break;
        }
        case 3: {  // two or three lands and the narrow necks between them
            const int parts = random.integer(2, 3);
            for (int i = 0; i < parts; ++i)
                lands_.push_back({polar(turn + 2 * kPi * float(i) / float(parts) + random.range(-0.3f, 0.3f), size * random.range(0.62f, 0.85f)), size * random.range(0.42f, 0.65f)});
            for (int i = 1; i < parts; ++i)
                for (const float part : {0.3f, 0.5f, 0.7f})
                    lands_.push_back({lands_[0].center * (1 - part) + lands_[size_t(i)].center * part, size * 0.2f});
            break;
        }
        default:  // anything: lands that touch each other
            lands_.push_back({{0, 0}, size * random.range(0.35f, 0.6f)});
            for (int i = random.integer(4, 8); i > 0; --i) {
                const Disc from = lands_[random.next() % lands_.size()];
                lands_.push_back({from.center + polar(random.range(0, 2 * kPi), from.radius), size * random.range(0.2f, 0.5f)});
            }
    }
    for (int i = random.integer(0, 3); i > 0; --i) {  // the sea bites into the coast
        const float angle = random.range(0, 2 * kPi);
        float shore = 2 * size;
        while (shore > 0 && outline(polar(angle, shore)) < 0) shore -= 10;
        bays_.push_back({polar(angle, shore), size * random.range(0.12f, 0.34f)});
    }
}

// Meters to the shore in the plan, before it is centered and scaled.
float IslandPlan::outline(Vec2 p) const {
    const auto& t = p_.terrain;
    const Vec2 place = p;
    if (warp_ > 0) {
        const float scale = t.island_radius * 0.8f;
        p = p + Vec2{fbm(place.x / scale, place.z / scale, noise_ + 40, 2), fbm(place.x / scale, place.z / scale, noise_ + 50, 2)} * (2 * warp_);
    }
    float out = length(p - lands_[0].center) - lands_[0].radius;
    for (size_t i = 1; i < lands_.size(); ++i) out = softMin(out, length(p - lands_[i].center) - lands_[i].radius, joint_);
    for (const Disc& bay : bays_) out = -softMin(-out, length(p - bay.center) - bay.radius, joint_ * 0.3f);
    return fbm(place.x / t.coast_noise_scale, place.z / t.coast_noise_scale, noise_ + 10, 5) * coast_ * t.island_radius - out;
}

// Whatever its shape, the land has about the area of a disc of 'island_radius', if it can fit in the grid.
void IslandPlan::fitOutline(Random& random) {
    center_ = {0, 0};
    scale_ = 1;
    const float size = p_.terrain.island_radius;
    const int side = int(5 * size / kOutlineStep);
    std::vector<uint8_t> land(size_t(side) * size_t(side));
    const auto at = [&](int i) { return (float(i) - float(side - 1) / 2) * kOutlineStep; };
    parallelRows(side, [&](int j) {
        for (int i = 0; i < side; ++i) land[size_t(j) * size_t(side) + size_t(i)] = outline({at(i), at(j)}) > 0;
    });
    const std::vector<bool> main = largestPiece(side, [&](size_t k) { return land[k] != 0; });
    int cells = 0, west = side, east = 0, north = side, south = 0;
    for (int j = 0; j < side; ++j)
        for (int i = 0; i < side; ++i)
            if (main[size_t(j) * size_t(side) + size_t(i)]) {
                ++cells;
                west = std::min(west, i), east = std::max(east, i);
                north = std::min(north, j), south = std::max(south, j);
            }
    if (cells == 0) return;  // the plan will be refused
    center_ = {(at(west) + at(east)) / 2, (at(north) + at(south)) / 2};
    const float wanted = kPi * size * size * random.range(0.88f, 1.05f), area = float(cells) * kOutlineStep * kOutlineStep;
    const float reach = float(std::max(east - west, south - north) + 1) * kOutlineStep / 2;
    scale_ = std::min(std::sqrt(wanted / area), p_.terrain.size / 2 * kMargin / reach);
    area_ = area * scale_ * scale_;
}

float IslandPlan::inland(float x, float z) const {
    return outline({x / scale_ + center_.x, z / scale_ + center_.z}) * scale_;
}

Vec2 IslandPlan::randomPlace(Random& random) const {
    const float half = p_.terrain.size / 2 * kMargin;
    Vec2 best{};
    float deepest = -std::numeric_limits<float>::max();
    for (int attempt = 0; attempt < 40; ++attempt) {
        const Vec2 place{random.range(-half, half), random.range(-half, half)};
        const float depth = inland(place.x, place.z);
        if (depth > p_.mountains.radius * 0.7f) return place;
        if (depth > deepest) deepest = depth, best = place;
    }
    return best;
}

bool IslandPlan::addPeak(Vec2 top, float height, float radius) {
    if (inland(top.x, top.z) < p_.mountains.radius * 0.45f) return false;
    peaks_.push_back({top, height, radius});
    return true;
}

// A line of peaks that bends slowly, and turns back at the shore.
void IslandPlan::addRange(Random& random, size_t limit, float radius, float height) {
    const auto& m = p_.mountains;
    Vec2 at = randomPlace(random);
    float angle = random.range(0, 2 * kPi), bend = random.range(-0.25f, 0.25f);
    for (int step = 0; step < 40 && peaks_.size() < limit; ++step) {
        const Vec2 side = polar(angle + kPi / 2, radius * random.range(-0.25f, 0.25f));
        const bool placed = addPeak(at + side, height * (1 - m.height_variation * random.uniform()), radius * random.range(0.8f, 1.15f));
        if (!placed) angle += random.range(1.0f, 2.2f) * (bend < 0 ? -1.0f : 1.0f);
        bend = std::clamp(bend + random.range(-0.12f, 0.12f), -0.35f, 0.35f);
        angle += bend;
        at = at + polar(angle, radius * random.range(0.6f, 0.9f));
    }
}

void IslandPlan::drawMountains(Random& random) {
    const auto& m = p_.mountains;
    peaks_.clear();
    if (m.count <= 0) return;
    const float height = m.height * random.range(0.85f, 1.0f);  // never above mountains.height: the birds fly under it
    const size_t count = size_t(std::max(1.0f, float(m.count) * 0.9f * std::min(1.0f, area_ / (kPi * p_.terrain.island_radius * p_.terrain.island_radius)) * random.range(0.75f, 1.1f)));
    const auto alone = [&] {
        Vec2 best{};
        float farthest = -1;
        for (int attempt = 0; attempt < 6; ++attempt) {
            const Vec2 place = randomPlace(random);
            float nearest = std::numeric_limits<float>::max();
            for (const Peak& o : peaks_) nearest = std::min(nearest, length(place - o.top) - o.radius);
            if (nearest > farthest) best = place, farthest = nearest;
        }
        addPeak(best, height * (1 - 1.5f * m.height_variation * random.uniform()), m.radius * random.range(0.75f, 1.1f));
    };
    const size_t lonely = relief_ == 3 ? 0 : 5;  // some mountains apart, whatever the relief: goats live on several
    switch (relief_) {
        case 0:  // one to three ranges
            for (int i = random.integer(1, 3), left = i; left > 0; --left)
                addRange(random, std::max<size_t>(1, count * size_t(i - left + 1) / size_t(i)), m.radius * random.range(0.9f, 1.2f), height);
            break;
        case 1:  // one to three groups of peaks, with plains between them
            for (int i = random.integer(1, 3), left = i; left > 0; --left) {
                const Vec2 middle = randomPlace(random);
                const size_t limit = count * size_t(i - left + 1) / size_t(i);
                const float spread = m.radius * std::sqrt(float(count) / float(i)) * 0.62f;
                for (int attempt = 0; attempt < 200 && peaks_.size() < limit; ++attempt)
                    addPeak(middle + polar(random.range(0, 2 * kPi), spread * std::sqrt(random.uniform())),
                            height * (1 - m.height_variation * random.uniform()), m.radius * random.range(0.8f, 1.2f));
            }
            break;
        case 2: {  // a great mountain above the others
            const Vec2 middle = randomPlace(random);
            const float radius = m.radius * random.range(2, 2.7f);
            addPeak(middle, m.height, radius);
            for (int i = 0; i < 5; ++i)
                addPeak(middle + polar(random.range(0, 2 * kPi), radius * random.range(0.25f, 0.6f)), height * random.range(0.6f, 0.95f), m.radius);
            for (size_t i = count / 3; i > 0; --i) alone();
            break;
        }
        default:  // scattered
            for (int attempt = 0; attempt < 200 && peaks_.size() < count; ++attempt) alone();
    }
    for (size_t i = 0; i < lonely; ++i) alone();
}

float IslandPlan::height(float x, float z) const {
    const auto& t = p_.terrain;
    const auto& m = p_.mountains;
    // Always sink into the sea before the edge of the grid.
    const float edge = std::max(std::abs(x), std::abs(z)) / (t.size / 2);
    // Counted in shore widths, so beaches look the same on any size of island.
    const float shores = mix(inland(x, z) / t.island_radius, -1.0f, smoothstep(0.85f, 1.0f, edge)) * (t.island_radius / t.shore_width);
    if (shores < 0) return t.sea_level - t.sea_depth * (1 - std::exp(shores * 1.2f));

    float h = t.plains_height * (1 - std::exp(-shores));
    h += hills_ * smoothstep(0, 1.75f, shores) * (0.5f + fbm(x / t.hill_noise_scale, z / t.hill_noise_scale, noise_ + 20, 4));
    float mountain = 0;
    const float bent = rough_ > 0 ? 1 + rough_ * fbm(x / m.radius, z / m.radius, noise_ + 60, 3) : 1;
    for (const Peak& peak : peaks_) {
        const float falloff = std::max(0.0f, 1 - std::hypot(x - peak.top.x, z - peak.top.z) / peak.radius * bent);
        mountain = std::max(mountain, peak.height * falloff * falloff * (3 - 2 * falloff));
    }
    if (mountain > 0)
        h += mountain * (1 - m.ridge_strength + m.ridge_strength * ridged(x / ridgeScale_, z / ridgeScale_, noise_ + 30, 5)) * smoothstep(0, 1.5f, shores);
    return t.sea_level + h;
}

float IslandPlan::measure() const {
    const auto& trees = p_.trees;
    const int side = int(p_.terrain.size / kCheckStep);
    struct Sample { float altitude, slope; };
    std::vector<Sample> samples(size_t(side) * size_t(side));
    parallelRows(side, [&](int j) {
        for (int i = 0; i < side; ++i) {
            const float x = (float(i) + 0.5f) * kCheckStep - p_.terrain.size / 2, z = (float(j) + 0.5f) * kCheckStep - p_.terrain.size / 2;
            const float h = height(x, z);
            const float slope = h > p_.terrain.sea_level ? std::hypot(height(x + 2, z) - h, height(x, z + 2) - h) / 2 : 0;
            samples[size_t(j) * size_t(side) + size_t(i)] = {h - p_.terrain.sea_level, std::atan(slope) * 180 / kPi};
        }
    });
    int land = 0, fertile = 0, high = 0, largest = 0;
    float top = 0;
    const std::vector<bool> main = largestPiece(side, [&](size_t k) { return samples[k].altitude > 0.6f; });
    std::vector<uint8_t> walkable(samples.size()), heights(samples.size());
    for (size_t k = 0; k < samples.size(); ++k) {
        if (!main[k]) continue;  // it will sink
        const auto [altitude, slope] = samples[k];
        land += altitude > 0;
        fertile += altitude >= trees.min_height_above_sea && altitude <= trees.max_height_above_sea && slope <= trees.max_slope_degrees;
        walkable[k] = altitude > 0 && slope <= p_.creatures.max_slope;
        heights[k] = walkable[k] && altitude >= p_.goats.mountain_height;
        high += heights[k];
        top = std::max(top, altitude);
    }
    // Visits each piece of ground that is connected on foot.
    const auto pieces = [&](std::vector<uint8_t> left, const auto& visit) {
        std::vector<int> cells;
        for (int first = 0; first < side * side; ++first) {
            if (!left[size_t(first)]) continue;
            cells.assign(1, first);
            left[size_t(first)] = 0;
            for (size_t i = 0; i < cells.size(); ++i)
                for (const int next : {cells[i] - 1, cells[i] + 1, cells[i] - side, cells[i] + side})
                    if (next >= 0 && next < side * side && left[size_t(next)]) left[size_t(next)] = 0, cells.push_back(next);
            visit(int(cells.size()));
        }
    };
    int mountains = 0;
    pieces(walkable, [&](int size) { largest = std::max(largest, size); });
    pieces(heights, [&](int size) { mountains += float(size) * kCheckStep * kCheckStep >= kMountainArea; });
    const float cell = kCheckStep * kCheckStep, disc = kPi * p_.terrain.island_radius * p_.terrain.island_radius;
    const float wantedTrees = float(trees.plain_tree_count + trees.fruit_tree_count);
    float q = float(fertile) * cell / std::max(1.0f, wantedTrees * trees.min_spacing * trees.min_spacing * kRoomPerTree);
    q = std::min(q, float(land) * cell / (disc * 0.48f));
    q = std::min(q, float(largest) / std::max(1.0f, float(land) * 0.66f));
    if (p_.mountains.count > 0) {
        q = std::min(q, float(high) * cell / (disc * 0.05f));
        q = std::min(q, float(mountains) / std::min(kMountains, p_.mountains.count));
        q = std::min(q, top / std::min(p_.colors.snow_height + 6, p_.mountains.height * 0.9f));
    }
    return q;
}
