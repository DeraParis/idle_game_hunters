#include "backend/Terrain.hpp"

#include <functional>
#include <limits>
#include <queue>

#include "core/Parallel.hpp"

namespace {

// Real-Time Collision Detection (Ericson), 5.1.5.
Vec3 closestPointOnTriangle(Vec3 p, Vec3 a, Vec3 b, Vec3 c) {
    const Vec3 ab = b - a, ac = c - a, ap = p - a;
    const float d1 = dot(ab, ap), d2 = dot(ac, ap);
    if (d1 <= 0 && d2 <= 0) return a;
    const Vec3 bp = p - b;
    const float d3 = dot(ab, bp), d4 = dot(ac, bp);
    if (d3 >= 0 && d4 <= d3) return b;
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) return a + ab * (d1 / (d1 - d3));
    const Vec3 cp = p - c;
    const float d5 = dot(ab, cp), d6 = dot(ac, cp);
    if (d6 >= 0 && d5 <= d6) return c;
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) return a + ac * (d2 / (d2 - d6));
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0)
        return b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
    const float inv = 1 / (va + vb + vc);
    return a + ab * (vb * inv) + ac * (vc * inv);
}

}  // namespace

Terrain::Terrain(const Parameters& p)
    : n_(p.terrain.cells_per_side + 1),
      size_(p.terrain.size),
      cell_(p.terrain.size / float(p.terrain.cells_per_side)),
      heights_(size_t(n_) * size_t(n_)),
      riverDistance_(heights_.size(), std::numeric_limits<float>::max()),
      riverLevel_(heights_.size()),
      seaLevel_(p.terrain.sea_level) {
    raiseIsland(p);
    traceRivers(p);
    carveRivers(p);
}

void Terrain::raiseIsland(const Parameters& p) {
    const auto& t = p.terrain;
    const auto& m = p.mountains;
    const uint32_t seed = uint32_t(t.seed) * 1000u;

    struct Peak { float x, z, height; };
    std::vector<Peak> peaks;
    Random random(seed + 1);
    for (int i = 0; i < m.count; ++i) {
        // Best of a few candidates keeps the peaks apart from each other.
        Peak best{};
        float bestDistance = -1;
        for (int attempt = 0; attempt < 12; ++attempt) {
            const float angle = random.range(0, 2 * kPi);
            const float r = std::sqrt(random.uniform()) * m.spread * t.island_radius;
            const Peak c{std::cos(angle) * r, std::sin(angle) * r,
                         m.height * (1 - m.height_variation * random.uniform())};
            float nearest = std::numeric_limits<float>::max();
            for (const Peak& o : peaks) nearest = std::min(nearest, std::hypot(c.x - o.x, c.z - o.z));
            if (nearest > bestDistance) best = c, bestDistance = nearest;
        }
        peaks.push_back(best);
    }

    parallelRows(n_, [&](int j) {
        for (int i = 0; i < n_; ++i) {
            const float x = i * cell_ - size_ / 2, z = j * cell_ - size_ / 2;
            // 'inland' is 0 on the shoreline, positive on land, negative at sea.
            const float coast = fbm(x / t.coast_noise_scale, z / t.coast_noise_scale, seed + 10, 5);
            float inland = 1 - std::hypot(x, z) / t.island_radius + coast * t.coast_irregularity;
            // Always sink into the sea before the edge of the grid.
            const float edge = std::max(std::abs(x), std::abs(z)) / (size_ / 2);
            inland = mix(inland, -1.0f, smoothstep(0.85f, 1.0f, edge));

            // Counted in shore widths, so beaches look the same on any size of island.
            inland *= t.island_radius / t.shore_width;

            float h;
            if (inland < 0) {
                h = -t.sea_depth * (1 - std::exp(inland * 1.2f));
            } else {
                h = t.plains_height * (1 - std::exp(-inland));
                h += t.hill_height * smoothstep(0, 1.75f, inland) *
                     (0.5f + fbm(x / t.hill_noise_scale, z / t.hill_noise_scale, seed + 20, 4));
                float mountain = 0;
                for (const Peak& peak : peaks) {
                    const float d = std::hypot(x - peak.x, z - peak.z) / m.radius;
                    const float falloff = std::max(0.0f, 1 - d);
                    mountain = std::max(mountain, peak.height * falloff * falloff * (3 - 2 * falloff));
                }
                const float ridge = mountain <= 0 ? 0 :
                    ridged(x / m.ridge_noise_scale, z / m.ridge_noise_scale, seed + 30, 5);
                h += mountain * (1 - m.ridge_strength + m.ridge_strength * ridge) *
                     smoothstep(0, 1.5f, inland);
            }
            heights_[index(i, j)] = t.sea_level + h;
        }
    });
}

