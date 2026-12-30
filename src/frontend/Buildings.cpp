#include "frontend/Buildings.hpp"

#include <functional>

namespace {

constexpr Vec3 kBark{0.43f, 0.29f, 0.17f}, kCut{0.74f, 0.57f, 0.36f}, kPlank{0.50f, 0.35f, 0.21f};
constexpr Vec3 kStraw{0.66f, 0.51f, 0.25f}, kStone{0.47f, 0.46f, 0.43f}, kDark{0.05f, 0.04f, 0.03f};
constexpr Vec3 kOldWood{0.35f, 0.32f, 0.27f}, kOldStraw{0.36f, 0.31f, 0.19f}, kMoss{0.25f, 0.37f, 0.13f};
constexpr Vec3 kUp{0, 1, 0};

constexpr float kHalf = 2;           // from the middle to the walls
constexpr float kLog = 0.16f;        // radius
constexpr float kStep = 1.9f * kLog;  // between two logs of a wall
constexpr float kDoor = 0.55f;       // half of its width
constexpr float kDoorTop = 1.8f;
constexpr float kRidge = 3.7f, kEaves = 2.55f, kEavesHeight = 2.05f;  // of the roof
constexpr float kDeep = -1;          // the walls go on in the ground, which is not perfectly flat

Vec3 blend(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }
float roofAt(float x) { return mix(kRidge, kEavesHeight, std::abs(x) / kEaves); }

struct Skin { Vec3 position, color; };

class Builder {
public:
    Builder(bool isFine, uint64_t seed) : fine(isFine), random(seed) {}

    const bool fine;
    Random random;
    WalkerMesh mesh;

    int pick(int near, int far) const { return fine ? near : far; }

    // Surface through rows x columns points, with smooth normals. loop: the last column joins the
    // first one. The side that is seen has the columns turning to the left when the rows go up.
    void surface(int rows, int columns, bool loop, float grain, const std::function<Skin(int, int)>& at) {
        const uint32_t first = uint32_t(mesh.vertices.size());
        for (int r = 0; r < rows; ++r)
            for (int c = 0; c < columns; ++c) {
                const Skin s = at(r, c);
                WalkerVertex v;
                v.position = s.position;
                v.color = s.color;
                v.fur = grain;
                mesh.vertices.push_back(v);
            }
        const auto id = [&](int r, int c) { return first + uint32_t(r * columns + (loop ? (c + columns) % columns : std::clamp(c, 0, columns - 1))); };
        const auto place = [&](int r, int c) { return mesh.vertices[id(std::clamp(r, 0, rows - 1), c)].position; };
        for (int r = 0; r < rows; ++r)
            for (int c = 0; c < columns; ++c)
                mesh.vertices[id(r, c)].normal = normalize(cross(place(r, c + 1) - place(r, c - 1), place(r + 1, c) - place(r - 1, c)));
        for (int r = 0; r + 1 < rows; ++r)
            for (int c = 0; c < (loop ? columns : columns - 1); ++c)
                mesh.indices.insert(mesh.indices.end(), {id(r, c), id(r, c + 1), id(r + 1, c), id(r, c + 1), id(r + 1, c + 1), id(r + 1, c)});
    }

