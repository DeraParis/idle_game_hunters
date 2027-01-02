#include "frontend/Plants.hpp"

#include "frontend/Drawing.hpp"

namespace {
void add(PlantMesh& out, PlantVertex a, PlantVertex b, PlantVertex c) { out.insert(out.end(), {a, b, c}); }

// A flat diamond, folded along its middle: a leaf or a small branch full of needles.
void addLeaf(PlantMesh& out, Vec3 from, Vec3 along, Vec3 across, Vec3 normal, float shadeFrom, float shadeTo, float sway) {
    const Vec3 middle = from + along * 0.45f, fold = normalize(cross(across, along)) * (length(across) * 0.35f);
    const float shade = (shadeFrom + shadeTo) / 2;
    const Vec3 left = normalize(normal - normalize(across) * 0.35f), right = normalize(normal + normalize(across) * 0.35f);
    const PlantVertex root{from, normal, shadeFrom, sway * 0.7f}, tip{from + along, normal, shadeTo, sway};
    add(out, root, {middle - across + fold, left, shade, sway}, tip);
    add(out, root, tip, {middle + across + fold, right, shade, sway});
}
}  // namespace

PlantMesh barkMesh(int sides, int rings) {
    PlantMesh out;
    const auto at = [&](int ring, int side) {
        const float y = float(ring) / float(rings), t = y * y * 0.4f + y * 0.6f;  // closer rings at the bottom
        const float a = 2 * kPi * float(side % sides) / float(sides);
        const float roots = std::exp(-t * 9), radius = mix(1, kTrunkTopRatio, t) * (1 + roots * (0.55f + 0.35f * std::sin(5 * a)) + 0.04f * std::sin(3 * a + 6 * t));
        const Vec3 outside{std::cos(a), 0, std::sin(a)};
        return PlantVertex{outside * radius + Vec3{0, t, 0}, outside, mix(0.75f, 1, std::min(1.0f, t * 4)), 0};
    };
    for (int r = 0; r < rings; ++r)
        for (int s = 0; s < sides; ++s) {
            add(out, at(r, s), at(r + 1, s), at(r, s + 1));
            add(out, at(r, s + 1), at(r + 1, s), at(r + 1, s + 1));
        }
    for (int s = 0; s < sides; ++s) {  // top of a stump
        PlantVertex a = at(rings, s), b = at(rings, s + 1);
        a.normal = b.normal = {0, 1, 0};
        add(out, a, {{0, 1, 0}, {0, 1, 0}, 1, 0}, b);
    }
    return out;
}

PlantMesh needleMesh(int tiers, int branches, int twigs) {
    PlantMesh out;
    Random random(31);
    constexpr int kCore = 9;  // dark inside, so that one does not see through
    for (int i = 0; i < kCore; ++i) {
        const auto at = [&](int k) {
            const float a = 2 * kPi * float(k % kCore) / kCore;
            return PlantVertex{{0.36f * std::cos(a), 0.03f, 0.36f * std::sin(a)}, {std::cos(a), 0.3f, std::sin(a)}, 0.2f, 0};
        };
        add(out, at(i + 1), at(i), {{0, 0.93f, 0}, {0, 1, 0}, 0.3f, 0});
        add(out, at(i), at(i + 1), {{0, 0.10f, 0}, {0, -1, 0}, 0.2f, 0});
    }
    for (int t = 0; t < tiers; ++t)
        for (int b = 0; b < branches; ++b) {
            const float y = (float(t) + 0.35f + random.range(-0.25f, 0.25f)) / float(tiers);
            const float a = 2 * kPi * (float(b) + 0.5f * float(t & 1) + random.range(-0.25f, 0.25f)) / float(branches);
            const float reach = (1 - y) * random.range(0.9f, 1.12f) + 0.03f;
            const Vec3 outside{std::cos(a), 0, std::sin(a)}, side{-std::sin(a), 0, std::cos(a)};
            // It rises a little, then hangs under its own weight.
            const auto spine = [&](float s) { return outside * (reach * s) + Vec3{0, y + 0.10f * reach * s - 0.26f * reach * s * s, 0}; };
            const float bright = mix(0.72f, 1, y);
            const float width = reach * 1.25f / float(twigs);
            for (int i = 0; i < twigs; ++i) {
                const float s = mix(0.22f, 0.97f, (float(i) + 0.5f) / float(twigs));
                const float size = reach * mix(0.44f, 0.14f, s);
                for (const float hand : {-1.0f, 1.0f}) {
                    const Vec3 along = normalize(outside * 0.75f + side * (hand * random.range(0.6f, 1.0f)) + Vec3{0, random.range(-0.32f, 0.02f), 0}) * size;
                    const Vec3 across = normalize(cross(along, {0, 1, 0})) * (width * 0.42f);
                    const Vec3 normal = normalize(outside * 0.7f + side * (hand * 0.25f) + Vec3{0, 0.75f, 0});
                    addLeaf(out, spine(s), along, across, normal, bright * mix(0.35f, 0.8f, s), bright * mix(0.7f, 1.08f, s), reach * s);
                }
            }
            addLeaf(out, spine(0.72f), spine(1) * 1.03f - spine(0.72f), side * (width * 0.4f), normalize(outside + Vec3{0, 0.7f, 0}), bright * 0.8f, bright * 1.1f, reach);
        }
    return out;
}

