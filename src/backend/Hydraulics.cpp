#include "backend/Hydraulics.hpp"

#include <limits>

namespace {

constexpr int kSteps = 400;            // enough for the widths to settle
constexpr float kBedErosion = 0.02f;   // meters per step where the water wears the bed most
constexpr float kDeepestErosion = 0.5f;  // no canyon: the creatures must be able to go down to the water
constexpr float kBankErosion = 0.06f;  // part of the width, per step
constexpr float kBowl = 1.5f;          // depth in the middle / average depth
constexpr float kSpread = 0.35f;       // change of the width, per meter
constexpr float kLeastSlope = 0.0015f;
constexpr float kFastest = 6;          // beyond, the water falls and breaks

// A few passes of an average with the neighbours. The ends stay.
void smooth(std::vector<float>& values, int passes) {
    for (; passes > 0; --passes) {
        float before = values.front();
        for (size_t i = 1; i + 1 < values.size(); ++i) {
            const float here = values[i];
            values[i] = (before + 2 * here + values[i + 1]) / 4;
            before = here;
        }
    }
}

}  // namespace

void runRiver(River& river, const std::vector<float>& flow, const std::vector<float>& ground, const RiverParameters& p, float seaLevel, uint32_t seed) {
    const size_t n = river.size();
    std::vector<float> distance(n), bed(n), width(n), slope(n), depth(n), speed(n), strength(n), bend(n);
    for (size_t i = 1; i < n; ++i) distance[i] = distance[i - 1] + std::hypot(river[i].x - river[i - 1].x, river[i].z - river[i - 1].z);
    float level = std::numeric_limits<float>::max();
    for (size_t i = 0; i < n; ++i) {
        level = std::min(level, ground[i] - p.bank_height);  // water only ever goes down
        bed[i] = std::max(level, seaLevel + 0.03f);
        width[i] = 2 * p.min_half_width;
        // Banks of roots and stones resist, others of sand give way.
        strength[i] = std::clamp(1 + 1.1f * fbm(river[i].x / 24, river[i].z / 24, seed, 2), 0.6f, 1.5f);
    }
    const std::vector<float> first = bed;
    const float fullDepth = p.max_depth / kBowl;  // on average, when the bed is full
    for (size_t i = 0; i < n; ++i) {
        const size_t a = i > 6 ? i - 6 : 0, b = std::min(i + 6, n - 1);
        const Vec2 in = normalize(Vec2{river[i].x - river[a].x, river[i].z - river[a].z}), out = normalize(Vec2{river[b].x - river[i].x, river[b].z - river[i].z});
        bend[i] = a == i || b == i ? 0 : std::clamp(1 - dot(in, out), 0.0f, 1.0f);
    }

    // Depth and speed of water that runs over stones on this slope (Manning), for the present width.
    const auto run = [&] {
        for (size_t i = 0; i < n; ++i) {
            const size_t a = i > 4 ? i - 4 : 0, b = std::min(i + 4, n - 1);
            slope[i] = std::max((bed[a] - bed[b]) / std::max(distance[b] - distance[a], 0.1f), kLeastSlope);
            depth[i] = std::pow(flow[i] * p.roughness / (width[i] * std::sqrt(slope[i])), 0.6f);
            speed[i] = std::min(flow[i] / (width[i] * depth[i]), kFastest);
        }
    };
    for (int step = 0; step < kSteps; ++step) {
        run();
        // Fast water carries the bed away, slow water puts down what it cannot carry any more.
        for (size_t i = n - 1; i > 0; --i) {
            const auto load = [&](size_t k) { return speed[k] * speed[k] / (kFastest * kFastest); };
            bed[i] = std::clamp(bed[i] + kBedErosion * (load(i - 1) - load(i)), std::max(first[i] - kDeepestErosion, seaLevel + 0.03f), first[i]);
        }
        for (size_t i = 1; i < n; ++i) bed[i] = std::min(bed[i], bed[i - 1]);
        // Too much water for the bed: it leaves it and takes the banks away. Too little: it gathers
        // in the middle and plants win back the sides. Bends are worn by the fast water.
        for (size_t i = 0; i < n; ++i) {
            const float wanted = fullDepth * strength[i] / (1 + bend[i] * speed[i]);
            const float push = std::clamp(depth[i] / std::min(wanted, fullDepth) - 1, -1.0f, 1.0f);
            width[i] = std::clamp(width[i] * (1 + kBankErosion * push), 2 * p.min_half_width, 2 * p.max_half_width);
        }
        smooth(width, 1);
    }
    smooth(bed, 10);
    smooth(width, 6);
    // Below a fall, the water needs some meters to spread; above, it gathers before it falls.
    for (size_t i = 1; i < n; ++i) width[i] = std::min(width[i], width[i - 1] + kSpread * (distance[i] - distance[i - 1]));
    for (size_t i = n - 1; i-- > 0;) width[i] = std::min(width[i], width[i + 1] + kSpread * (distance[i + 1] - distance[i]));
    run();

    for (size_t i = 0; i < n; ++i) {
        river[i].waterLevel = bed[i];
        // The first meters widen from a trickle, so the spring has no blunt end.
        river[i].halfWidth = std::max(width[i] / 2 * smoothstep(0, 12, distance[i]), 0.75f);
        river[i].depth = std::clamp(depth[i] * kBowl, 0.22f, p.max_depth);
        river[i].speed = speed[i];
    }
}