    // Trunk with its bark, and the rings of the wood at both ends. broken: the end is torn.
    void log(Vec3 from, Vec3 to, float r0, float r1, Vec3 color, float moss = 0, bool broken = false) {
        const float size = length(to - from), seed = random.range(0, 900);
        const bool thin = r0 < 0.1f;
        const int sides = thin ? pick(9, 4) : pick(16, 6), parts = fine ? std::max(2, int(size / (thin ? 0.3f : 0.16f))) : 1;
        const Vec3 axis = (to - from) * (1 / size);
        const Vec3 u = normalize(cross(axis, std::abs(axis.y) < 0.9f ? kUp : Vec3{1, 0, 0})), v = cross(axis, u);
        const float bend = fine ? random.range(-0.02f, 0.02f) : 0;
        const Vec3 wood = color * random.range(0.88f, 1.1f);
        const auto around = [&](int s) { return u * std::cos(float(s) * 2 * kPi / float(sides)) + v * std::sin(float(s) * 2 * kPi / float(sides)); };
        const auto place = [&](int part, int s, float share) {
            const float t = float(part) / float(parts), along = t * size;
            const float bumps = fine ? 1 + 0.07f * noise(seed + along * 2.2f, float(s % sides) * 0.55f, 3) + 0.05f * noise(seed + along * 0.8f, float(s % sides) * 1.7f, 4) : 1;
            const float torn = broken && part == parts ? 0.22f * std::abs(noise(seed, float(s % sides) * 0.9f, 5)) * share - 0.1f * (1 - share) : 0;
            return from + axis * (along + torn) + kUp * (bend * std::sin(t * kPi)) + around(s) * (mix(r0, r1, t) * bumps * share);
        };
        surface(parts + 1, sides, true, 0.45f, [&](int part, int s) {
            const Vec3 out = around(s);
            const float streak = noise(seed + float(part) * 0.35f, float(s) * 1.3f, 7);
            Vec3 c = wood * ((1 + 0.22f * streak) * (1 - 0.45f * out.y * out.y));  // dark between two logs
            const float green = moss * smoothstep(0.1f, 0.8f, out.y + 0.7f * noise(seed + float(part) * 0.4f, float(s) * 0.3f, 8));
            return Skin{place(part, s, 1), blend(c, kMoss * (1 + 0.3f * streak), green)};
        });
        const Vec3 cut = blend(kCut, color, moss > 0 ? 0.65f : 0.1f);
        const int rings = thin ? pick(3, 1) : pick(5, 1);
        for (const int end : {0, 1})
            surface(rings + 1, sides, true, 0, [&](int ring, int s) {
                const float share = float(end ? rings - ring : ring) / float(rings);
                const float dark = ring % 2 ? 0.8f : 1;
                return Skin{place(end * parts, s, share), cut * (share > 0.95f ? 0.6f : dark)};
            });
    }

    // Plank with round edges. side: half of its width, face: half of its thickness.
    void plank(Vec3 from, Vec3 to, Vec3 side, Vec3 face, Vec3 color) {
        const float size = length(to - from), seed = random.range(0, 900);
        const int parts = fine ? std::max(1, int(size / 0.2f)) : 1;
        const float w = length(side), t = length(face), edge = std::min(w, t) * 0.4f;
        const Vec3 wood = color * random.range(0.85f, 1.12f), a = side * (1 / w), b = face * (1 / t);
        const float turn = dot(cross(a, b), to - from) > 0 ? 1.0f : -1.0f;
        // Three points at each corner in the fine model, one in the other.
        const int perCorner = pick(3, 1), sides = 4 * perCorner;
        const auto profile = [&](int s) {
            const int corner = s / perCorner;
            const float angle = (float(corner) + (perCorner > 1 ? float(s % perCorner) / float(perCorner - 1) : 0.5f)) * kPi / 2;
            const float x = corner == 0 || corner == 3 ? 1.0f : -1.0f, y = corner < 2 ? 1.0f : -1.0f;
            return a * (x * (w - edge) + edge * std::cos(angle)) + b * (turn * (y * (t - edge) + edge * std::sin(angle)));
        };
        const auto place = [&](int part, int s) { return blend(from, to, float(part) / float(parts)) + profile(s); };
        const auto grainOf = [&](int part, int s) { return wood * (1 + 0.16f * noise(seed + float(part) * 0.5f, float(s) * 0.8f, 9)); };
        surface(parts + 1, sides, true, 0.4f, [&](int part, int s) { return Skin{place(part, s), grainOf(part, s)}; });
        for (const int end : {0, 1})
            surface(2, sides, true, 0, [&](int ring, int s) {
                return Skin{(ring == 1) == (end == 0) ? place(end * parts, s) : blend(from, to, float(end)), wood * 0.85f};
            });
    }