// A leaf of citrus: wide in the middle, pointed, folded along its rib, and bent down.
static void addCurvedLeaf(PlantMesh& out, Vec3 from, Vec3 along, Vec3 across, Vec3 normal, float shade, float sway) {
    constexpr int kSteps = 4;
    constexpr float kAlong[] = {0, 0.2f, 0.5f, 0.8f, 1}, kWide[] = {0.06f, 0.72f, 1, 0.58f, 0};
    const Vec3 up = normalize(cross(across, along)) * (dot(cross(across, along), normal) < 0 ? -1.0f : 1.0f);
    const float size = length(along), wide = length(across);
    const auto at = [&](int step, float side) {
        const float t = kAlong[step], w = kWide[step] * side;
        const Vec3 p = from + along * t + across * w + up * (wide * 0.38f * std::abs(w) - size * 0.28f * t * t);
        return PlantVertex{p, normalize(normal + along * (0.5f * (t - 0.3f) / size) - across * (0.45f * side / wide)), shade * mix(0.72f, 1.08f, t), sway * mix(0.75f, 1.1f, t), {w, t}};
    };
    for (const float side : {-1.0f, 1.0f})
        for (int i = 0; i < kSteps; ++i) {
            add(out, at(i, 0), at(i, side), at(i + 1, 0));
            if (i + 1 < kSteps) add(out, at(i + 1, 0), at(i, side), at(i + 1, side));
        }
}

