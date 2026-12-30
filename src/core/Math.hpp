#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

constexpr float kPi = 3.14159265358979f;
constexpr float radians(float degrees) { return degrees * kPi / 180.0f; }

struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3 operator+(Vec3 o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(Vec3 o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3& operator+=(Vec3 o) { return *this = *this + o; }
};

inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(Vec3 v) { return std::sqrt(dot(v, v)); }
inline Vec3 normalize(Vec3 v) {
    const float l = length(v);
    return l > 0 ? v * (1.0f / l) : Vec3{0, 1, 0};
}

// A place or a direction on the ground.
struct Vec2 {
    float x = 0, z = 0;
    Vec2 operator+(Vec2 o) const { return {x + o.x, z + o.z}; }
    Vec2 operator-(Vec2 o) const { return {x - o.x, z - o.z}; }
    Vec2 operator*(float s) const { return {x * s, z * s}; }
};
inline float dot(Vec2 a, Vec2 b) { return a.x * b.x + a.z * b.z; }
inline float length(Vec2 v) { return std::sqrt(dot(v, v)); }
inline Vec2 normalize(Vec2 v) {
    const float l = length(v);
    return l > 0 ? v * (1 / l) : Vec2{1, 0};
}
inline Vec2 flat(Vec3 v) { return {v.x, v.z}; }
// 0 is towards +z, a quarter turn towards +x.
inline Vec2 directionOf(float yaw) { return {std::sin(yaw), std::cos(yaw)}; }

inline float mix(float a, float b, float t) { return a + (b - a) * t; }
inline float smoothstep(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// Column-major, as OpenGL expects.
struct Mat4 {
    std::array<float, 16> m{};
    Mat4 operator*(const Mat4& o) const {
        Mat4 r;
        for (int c = 0; c < 4; ++c)
            for (int row = 0; row < 4; ++row)
                for (int k = 0; k < 4; ++k) r.m[c * 4 + row] += m[k * 4 + row] * o.m[c * 4 + k];
        return r;
    }
};

inline Mat4 perspective(float fovY, float aspect, float zNear, float zFar) {
    const float f = 1 / std::tan(fovY / 2);
    Mat4 r;
    r.m[0] = f / aspect;
    r.m[5] = f;
    r.m[10] = (zFar + zNear) / (zNear - zFar);
    r.m[11] = -1;
    r.m[14] = 2 * zFar * zNear / (zNear - zFar);
    return r;
}

inline Mat4 orthographic(float halfExtent, float zNear, float zFar) {
    Mat4 r;
    r.m[0] = r.m[5] = 1 / halfExtent;
    r.m[10] = -2 / (zFar - zNear);
    r.m[14] = -(zFar + zNear) / (zFar - zNear);
    r.m[15] = 1;
    return r;
}

inline Mat4 lookTo(Vec3 eye, Vec3 forward, Vec3 up) {
    const Vec3 f = normalize(forward), s = normalize(cross(f, up)), u = cross(s, f);
    return {{s.x, u.x, -f.x, 0, s.y, u.y, -f.y, 0, s.z, u.z, -f.z, 0, -dot(s, eye), -dot(u, eye),
             dot(f, eye), 1}};
}

// Deterministic on every platform, unlike the std:: distributions.
class Random {
public:
    explicit Random(uint64_t seed) : state_(seed) {}
    uint64_t next() {
        uint64_t z = (state_ += 0x9e3779b97f4a7c15ull);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        return z ^ (z >> 31);
    }
    float uniform() { return float(next() >> 40) / float(1 << 24); }  // [0, 1)
    float range(float lo, float hi) { return mix(lo, hi, uniform()); }
    int integer(int lo, int hi) { return lo + int(next() % uint64_t(hi - lo + 1)); }  // inclusive

private:
    uint64_t state_;
};

inline const std::array<std::array<float, 2>, 256> kGradients = [] {
    std::array<std::array<float, 2>, 256> g{};
    for (int i = 0; i < 256; ++i) {
        const float angle = 2 * kPi * float(i) / 256;
        g[size_t(i)] = {std::cos(angle), std::sin(angle)};
    }
    return g;
}();

// 2D gradient noise, roughly in [-1, 1].
inline float noise(float x, float y, uint32_t seed) {
    const float fx = std::floor(x), fy = std::floor(y);
    const auto corner = [&](int dx, int dy) {
        uint32_t h = seed * 0x9e3779b1u + uint32_t(int(fx) + dx) * 0x85ebca77u +
                     uint32_t(int(fy) + dy) * 0xc2b2ae3du;
        h = (h ^ (h >> 15)) * 0x2c1b3c6du;
        h = (h ^ (h >> 12)) * 0x297a2d39u;
        h ^= h >> 15;
        const auto& g = kGradients[h & 255];
        return g[0] * (x - fx - float(dx)) + g[1] * (y - fy - float(dy));
    };
    const auto fade = [](float t) { return t * t * t * (t * (t * 6 - 15) + 10); };
    const float u = fade(x - fx), v = fade(y - fy);
    return 1.5f * mix(mix(corner(0, 0), corner(1, 0), u), mix(corner(0, 1), corner(1, 1), u), v);
}

inline float fbm(float x, float y, uint32_t seed, int octaves) {
    float sum = 0, amplitude = 0.5f;
    for (int i = 0; i < octaves; ++i, x *= 2, y *= 2, amplitude *= 0.5f)
        sum += amplitude * noise(x, y, seed + uint32_t(i));
    return sum;
}

// Sharp crests, in [0, 1].
inline float ridged(float x, float y, uint32_t seed, int octaves) {
    float sum = 0, amplitude = 0.5f, total = 0;
    for (int i = 0; i < octaves; ++i, x *= 2, y *= 2, amplitude *= 0.5f) {
        const float n = std::max(0.0f, 1 - std::abs(noise(x, y, seed + uint32_t(i))));
        sum += amplitude * n * n;
        total += amplitude;
    }
    return sum / total;
}