    void stone(Vec3 center, Vec3 radii, Vec3 color, float moss = 0) {
        const int rings = pick(8, 3), sides = pick(12, 5);
        const float seed = random.range(0, 900), turn = random.range(0, kPi);
        const Vec3 rock = color * random.range(0.8f, 1.2f);
        surface(rings + 1, sides, true, 0.3f, [&](int r, int s) {
            const float a = mix(0.02f, kPi - 0.02f, float(r) / float(rings)), b = float(s) * 2 * kPi / float(sides) + turn;
            const Vec3 out{std::sin(a) * std::cos(b), -std::cos(a), -std::sin(a) * std::sin(b)};
            const float bump = 1 + 0.22f * noise(seed + out.x * 1.6f + out.y, out.z * 1.6f + out.y * 0.7f, 11);
            const float green = moss * smoothstep(0.2f, 0.8f, out.y + 0.5f * noise(seed + out.x * 2, out.z * 2, 12));
            const Vec3 c = rock * (0.8f + 0.25f * out.y + 0.15f * noise(seed + out.x * 4, out.z * 4 + out.y * 3, 13));
            return Skin{center + Vec3{out.x * radii.x, out.y * radii.y, out.z * radii.z} * bump, blend(c, kMoss, green)};
        });
    }

    // Layers of straw, the lower edge of each one hangs over the next. 'at' gives the bare slope,
    // for 0 to 1 downwards, and 0 to 1 from one end to the other.
    void thatch(float slope, float width, Vec3 out, const std::function<Vec3(float, float)>& at, Vec3 color, float ragged, float moss) {
        const int layers = pick(8, 4), columns = pick(int(width * 26), int(width * 3)) + 1;
        const std::array<float, 4> parts{0, 0.4f, 0.8f, 1};
        const int top = layers * int(parts.size()), rows = top + 2;  // then back under it
        const float seed = random.range(0, 900);
        const auto place = [&](int row, int c) {
            const float across = float(c) / float(columns - 1), z = across * width;
            if (row >= top) return at(row == top ? 0.985f : 0.0f, across) - out * 0.09f;
            const int layer = row / 4;
            const float part = parts[size_t(row % 4)], strand = noise(seed + z * 11, float(layer) * 7.3f, 21), bundle = noise(seed + z * 2.6f, float(layer) * 3.1f, 22);
            const float fray = ragged * part * (0.55f * strand + 0.6f * bundle);
            const float t = std::clamp((float(layer) + part + fray) / float(layers), 0.0f, 1 + 0.1f / slope);
            const float thick = 0.015f + 0.085f * part + (fine ? 0.02f * strand * part + 0.02f * bundle : 0);
            return at(t, across) + out * thick;
        };
        const auto shade = [&](int row, int c) {
            if (row >= top) return color * 0.45f;
            const float z = float(c) / float(columns - 1) * width, part = parts[size_t(row % 4)];
            const float strand = noise(seed + z * 13, float(row / 4) * 7.3f, 23), patch = noise(seed + z * 0.9f, float(row) * 0.16f, 24);
            const Vec3 straw = color * ((0.62f + 0.42f * part) * (1 + 0.3f * strand + 0.18f * patch));
            return blend(straw, kMoss * (0.6f + 0.5f * part), moss * smoothstep(0.0f, 0.7f, patch + 0.35f * strand));
        };
        // Both sides of a slope are not symmetrical: the rows always turn the same way around 'out'.
        const bool flip = dot(cross(at(0.5f, 1) - at(0.5f, 0), at(1, 0.5f) - at(0, 0.5f)), out) < 0;
        const auto column = [&](int c) { return flip ? columns - 1 - c : c; };
        surface(rows, columns, false, 0.55f, [&](int r, int c) { return Skin{place(r, column(c)), shade(r, column(c))}; });
        for (const int c : {0, columns - 1})  // the thickness, seen from both ends
            surface(top, 2, false, 0, [&](int r, int side) {
                const float t = float(r) / float(top - 1);
                return Skin{side == ((c == 0) != flip ? 1 : 0) ? place(r, c) : at(t, float(c) / float(columns - 1)) - out * 0.09f, shade(r, c) * 0.8f};
            });
    }