PlantMesh leafMesh(int twigs, int leaves, float size, bool curved) {
    PlantMesh out;
    Random random(47);
    for (const Vertex& v : ball(2, true)) out.push_back({v.position * 0.70f, normalize(v.position), 0.16f + 0.06f * v.position.y, 0});
    const auto jitter = [&](float by) { return Vec3{random.range(-by, by), random.range(-by, by), random.range(-by, by)}; };
    for (int i = 0; i < twigs; ++i) {
        // Spread evenly around the sphere.
        const float height = 1 - 2 * (float(i) + 0.5f) / float(twigs), a = float(i) * 2.39996f, flatPart = std::sqrt(1 - height * height);
        const Vec3 d = normalize(Vec3{std::cos(a) * flatPart, height, std::sin(a) * flatPart} + jitter(0.12f));
        const Vec3 root = d * (0.62f * blobSurface(d)), aim = normalize(d + jitter(0.55f) + Vec3{0, 0.12f, 0});
        const float reach = random.range(0.30f, 0.56f);
        const auto twig = [&](float t) { return root + aim * (reach * t) - Vec3{0, 0.16f * reach * t * t, 0}; };
        const Vec3 u = normalize(cross(aim, std::abs(aim.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0})), v = cross(aim, u);
        for (int k = 0; k < leaves; ++k) {
            const float t = (float(k) + 1) / float(leaves), turn = float(k) * 2.39996f + float(i);  // around the twig, like on a real one
            const Vec3 side = u * std::cos(turn) + v * std::sin(turn), from = twig(t);
            const float open = k + 1 == leaves ? 0.15f : random.range(0.7f, 1.3f);
            const Vec3 along = normalize(aim + side * open + jitter(0.15f) - Vec3{0, 0.15f, 0}) * (size * random.range(0.7f, 1.25f));
            const Vec3 outside = normalize(from + side * 0.15f);
            const Vec3 across = normalize(cross(along, outside + jitter(0.35f))) * (length(along) * 0.24f);
            const float depth = smoothstep(0.66f, 1.04f, length(from));
            const float shade = mix(0.34f, 1.10f, depth) * mix(0.62f, 1, 0.5f + 0.5f * d.y), sway = mix(0.25f, 1.1f, depth);
            const Vec3 normal = normalize(outside + Vec3{0, 0.35f, 0} + jitter(0.3f));
            if (curved) {
                addCurvedLeaf(out, from, along, across, normal, shade, sway);
            } else {
                const size_t first = out.size();
                addLeaf(out, from, along, across, normal, shade * 0.85f, shade, sway);
                constexpr Vec2 kPlaces[] = {{0, 0}, {-1, 0.45f}, {0, 1}, {0, 0}, {0, 1}, {1, 0.45f}};
                for (size_t c = 0; c < 6; ++c) out[first + c].leaf = kPlaces[c];
            }
        }
    }
    return out;
}

PlantMesh orangeMesh(int subdivisions) {
    PlantMesh out;
    constexpr float kSway = 0.7f;
    const auto shape = [](Vec3 v) {  // slightly flat, hollow around the stem and at the bottom
        const float around = std::sqrt(v.x * v.x + v.z * v.z);
        const float hollow = 0.10f * std::exp(-around * around * 22) * (v.y > 0 ? 1.0f : 0.5f) + 0.012f * std::sin(5 * std::atan2(v.z, v.x)) * std::exp(-around * around * 9) * std::min(1.0f, around * 6);
        return Vec3{v.x, (v.y > 0 ? v.y - hollow : v.y + hollow) * 0.95f, v.z};
    };
    for (const Vertex& v : ball(subdivisions, false)) {
        const Vec3 p = v.position, u = normalize(cross(p, std::abs(p.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0})) * 0.02f, w = normalize(cross(p, u)) * 0.02f;
        Vec3 n = normalize(cross(shape(normalize(p + u)) - shape(normalize(p - u)), shape(normalize(p + w)) - shape(normalize(p - w))));
        if (dot(n, p) < 0) n = n * -1;
        out.push_back({shape(p), n, 1, kSway});
    }
    if (subdivisions < 3) return out;
    for (int i = 0; i < 5; ++i) {  // green star, and a piece of stem
        const auto at = [&](float turn, float r, float y) { const float a = (float(i) + turn) * 2 * kPi / 5; return PlantVertex{{r * std::cos(a), y, r * std::sin(a)}, normalize(Vec3{std::cos(a), 1.5f, std::sin(a)}), 1, kSway, {1, 0}}; };
        add(out, at(0, 0, 0.89f), at(-0.5f, 0.09f, 0.885f), at(0, 0.24f, 0.925f));
        add(out, at(0, 0, 0.89f), at(0, 0.24f, 0.925f), at(0.5f, 0.09f, 0.885f));
        add(out, at(0, 0.045f, 0.86f), at(1, 0.045f, 0.86f), at(0, 0.035f, 1.10f));
        add(out, at(1, 0.045f, 0.86f), at(1, 0.035f, 1.10f), at(0, 0.035f, 1.10f));
        add(out, at(0, 0, 1.10f), at(0, 0.035f, 1.10f), at(1, 0.035f, 1.10f));
    }
    for (const float side : {-1.0f, 1.0f})  // it keeps two leaves
        addCurvedLeaf(out, {0.03f * side, 1.0f, 0}, {0.85f * side, 0.30f, 0.35f}, {-0.11f, 0, 0.24f * side}, {0, 1, 0}, 0.9f, kSway);
    return out;
}