// Flood inland from the sea, always through the lowest open cell. Each cell remembers
// where the flood came from, so following those links leads water back to the sea.
void Terrain::traceRivers(const Parameters& p) {
    const auto& r = p.rivers;
    const float sea = p.terrain.sea_level;
    if (r.count <= 0) return;

    constexpr int kUnvisited = -2, kSea = -1;
    std::vector<int> downstream(heights_.size(), kUnvisited);
    using Node = std::pair<float, int>;
    std::priority_queue<Node, std::vector<Node>, std::greater<>> open;
    std::vector<int> sources;
    for (int k = 0; k < int(heights_.size()); ++k) {
        if (heights_[size_t(k)] <= sea) {
            downstream[size_t(k)] = kSea;
            // Only the shoreline can flood the land; the open sea would just fill the queue.
            const int i = k % n_, j = k / n_;
            if (std::max({at(i - 1, j), at(i + 1, j), at(i, j - 1), at(i, j + 1)}) > sea)
                open.push({heights_[size_t(k)], k});
        } else if (heights_[size_t(k)] >= sea + r.min_source_height) {
            sources.push_back(k);
        }
    }
    while (!open.empty()) {
        const auto [level, k] = open.top();
        open.pop();
        const int i = k % n_, j = k / n_;
        for (int dj = -1; dj <= 1; ++dj)
            for (int di = -1; di <= 1; ++di) {
                if (i + di < 0 || i + di >= n_ || j + dj < 0 || j + dj >= n_) continue;
                const size_t next = index(i + di, j + dj);
                if (downstream[next] != kUnvisited) continue;
                downstream[next] = k;
                open.push({std::max(level, heights_[next]), int(next)});
            }
    }

    Random random(uint64_t(p.terrain.seed) * 1000u + 2);
    for (int attempt = 0; attempt < 600 && int(rivers_.size()) < r.count && !sources.empty(); ++attempt) {
        River river;
        int k = sources[random.next() % sources.size()];
        while (k >= 0) {
            river.push_back({(k % n_) * cell_ - size_ / 2, (k / n_) * cell_ - size_ / 2, 0, 0});
            if (heights_[size_t(k)] <= sea) break;
            k = downstream[size_t(k)];
        }
        if (river.size() < 8) continue;

        // Round off the grid steps, keeping both ends in place.
        for (int pass = 0; pass < 12; ++pass) {
            River smooth = river;
            for (size_t s = 1; s + 1 < river.size(); ++s) {
                smooth[s].x = (river[s - 1].x + 2 * river[s].x + river[s + 1].x) / 4;
                smooth[s].z = (river[s - 1].z + 2 * river[s].z + river[s + 1].z) / 4;
            }
            river = std::move(smooth);
        }
        float total = 0;
        for (size_t s = 1; s < river.size(); ++s)
            total += std::hypot(river[s].x - river[s - 1].x, river[s].z - river[s - 1].z);
        if (total < r.min_length) continue;

        bool crowded = false;
        for (const River& other : rivers_)  // points are about a cell apart: every 4th is enough
            for (size_t a = 0; a < other.size() && !crowded; a += 4)
                for (size_t b = 0; b < river.size() && !crowded; b += 4)
                    crowded = std::hypot(other[a].x - river[b].x, other[a].z - river[b].z) < r.min_spacing;
        if (crowded) continue;

        // Water only ever goes down.
        float level = std::numeric_limits<float>::max();
        for (size_t s = 0; s < river.size(); ++s) {
            const float t = float(s) / float(river.size() - 1);
            level = std::min(level, height(river[s].x, river[s].z) - r.bank_height);
            river[s].waterLevel = std::max(level, sea + 0.03f);
            // The first meters widen from a trickle, so the spring has no blunt end.
            const float width = mix(r.source_half_width, r.mouth_half_width, t);
            river[s].halfWidth = std::max(width * smoothstep(0, 12, float(s) * cell_),
                                          0.75f * cell_);  // narrower would slip between vertices
        }
        for (int pass = 0; pass < 10; ++pass)
            for (size_t s = 1; s + 1 < river.size(); ++s)
                river[s].waterLevel = (river[s - 1].waterLevel + river[s + 1].waterLevel) / 2;
        rivers_.push_back(std::move(river));
    }
}