    // Leaf or blade of grass: thin, so it is seen from both sides.
    void blade(Vec3 root, Vec3 tip, Vec3 side, float curve, Vec3 color) {
        const int parts = 3;
        const uint32_t first = uint32_t(mesh.vertices.size());
        const Vec3 along = tip - root, normal = normalize(cross(side, along));
        for (int i = 0; i <= parts; ++i) {
            const float t = float(i) / parts, wide = std::sin((0.25f + 0.75f * t) * kPi);
            const Vec3 middle = root + along * t + normal * (curve * t * t);
            for (const float s : {-1.0f, 1.0f}) {
                WalkerVertex v;
                v.position = middle + side * (s * wide);
                v.normal = normalize(normal + kUp * 0.6f);
                v.color = color * (0.65f + 0.45f * t);
                mesh.vertices.push_back(v);
            }
        }
        for (uint32_t i = 0; i < uint32_t(parts); ++i) {
            const uint32_t a = first + 2 * i;
            mesh.indices.insert(mesh.indices.end(), {a, a + 1, a + 2, a + 1, a + 3, a + 2});
        }
    }

    void quad(Vec3 center, Vec3 u, Vec3 v, Vec3 color) {
        surface(2, 2, false, 0, [&](int r, int c) { return Skin{center + u * float(2 * c - 1) + v * float(2 * r - 1), color}; });
    }
};

// Stones all around, under the walls. Several rows: the ground is not perfectly flat.
void foundation(Builder& b, float moss, float missing) {
    const int rows = b.pick(3, 2), perWall = b.pick(10, 6);
    for (int wall = 0; wall < 4; ++wall)
        for (int row = 0; row < rows; ++row)
            for (int i = 0; i < perWall; ++i) {
                const float along = (float(i) + 0.5f + b.random.range(-0.15f, 0.15f)) / float(perWall) * 2 - 1;
                const float y = 0.08f - 0.34f * float(row), size = 4.3f / float(perWall) * 0.56f;
                if (row == 0 && b.random.uniform() < missing) continue;
                if (wall == 0 && row == 0 && std::abs(along * kHalf) < kDoor) continue;
                const Vec3 out = wall == 0 ? Vec3{0, 0, 1} : wall == 1 ? Vec3{0, 0, -1} : wall == 2 ? Vec3{1, 0, 0} : Vec3{-1, 0, 0};
                const Vec3 side{out.z, 0, out.x};
                const Vec3 radii{size, b.random.range(0.17f, 0.23f), size};
                b.stone(out * 2.07f + side * (along * 2.12f) + Vec3{0, y, 0}, radii, kStone, moss);
            }
}

// The four walls, up to a height. The logs cross each other at the corners.
void walls(Builder& b, float height) {
    const auto wood = [&] { return kBark * b.random.range(0.9f, 1.1f); };
    for (float y = kDeep; y < height; y += kStep) {
        const auto along = [&](float z, float from, float to) { b.log({from, y, z}, {to, y, z}, kLog, kLog, wood()); };
        const auto end = [&] { return kHalf + b.random.range(0.22f, 0.36f); };
        along(-kHalf, -end(), end());
        if (y > 0.1f && y < kDoorTop) along(kHalf, -end(), -kDoor), along(kHalf, kDoor, end());
        else along(kHalf, -end(), end());
        const float between = y + kStep / 2;  // half a log higher on the other two sides
        if (between < height)
            for (const float x : {-kHalf, kHalf}) b.log({x, between, -end()}, {x, between, end()}, kLog, kLog, wood());
    }
}

// Frame of a door or a window, on the wall that looks towards 'out'.
void frame(Builder& b, Vec3 center, Vec3 out, float halfWidth, float halfHeight, float thick) {
    const Vec3 side = cross(kUp, out), face = out * 0.05f;
    for (const float s : {-1.0f, 1.0f}) {
        const Vec3 foot = center + side * (s * (halfWidth + thick));
        b.plank(foot - kUp * halfHeight, foot + kUp * (halfHeight + thick), side * thick, face, kPlank);
    }
    const Vec3 top = center + kUp * (halfHeight + thick) + out * 0.015f, reach = side * (halfWidth + 2.6f * thick);
    b.plank(top - reach, top + reach, kUp * thick, face * 1.3f, kPlank * 0.9f);
}

void window(Builder& b, Vec3 center, Vec3 out) {
    constexpr float w = 0.34f, h = 0.3f;
    const Vec3 side = cross(kUp, out);
    b.quad(center + out * 0.01f, side * w, kUp * h, kDark);
    frame(b, center + out * 0.03f, out, w, h, 0.05f);
    b.plank(center - side * (w + 0.13f) - kUp * (h + 0.03f) + out * 0.05f, center + side * (w + 0.13f) - kUp * (h + 0.03f) + out * 0.05f, kUp * 0.035f, out * 0.09f, kPlank);
    b.plank(center - side * w + out * 0.03f, center + side * w + out * 0.03f, kUp * 0.02f, out * 0.02f, kPlank);
    b.plank(center - kUp * h + out * 0.03f, center + kUp * h + out * 0.03f, side * 0.02f, out * 0.02f, kPlank);
    for (const float s : {-1.0f, 1.0f}) {  // open shutters
        for (int i = 0; i < 3; ++i) {
            const Vec3 p = center + side * (s * (w + 0.17f + 0.115f * float(i))) + out * 0.03f;
            b.plank(p - kUp * h, p + kUp * h, side * 0.054f, out * 0.02f, kPlank * 0.95f);
        }
        for (const float y : {-0.18f, 0.18f}) {
            const Vec3 p = center + kUp * y + out * 0.065f;
            b.plank(p + side * (s * (w + 0.13f)), p + side * (s * (w + 0.45f)), kUp * 0.03f, out * 0.015f, kPlank * 0.75f);
        }
    }
}

void roof(Builder& b) {
    const float slope = std::hypot(kEaves, kRidge - kEavesHeight);
    const auto sag = [](float z) { return 0.07f * (1 - z * z); };
    for (const float side : {-1.0f, 1.0f}) {
        const Vec3 out = normalize(Vec3{side * (kRidge - kEavesHeight), kEaves, 0});
        b.thatch(slope, 2 * kEaves, out, [&](float t, float across) {
            const float z = across * 2 - 1;
            return Vec3{side * kEaves * t, mix(kRidge, kEavesHeight, t) - sag(z) * (1 - 0.6f * t), z * kEaves};
        }, kStraw, 0.35f, 0);
        // Rafters, whose ends are seen under the straw.
        const int rafters = b.pick(8, 2);
        for (int i = 0; i < rafters; ++i) {
            const float z = (float(i) / float(rafters - 1) * 2 - 1) * (kEaves - 0.07f);
            b.log({side * 0.05f, kRidge - 0.22f, z}, {side * (kEaves - 0.03f), kEavesHeight - 0.15f, z}, 0.05f, 0.05f, kBark);
        }
        b.log({side * kHalf, 2.14f, -kEaves + 0.03f}, {side * kHalf, 2.14f, kEaves - 0.03f}, 0.13f, 0.13f, kBark);
        // Planks of the gable, with a small dark opening.
        const int planks = b.pick(20, 8);
        const float w = kHalf / float(planks);
        for (int i = 0; i < planks; ++i) {
            const float x = -kHalf + (2 * float(i) + 1) * w;
            b.plank({x, 2.1f, side * kHalf}, {x, roofAt(x) - 0.09f, side * kHalf}, {w * 0.96f, 0, 0}, {0, 0, 0.035f}, kPlank);
        }
        const Vec3 forward{0, 0, side}, hole{0, 2.85f, side * (kHalf + 0.05f)};
        b.quad(hole, {0.17f, 0, 0}, {0, 0.15f, 0}, kDark);
        frame(b, hole + forward * 0.01f, forward, 0.17f, 0.15f, 0.035f);
    }
    // A roll of straw on the ridge, held by crossed sticks and ropes.
    const int parts = b.pick(60, 5), sides = b.pick(14, 6);
    const float seed = b.random.range(0, 900);
    b.surface(parts + 1, sides, true, 0.5f, [&](int part, int s) {
        const float z = float(part) / float(parts) * 2 - 1, a = float(s) * 2 * kPi / float(sides);
        const float strand = noise(seed + float(s) * 1.9f, float(part) * 0.12f, 31), rope = b.fine && part % 10 == 5 ? 0.82f : 1;
        const float r = std::abs(z) > 0.999f ? 0.02f : 0.15f * rope * (1 + 0.12f * strand);
        return Skin{{1.3f * r * std::cos(a), kRidge + 0.06f - sag(z) + r * std::sin(a), z * (kEaves + 0.03f)}, rope < 1 ? kStraw * 0.55f : kStraw * (0.95f + 0.3f * strand)};
    });
    const int crosses = b.pick(6, 2);
    for (int i = 0; i < crosses; ++i) {
        const float at = float(i) / float(crosses - 1) * 2 - 1, z = at * 2.3f, y = kRidge - sag(at);
        for (const float s : {-1.0f, 1.0f})
            b.log({s * 0.52f, y - 0.19f, z + 0.03f * s}, {-s * 0.15f, y + 0.25f, z + 0.03f * s}, 0.03f, 0.025f, kBark);
    }
}

void grass(Builder& b, int tufts, float inside, float outside) {
    for (int i = 0; i < tufts; ++i) {
        const float a = b.random.range(0, 2 * kPi), r = b.random.range(inside, outside);
        const Vec3 at{r * std::sin(a), -0.15f, r * std::cos(a)};
        if (at.z > 1.9f && std::abs(at.x) < kDoor + 0.2f) continue;  // the way to the door
        const Vec3 green = blend({0.38f, 0.52f, 0.17f}, {0.58f, 0.62f, 0.26f}, b.random.uniform());
        for (int k = 0; k < b.pick(9, 3); ++k) {
            const float turn = b.random.range(0, 2 * kPi), lean = b.random.range(0.04f, 0.2f);
            const Vec3 to{std::sin(turn), 0, std::cos(turn)};
            b.blade(at + to * 0.04f, at + to * lean + kUp * b.random.range(0.35f, 0.6f), Vec3{to.z, 0, -to.x} * b.random.range(0.012f, 0.022f), 0.06f, green);
        }
    }
}

void builtHouse(Builder& b) {
    foundation(b, 0.25f, 0);
    walls(b, 2.1f);
    const Vec3 front{0, 0, 1};
    // Dark inside, seen through the door.
    b.quad({0, 0.95f, kHalf - 0.1f}, {kDoor + 0.05f, 0, 0}, {0, 0.95f, 0}, kDark);
    frame(b, {0, 0.93f, kHalf + 0.13f}, front, kDoor - 0.06f, 0.95f, 0.07f);
    // The door is open, against the wall.
    for (int i = 0; i < 5; ++i) {
        const float x = kDoor + 0.2f + 0.19f * float(i);
        b.plank({x, 0.12f, kHalf + 0.2f}, {x, 1.78f, kHalf + 0.2f}, {0.09f, 0, 0}, {0, 0, 0.03f}, kPlank * 1.05f);
    }
    for (const float y : {0.45f, 1.45f}) b.plank({kDoor + 0.12f, y, kHalf + 0.25f}, {kDoor + 1.04f, y, kHalf + 0.25f}, {0, 0.06f, 0}, {0, 0, 0.02f}, kPlank * 0.7f);
    b.stone({0, 0.0f, kHalf + 0.42f}, {0.6f, 0.11f, 0.33f}, kStone * 1.1f);
    window(b, {-kHalf - kLog, 1.15f, 0.2f}, {-1, 0, 0});
    window(b, {0.2f, 1.15f, -kHalf - kLog}, {0, 0, -1});
    roof(b);
    // Firewood under the roof.
    for (int row = 0; row < b.pick(6, 4); ++row)
        for (int i = 0; i < b.pick(13, 7) - row % 2; ++i) {
            const float r = b.fine ? 0.075f : 0.13f, z = -0.95f + (float(i) + 0.5f * float(row % 2)) * 2 * r;
            const Vec3 at{kHalf + 0.17f, 0.12f + float(row) * r * 1.75f, z};
            b.log(at, at + Vec3{b.random.range(0.33f, 0.42f), 0, 0}, r * b.random.range(0.85f, 1), r, kBark * 1.05f);
        }
    grass(b, b.pick(45, 14), 2.35f, 2.85f);
}

void unfinishedHouse(Builder& b) {
    foundation(b, 0, 0);
    walls(b, 0.9f);
    for (const float x : {-kHalf, kHalf})
        for (const float z : {-kHalf, kHalf}) {
            b.log({x * 0.87f, -1.2f, z * 0.87f}, {x * 0.87f, 2.3f, z * 0.87f}, 0.13f, 0.11f, kBark * 0.95f);
            b.log({x * 0.85f, 1.75f, z * 0.87f}, {x * 0.35f, 0.1f, z * 0.87f}, 0.05f, 0.05f, kBark);
        }
    // Logs that wait, one leans on the wall. Chips of wood on the ground.
    for (int i = 0; i < 5; ++i) b.log({-1.1f, 0.12f + (i > 2 ? 0.23f : 0), -0.9f + 0.29f * float(i % 3) + (i > 2 ? 0.14f : 0)}, {1.2f, 0.12f + (i > 2 ? 0.23f : 0), -0.9f + 0.29f * float(i % 3) + (i > 2 ? 0.14f : 0)}, 0.14f, 0.13f, kBark);
    b.log({2.75f, -0.1f, 0.7f}, {1.75f, 1.25f, -0.7f}, 0.13f, 0.11f, kBark * 1.05f);
    b.log({0.9f, 0, 2.6f}, {0.9f, 0.42f, 2.6f}, 0.24f, 0.22f, kBark);  // to chop on
    for (int i = 0; i < b.pick(60, 0); ++i) {
        const float a = b.random.range(0, 2 * kPi), r = 0.75f * std::sqrt(b.random.uniform());
        const Vec3 at{0.8f + r * std::sin(a), 0.03f, 2.35f + 0.6f * r * std::cos(a)}, to{b.random.range(-0.07f, 0.07f), 0.02f, b.random.range(-0.07f, 0.07f)};
        b.plank(at, at + to, normalize(cross(to, kUp)) * 0.025f, {0, 0.01f, 0}, kCut);
    }
}

// No roof any more, the walls fall, and plants come back.
void ruinedHouse(Builder& b) {
    foundation(b, 0.9f, 0.25f);
    const Vec3 corners[] = {{-kHalf, 0, -kHalf}, {kHalf, 0, -kHalf}, {kHalf, 0, kHalf}, {-kHalf, 0, kHalf}};
    const float heights[] = {2.1f, 1.3f, 1.8f, 0.8f};
    for (int wall = 0; wall < 4; ++wall) {
        const Vec3 from = corners[wall], along = (corners[(wall + 1) % 4] - from) * (1 / (2 * kHalf)), lean{0.1f * float(wall - 1), 0, 0.08f * float(2 - wall)};
        // Each wall is lower and more broken towards its end.
        for (float y = kDeep + (wall % 2 ? kStep / 2 : 0); y < heights[wall]; y += kStep) {
            const bool whole = y < 0.3f;
            const float part = whole ? 1.06f : std::clamp(0.92f - 0.33f * y + b.random.range(-0.14f, 0.14f), 0.12f, 1.0f);
            const Vec3 shift = kUp * y + lean * (std::max(y, 0.0f) / 2.1f);
            b.log(from - along * 0.28f + shift, from + along * (2 * kHalf * part) + shift + kUp * (whole ? 0 : b.random.range(-0.1f, 0.02f)), kLog, kLog * 0.94f,
                  kOldWood, 0.75f, !whole);
        }
    }
    // Fallen beams.
    b.log({-1.8f, 1.9f, -1.6f}, {1.3f, 0.1f, 1.4f}, 0.12f, 0.1f, kOldWood, 0.6f, true);
    b.log({1.7f, 1.2f, -1.8f}, {-0.9f, 0.1f, 0.9f}, 0.11f, 0.1f, kOldWood * 0.85f, 0.5f, true);
    b.log({-0.5f, 0.12f, -1.5f}, {1.5f, 0.3f, 0.5f}, 0.09f, 0.08f, kOldWood, 0.3f, true);
    b.log({2.55f, 0.08f, -0.9f}, {2.5f, 0.1f, 1.1f}, 0.13f, 0.12f, kOldWood, 0.9f, true);
    // What remains of the roof: a piece on the corner that still stands, another one on the ground.
    const auto fallen = [&](Vec3 high, Vec3 low, Vec3 across, float sag) {
        const Vec3 down = low - high;
        Vec3 out = normalize(cross(down, across));
        if (out.y < 0) out = out * -1;
        const float seed = b.random.range(0, 900);
        b.thatch(length(down), length(across), out, [=](float t, float s) {
            const float edge = 1 + 0.35f * noise(seed + t * 3, s < 0.5f ? 1.0f : 9.0f, 41);  // torn on both sides
            return high + down * t + across * ((s - 0.5f) * edge) - out * (sag * 4 * t * (1 - t)) + out * (0.06f * noise(seed + t * 4, s * 4, 42));
        }, kOldStraw, 0.95f, 0.6f);
    };
    fallen({-1.75f, 2.0f, -1.2f}, {-0.1f, 0.75f, -0.9f}, {0.3f, 0, 1.5f}, 0.22f);
    fallen({0.1f, 0.42f, 0.5f}, {1.5f, 0.12f, 0.9f}, {-0.3f, 0, 1.3f}, -0.06f);
    for (int i = 0; i < b.pick(16, 5); ++i) {
        const float a = b.random.range(0, 2 * kPi), r = b.random.range(0.3f, 2.6f), size = b.random.range(0.08f, 0.2f);
        b.stone({r * std::sin(a), 0.03f, r * std::cos(a)}, {size, size * 0.75f, size * 1.1f}, kStone, 0.9f);
    }
    // Ivy climbs on the highest corners.
    const auto ivy = [&](Vec3 foot, Vec3 along, Vec3 out, float height) {
        for (int i = 0; i < b.pick(170, 30); ++i) {
            const float up = std::pow(b.random.uniform(), 1.4f), size = b.random.range(0.05f, 0.09f) * (b.fine ? 1 : 1.9f);
            const Vec3 at = foot + along * (b.random.range(0, 1.3f) * (1 - 0.65f * up)) + kUp * (up * height) + out * (kLog + b.random.range(0.01f, 0.06f));
            const float turn = b.random.range(-1.2f, 1.2f);
            const Vec3 to = along * std::sin(turn) - kUp * std::cos(turn) + out * 0.45f;
            b.blade(at, at + to * (2 * size), normalize(cross(to, out)) * (size * 0.75f), -0.03f, blend({0.17f, 0.34f, 0.1f}, {0.33f, 0.45f, 0.14f}, b.random.uniform()));
        }
    };
    ivy({-2.1f, 0, -2}, {1, 0, 0}, {0, 0, -1}, 2.0f);
    ivy({-2, 0, 0.9f}, {0, 0, -1}, {-1, 0, 0}, 0.7f);
    ivy({2.1f, 0, 2}, {-1, 0, 0}, {0, 0, 1}, 1.6f);
    grass(b, b.pick(70, 20), 0.3f, 2.8f);
}

}  // namespace

WalkerMesh houseModel(HouseState state, bool fine) {
    Builder b(fine, 7 + uint64_t(state));
    if (state == HouseState::Built) builtHouse(b);
    else if (state == HouseState::Ruin) ruinedHouse(b);
    else unfinishedHouse(b);
    // Darker near the ground, and on the walls under the roof.
    for (WalkerVertex& v : b.mesh.vertices) {
        const Vec3 p = v.position;
        float light = mix(0.7f, 1, smoothstep(-0.1f, 0.7f, p.y));
        if (state == HouseState::Built && std::abs(p.x) < 2.45f) light *= mix(1, 0.62f, smoothstep(0.9f, 0.1f, roofAt(p.x) - p.y) * smoothstep(-0.03f, 0.05f, roofAt(p.x) - p.y));
        v.color = v.color * light;
    }
    return std::move(b.mesh);
}
