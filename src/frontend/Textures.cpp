#include "frontend/Textures.hpp"

#include <functional>
#include <vector>

#include "core/Math.hpp"
#include "core/Parallel.hpp"

namespace {
constexpr int kSize = 2048;

Vec2 randomPair(int x, int y, int period, uint32_t seed) {
    const auto wrap = [&](int v) { return uint32_t((v % period + period) % period); };
    Random random(uint64_t(seed) << 40 | uint64_t(wrap(x)) << 20 | wrap(y));
    random.next();
    return {random.uniform(), random.uniform()};
}

// Smooth noise in about [-1, 1] that repeats: x and y from 0 to 'period'.
float tiledNoise(float x, float y, int period, uint32_t seed) {
    const int ix = int(std::floor(x)), iy = int(std::floor(y));
    const float fx = x - float(ix), fy = y - float(iy);
    const auto corner = [&](int dx, int dy) {
        const float a = randomPair(ix + dx, iy + dy, period, seed).x * 2 * kPi;
        return std::cos(a) * (fx - float(dx)) + std::sin(a) * (fy - float(dy));
    };
    const auto fade = [](float t) { return t * t * t * (t * (t * 6 - 15) + 10); };
    return 1.5f * mix(mix(corner(0, 0), corner(1, 0), fade(fx)), mix(corner(0, 1), corner(1, 1), fade(fx)), fade(fy));
}

float tiledFbm(float u, float v, int period, uint32_t seed, int octaves) {
    float sum = 0, amplitude = 0.5f;
    for (int i = 0; i < octaves; ++i, period *= 2, amplitude *= 0.5f)
        sum += amplitude * tiledNoise(u * float(period), v * float(period), period, seed + uint32_t(i));
    return sum;
}

// Blocks, each with its own height and lean, and cracks between them.
float blocks(float u, float v, int period, uint32_t seed) {
    const float x = u * float(period), y = v * float(period);
    const int ix = int(std::floor(x)), iy = int(std::floor(y));
    float first = 9, second = 9, height = 0;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
            const Vec2 place = randomPair(ix + dx, iy + dy, period, seed), look = randomPair(ix + dx, iy + dy, period, seed + 77);
            const float ax = float(ix + dx) + place.x - x, ay = float(iy + dy) + place.z - y, d = std::sqrt(ax * ax + ay * ay);
            if (d < first) second = first, first = d, height = look.x + (look.z - 0.5f) * ax * 1.6f + (look.x - 0.5f) * ay * 1.6f;
            else second = std::min(second, d);
        }
    return height * 0.6f + 0.5f * smoothstep(0, 0.16f, second - first);
}

// Round stones that touch each other.
float pebbles(float u, float v, int period, uint32_t seed) {
    const float x = u * float(period), y = v * float(period);
    const int ix = int(std::floor(x)), iy = int(std::floor(y));
    float highest = 0;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
            const Vec2 place = randomPair(ix + dx, iy + dy, period, seed), look = randomPair(ix + dx, iy + dy, period, seed + 77);
            const float turn = look.x * kPi, c = std::cos(turn), s = std::sin(turn);
            const float ax = float(ix + dx) + place.x - x, ay = float(iy + dy) + place.z - y, along = c * ax + s * ay, across = (c * ay - s * ax) * 1.45f;
            const float size = 0.40f + 0.38f * look.z, r = (along * along + across * across) / (size * size);
            if (r < 1) highest = std::max(highest, std::sqrt(1 - r) * size * (0.75f + 0.5f * look.x));
        }
    return highest;
}

GLuint upload(const std::function<float(float, float)>& heightAt, float steepness) {
    std::vector<float> height(size_t(kSize) * kSize);
    const auto index = [](int x, int y) { return size_t((y + kSize) % kSize) * kSize + size_t((x + kSize) % kSize); };
    parallelRows(kSize, [&](int y) {
        for (int x = 0; x < kSize; ++x) height[index(x, y)] = heightAt(float(x) / kSize, float(y) / kSize);
    });
    const auto [low, high] = std::minmax_element(height.begin(), height.end());
    const float least = *low, range = *high - *low;
    std::vector<uint8_t> pixels(height.size() * 4);
    parallelRows(kSize, [&](int y) {
        for (int x = 0; x < kSize; ++x) {
            const auto byte = [](float v) { return uint8_t(std::clamp(v, 0.0f, 1.0f) * 255 + 0.5f); };
            const float dx = (height[index(x + 1, y)] - height[index(x - 1, y)]) / range, dy = (height[index(x, y + 1)] - height[index(x, y - 1)]) / range;
            uint8_t* p = &pixels[index(x, y) * 4];
            p[0] = byte(0.5f + dx * steepness);
            p[1] = byte(0.5f + dy * steepness);
            p[2] = byte((height[index(x, y)] - least) / range);
            p[3] = 255;
        }
    });
    GLuint texture;
    gl::GenTextures(1, &texture);
    gl::BindTexture(GL_TEXTURE_2D, texture);
    gl::PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    gl::TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kSize, kSize, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    gl::GenerateMipmap(GL_TEXTURE_2D);
    gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    // Sharp on the slopes seen from the side. An extension that all cards have; the error of the others is removed.
    gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, 8);
    gl::GetError();
    return texture;
}
}  // namespace

GLuint rockTexture() {
    return upload([](float u, float v) {
        const float bend = 0.05f * tiledFbm(u, v, 6, 5, 5), bu = u + bend + 2, bv = v - bend + 2;  // no straight crack
        // Sharp edges, like stone that frost has split, and only some blocks.
        float edges = 0, amplitude = 0.5f;
        int period = 5;
        for (uint32_t i = 0; i < 8; ++i, period *= 2, amplitude *= 0.6f) {
            const float n = 1 - std::abs(tiledNoise(bu * float(period), bv * float(period), period, 40 + i));
            edges += amplitude * n * n;
        }
        return 1.5f * edges + 0.16f * blocks(bu, bv, 11, 1) + 0.13f * blocks(bu, bv, 29, 2) + 0.4f * tiledFbm(u, v, 8, 9, 7);
    }, 12);
}

GLuint gravelTexture() {
    return upload([](float u, float v) {
        const float sand = 0.06f * tiledFbm(u, v, 64, 61, 4);
        return std::max({pebbles(u, v, 13, 51), 0.62f * pebbles(u, v, 31, 52), 0.34f * pebbles(u, v, 73, 53)}) + sand;
    }, 9);
}

GLuint softTexture() {
    return upload([](float u, float v) { return tiledFbm(u, v, 5, 21, 8); }, 28);
}