void Terrain::carveRivers(const Parameters& p) {
    const auto& r = p.rivers;
    const float sea = p.terrain.sea_level;
    const float leveeWidth = r.bank_width * 1.5f;
    const float reach = std::max(r.source_half_width, r.mouth_half_width) + r.bank_width + leveeWidth +
                        std::max(0.0f, p.trees.river_clearance);
    std::vector<float>& level = riverLevel_;
    std::vector<float> halfWidth(heights_.size());

    // Nearest river segment for every vertex around the rivers.
    for (const River& river : rivers_)
        for (size_t s = 0; s + 1 < river.size(); ++s) {
            const RiverPoint &a = river[s], &b = river[s + 1];
            const float dx = b.x - a.x, dz = b.z - a.z, len2 = std::max(dx * dx + dz * dz, 1e-6f);
            const auto grid = [&](float v) { return int(std::floor((v + size_ / 2) / cell_)); };
            const int i0 = std::max(0, grid(std::min(a.x, b.x) - reach));
            const int i1 = std::min(n_ - 1, grid(std::max(a.x, b.x) + reach) + 1);
            const int j0 = std::max(0, grid(std::min(a.z, b.z) - reach));
            const int j1 = std::min(n_ - 1, grid(std::max(a.z, b.z) + reach) + 1);
            for (int j = j0; j <= j1; ++j)
                for (int i = i0; i <= i1; ++i) {
                    const float x = i * cell_ - size_ / 2, z = j * cell_ - size_ / 2;
                    const float t = std::clamp(((x - a.x) * dx + (z - a.z) * dz) / len2, 0.0f, 1.0f);
                    const float w = mix(a.halfWidth, b.halfWidth, t);
                    const float d = std::hypot(x - a.x - dx * t, z - a.z - dz * t) - w;
                    const size_t k = index(i, j);
                    if (d >= riverDistance_[k]) continue;
                    riverDistance_[k] = d;
                    halfWidth[k] = w;
                    level[k] = mix(a.waterLevel, b.waterLevel, t);
                }
        }

    for (size_t k = 0; k < heights_.size(); ++k) {
        const float d = riverDistance_[k];
        if (d > r.bank_width + leveeWidth) continue;
        const float ground = heights_[k];
        // Banks hold the water in on hillsides, and fade out where the river meets the sea.
        const float bank = mix(ground, std::max(ground, level[k] + r.bank_height),
                               smoothstep(0, 1, level[k] - sea));
        if (d <= 0) {
            const float across = 1 + d / halfWidth[k];  // 0 in the middle, 1 at the edge
            heights_[k] = std::min(level[k], bank) - r.depth * (1 - across * across);
        } else if (d <= r.bank_width) {
            heights_[k] = mix(std::min(level[k], bank), bank, smoothstep(0, r.bank_width, d));
        } else {
            heights_[k] = mix(bank, ground, smoothstep(0, leveeWidth, d - r.bank_width));
        }
    }
}

Vec3 Terrain::vertexNormal(int i, int j) const {
    return normalize({at(i - 1, j) - at(i + 1, j), 2 * cell_, at(i, j - 1) - at(i, j + 1)});
}

float Terrain::height(float x, float z) const {
    const float gx = std::clamp((x + size_ / 2) / cell_, 0.0f, float(n_ - 1));
    const float gz = std::clamp((z + size_ / 2) / cell_, 0.0f, float(n_ - 1));
    const int i = std::min(int(gx), n_ - 2), j = std::min(int(gz), n_ - 2);
    const float fx = gx - float(i), fz = gz - float(j);
    const float h10 = at(i + 1, j), h01 = at(i, j + 1);
    if (fx + fz <= 1) {
        const float h00 = at(i, j);
        return h00 + fx * (h10 - h00) + fz * (h01 - h00);
    }
    const float h11 = at(i + 1, j + 1);
    return h11 + (1 - fx) * (h01 - h11) + (1 - fz) * (h10 - h11);
}

float Terrain::surface(float x, float z) const {
    const float ground = std::max(height(x, z), seaLevel_);
    const int i = std::clamp(int(std::lround((x + size_ / 2) / cell_)), 0, n_ - 1);
    const int j = std::clamp(int(std::lround((z + size_ / 2) / cell_)), 0, n_ - 1);
    return riverDistance_[index(i, j)] < cell_ ? std::max(ground, riverLevel_[index(i, j)]) : ground;
}

float Terrain::slopeDegrees(float x, float z) const {
    const float dx = height(x + cell_, z) - height(x - cell_, z);
    const float dz = height(x, z + cell_) - height(x, z - cell_);
    return std::atan(std::hypot(dx, dz) / (2 * cell_)) * 180 / kPi;
}

float Terrain::riverDistance(float x, float z) const {
    const int i = int(std::lround((x + size_ / 2) / cell_)), j = int(std::lround((z + size_ / 2) / cell_));
    return riverDistance_[index(std::clamp(i, 0, n_ - 1), std::clamp(j, 0, n_ - 1))];
}

bool Terrain::pushOut(Vec3& center, float radius) const {
    const float ground = height(center.x, center.z);
    if (center.y <= ground) {
        center.y = ground + radius;
        return true;
    }
    const auto grid = [&](float v) { return int(std::floor((v + size_ / 2) / cell_)); };
    const int i0 = std::max(0, grid(center.x - radius)), i1 = std::min(n_ - 2, grid(center.x + radius));
    const int j0 = std::max(0, grid(center.z - radius)), j1 = std::min(n_ - 2, grid(center.z + radius));
    float nearest = radius;
    Vec3 away;
    for (int j = j0; j <= j1; ++j)
        for (int i = i0; i <= i1; ++i) {
            const Vec3 a = vertex(i, j), b = vertex(i, j + 1), c = vertex(i + 1, j), d = vertex(i + 1, j + 1);
            for (const Vec3 q : {closestPointOnTriangle(center, a, b, c), closestPointOnTriangle(center, c, b, d)}) {
                const float distance = length(center - q);
                if (distance < nearest) nearest = distance, away = center - q;
            }
        }
    if (nearest >= radius) return false;
    center += normalize(away) * (radius - nearest);
    return true;
}
