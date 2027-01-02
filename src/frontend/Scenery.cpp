#include "frontend/Scenery.hpp"

#include <cstddef>

namespace {
constexpr float kTile = 8;  // side of a square of grass, in meters
constexpr int kBladeParts = 4;

struct BladeVertex {
    Vec2 root;          // in the tile, 0 to 1
    float rank, chance;  // the last ranks disappear first in the distance
    float up, side;      // 0 at the root to 1 at the tip; -1, 0 or 1
};

// A block broken along flat faces.
Triangles stone(int subdivisions, uint64_t seed) {
    Random random(seed);
    struct Cut { Vec3 normal; float distance; };
    std::vector<Cut> cuts;
    for (int i = 0; i < 13; ++i)
        cuts.push_back({normalize(Vec3{random.range(-1, 1), random.range(-0.8f, 1), random.range(-1, 1)}), random.range(0.52f, 0.85f)});
    const Vec3 stretch{random.range(0.8f, 1.15f), random.range(0.6f, 0.9f), random.range(0.8f, 1.15f)};
    const auto shape = [&](Vec3 v) {
        const float rough = noise(v.x * 2.1f + v.y * 1.3f, v.z * 2.1f - v.y * 1.7f, uint32_t(seed)) * 0.12f + noise(v.x * 7 + v.y * 5, v.z * 7 - v.y * 6, uint32_t(seed) + 1) * 0.025f;
        Vec3 p = v * (1 + rough);
        for (const Cut& c : cuts) p = p - c.normal * (std::max(0.0f, dot(p, c.normal) - c.distance) * 0.93f);
        return Vec3{p.x * stretch.x, p.y * stretch.y, p.z * stretch.z};
    };
    Triangles out = ball(subdivisions, false);
    for (size_t i = 0; i < out.size(); i += 3) {
        const Vec3 a = shape(out[i].position), b = shape(out[i + 1].position), c = shape(out[i + 2].position);
        const Vec3 n = normalize(cross(b - a, c - a));
        out[i] = {a, n}, out[i + 1] = {b, n}, out[i + 2] = {c, n};
    }
    return out;
}
}  // namespace

Scenery::Scenery(const Parameters& parameters, const World& world) : p_(parameters) {
    gl::GenTextures(1, &meadow_);
    updateMeadow(world);
    buildGrass();

    const Terrain& t = world.terrain;
    const int cells = int(kTile * float(t.verticesPerSide() - 1) / t.size()), last = t.verticesPerSide() - 1;
    for (int j = 0; j < last; j += cells)
        for (int i = 0; i < last; i += cells) {
            Tile tile{t.vertex(i, j), t.vertex(i, j)};
            bool any = false;
            for (int y = j; y <= std::min(j + cells, last); ++y)
                for (int x = i; x <= std::min(i + cells, last); ++x) {
                    const Vec3 v = t.vertex(x, y);
                    tile.low.y = std::min(tile.low.y, v.y), tile.high.y = std::max(tile.high.y, v.y + 1);
                    any = any || meadowAt(t, x, y) > 0;
                }
            tile.high.x += kTile, tile.high.z += kTile;
            if (any) tiles_.push_back(tile);
        }
    placeStones(world);
}

// The same rule as the colors of the ground, see kTerrainHighFragment.
float Scenery::meadowAt(const Terrain& terrain, int i, int j) const {
    const float altitude = terrain.vertex(i, j).y - p_.terrain.sea_level;
    return smoothstep(p_.colors.sand_height - 0.1f, p_.colors.sand_height + 1.1f, altitude) * smoothstep(0.85f, 0.60f, altitude / p_.colors.snow_height) *
           smoothstep(0.70f, 0.82f, terrain.vertexNormal(i, j).y) * smoothstep(1.3f, 2.6f, terrain.riverDistanceAt(i, j));
}

void Scenery::updateMeadow(const World& world) {
    if (housesRevision_ == world.housesRevision) return;
    housesRevision_ = world.housesRevision;
    const Terrain& t = world.terrain;
    const int n = t.verticesPerSide();
    static std::vector<uint8_t> wild;  // without the houses
    if (wild.empty()) {
        wild.resize(size_t(n) * size_t(n));
        for (int j = 0; j < n; ++j)
            for (int i = 0; i < n; ++i) wild[size_t(j) * size_t(n) + size_t(i)] = uint8_t(meadowAt(t, i, j) * 255);
    }
    std::vector<uint8_t> pixels = wild;
    const float cell = t.size() / float(n - 1);
    for (const House& h : world.houses) {
        const int ci = int(std::lround((h.position.x + t.size() / 2) / cell)), cj = int(std::lround((h.position.z + t.size() / 2) / cell)), reach = int(5 / cell) + 1;
        for (int j = std::max(0, cj - reach); j <= std::min(n - 1, cj + reach); ++j)
            for (int i = std::max(0, ci - reach); i <= std::min(n - 1, ci + reach); ++i) {
                uint8_t& pixel = pixels[size_t(j) * size_t(n) + size_t(i)];
                const Vec3 v = t.vertex(i, j);
                pixel = uint8_t(float(pixel) * smoothstep(3.2f, 4.8f, std::hypot(v.x - h.position.x, v.z - h.position.z)));
            }
    }
    gl::ActiveTexture(GL_TEXTURE0 + kMeadowUnit);
    gl::BindTexture(GL_TEXTURE_2D, meadow_);
    gl::PixelStorei(GL_UNPACK_ALIGNMENT, 1);
    gl::TexImage2D(GL_TEXTURE_2D, 0, GL_R8, n, n, 0, GL_RED, GL_UNSIGNED_BYTE, pixels.data());
    gl::PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    for (const GLenum filter : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) gl::TexParameteri(GL_TEXTURE_2D, filter, GL_LINEAR);
    for (const GLenum wrap : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) gl::TexParameteri(GL_TEXTURE_2D, wrap, GL_CLAMP_TO_EDGE);
    gl::ActiveTexture(GL_TEXTURE0);
}

void Scenery::buildGrass() {
    Random random(12);
    const int blades = std::clamp(int(p_.graphics.grass_density * kTile * kTile), 0, 60'000);
    std::vector<BladeVertex> vertices;
    std::vector<uint32_t> indices;
    for (int b = 0; b < blades; ++b) {
        const Vec2 root{random.uniform(), random.uniform()};
        const float rank = float(b) / float(blades), chance = random.uniform();
        const uint32_t first = uint32_t(vertices.size());
        for (int part = 0; part < kBladeParts; ++part)
            for (const float side : {-1.0f, 1.0f}) vertices.push_back({root, rank, chance, float(part) / kBladeParts, side});
        vertices.push_back({root, rank, chance, 1, 0});
        for (uint32_t part = 0; part + 1 < kBladeParts; ++part) {
            const uint32_t a = first + part * 2;
            indices.insert(indices.end(), {a, a + 1, a + 2, a + 2, a + 1, a + 3});
        }
        const uint32_t top = first + (kBladeParts - 1) * 2;
        indices.insert(indices.end(), {top, top + 1, top + 2});
    }
    const GLuint vertexBuffer = createBuffer(GL_ARRAY_BUFFER, vertices.data(), vertices.size() * sizeof(BladeVertex));
    GLuint indexBuffer = 0;
    for (size_t level = 0; level < grass_.size(); ++level) {
        Batch& batch = grass_[level];
        batch.vertexArray = createVertexArray();
        if (!indexBuffer) indexBuffer = createBuffer(GL_ELEMENT_ARRAY_BUFFER, indices.data(), indices.size() * sizeof(uint32_t));
        gl::BindBuffer(GL_ELEMENT_ARRAY_BUFFER, indexBuffer);
        gl::BindBuffer(GL_ARRAY_BUFFER, vertexBuffer);
        attribute(0, 4, sizeof(BladeVertex), 0);
        attribute(1, 2, sizeof(BladeVertex), offsetof(BladeVertex, up));
        batch.instances = createBuffer(GL_ARRAY_BUFFER, nullptr, 0);
        attribute(2, 2, sizeof(Vec2), 0, 1);
        batch.count = GLsizei(blades >> level) * (kBladeParts * 6 - 3);
    }
}

void Scenery::drawGrass(GLuint program, const World& world, const Mat4& viewProjection, Vec3 eye, const std::vector<std::array<float, 4>>& bodies) {
    const float reach = p_.graphics.grass_distance;
    if (reach <= 0 || p_.graphics.grass_density <= 0) return;
    updateMeadow(world);
    gl::ActiveTexture(GL_TEXTURE0 + kMeadowUnit);
    gl::BindTexture(GL_TEXTURE_2D, meadow_);
    gl::ActiveTexture(GL_TEXTURE0);
    set(program, "uMeadow", kMeadowUnit);
    set(program, "uTile", kTile);
    set(program, "uGrassDistance", reach);
    set(program, "uGrassHeight", p_.graphics.grass_height);
    const int count = std::min(int(bodies.size()), kMostBodies);
    set(program, "uBodyCount", count);
    if (count) gl::Uniform4fv(gl::GetUniformLocation(program, "uBodies"), count, bodies[0].data());

    const Frustum frustum(viewProjection);
    std::array<std::vector<Vec2>, 5> places;
    for (const Tile& tile : tiles_) {
        const Vec3 nearest{std::clamp(eye.x, tile.low.x, tile.high.x), std::clamp(eye.y, tile.low.y, tile.high.y), std::clamp(eye.z, tile.low.z, tile.high.z)};
        const float distance = length(eye - nearest);
        if (distance > reach || !frustum.seesBox(tile.low, tile.high)) continue;
        // Same rule as in kGrassVertex: part of the blades that remain at a distance.
        const float kept = 1 / (1 + distance * distance / (20 * 20));
        size_t level = 0;
        while (level + 1 < places.size() && kept < 1 / float(2 << level)) ++level;
        places[level].push_back(flat(tile.low));
    }
    for (size_t level = 0; level < places.size(); ++level) {
        if (places[level].empty()) continue;
        gl::BindBuffer(GL_ARRAY_BUFFER, grass_[level].instances);
        gl::BufferData(GL_ARRAY_BUFFER, GLsizeiptr(places[level].size() * sizeof(Vec2)), places[level].data(), GL_STREAM_DRAW);
        gl::BindVertexArray(grass_[level].vertexArray);
        gl::DrawElementsInstanced(GL_TRIANGLES, grass_[level].count, GL_UNSIGNED_INT, nullptr, GLsizei(places[level].size()));
    }
}

void Scenery::placeStones(const World& world) {
    for (int shape = 0; shape < kShapes; ++shape)
        for (int detail = 0; detail < kDetails; ++detail) {
            const Triangles mesh = stone(detail ? 2 : 4, 100 + uint64_t(shape));
            Batch& batch = shapes_[size_t(shape)][size_t(detail)];
            batch.vertexArray = createVertexArray();
            batch.count = GLsizei(mesh.size());
            createBuffer(GL_ARRAY_BUFFER, mesh.data(), mesh.size() * sizeof(Vertex));
            attribute(0, 3, sizeof(Vertex), offsetof(Vertex, position));
            attribute(1, 3, sizeof(Vertex), offsetof(Vertex, normal));
            batch.instances = createBuffer(GL_ARRAY_BUFFER, nullptr, 0);
            attribute(2, 3, sizeof(Instance), offsetof(Instance, position), 1);
            attribute(3, 3, sizeof(Instance), offsetof(Instance, scale), 1);
            attribute(4, 1, sizeof(Instance), offsetof(Instance, yaw), 1);
            attribute(5, 3, sizeof(Instance), offsetof(Instance, color), 1);
        }

    const Terrain& t = world.terrain;
    Random random(uint64_t(p_.terrain.seed) * 1000 + 77);
    int placed = 0;
    for (int attempt = 0; attempt < p_.graphics.stones * 30 && placed < p_.graphics.stones; ++attempt) {
        // Stones lie together where they have rolled.
        const float half = t.size() / 2 - 20, x = random.range(-half, half), z = random.range(-half, half);
        const float altitude = t.height(x, z) - p_.terrain.sea_level, slope = t.slopeDegrees(x, z);
        if (altitude < 9 || slope < 16 || slope > 62) continue;
        const int group = random.integer(2, 9);
        for (int k = 0; k < group && placed < p_.graphics.stones; ++k) {
            const float a = random.range(0, 2 * kPi), r = 7 * random.uniform(), px = x + std::cos(a) * r, pz = z + std::sin(a) * r;
            const float steep = t.slopeDegrees(px, pz);
            if (steep < 10 || steep > 62 || t.riverDistance(px, pz) < 1.5f) continue;
            // The large ones only where no creature can walk: they are not solid.
            const float u = random.uniform(), size = steep > p_.creatures.max_slope + 4 ? 0.4f + 1.9f * u * u * u : 0.12f + 0.55f * u * u * u;
            const float shade = random.range(0.82f, 1.12f);
            const Vec3 c = p_.colors.rock * shade;
            stones_[size_t(random.integer(0, kShapes - 1))].push_back({{px, t.height(px, pz) + size * 0.12f, pz}, {size * random.range(0.85f, 1.2f), size, size}, random.range(0, 2 * kPi), c});
            ++placed;
        }
    }
}

void Scenery::drawStones(const Mat4& viewProjection, Vec3 eye, bool shadowsOnly) const {
    const Frustum frustum(viewProjection);
    std::array<std::vector<Instance>, kDetails> visible;
    for (size_t shape = 0; shape < kShapes; ++shape) {
        for (auto& list : visible) list.clear();
        for (const Instance& s : stones_[shape]) {
            const float size = s.scale.y, distance = length(s.position - eye);
            if (size < distance * 0.0012f || !frustum.seesSphere(s.position, size * 1.3f)) continue;
            visible[shadowsOnly || size < distance * 0.02f].push_back(s);
        }
        for (size_t detail = 0; detail < kDetails; ++detail) {
            const Batch& batch = shapes_[shape][detail];
            drawInstances(batch.vertexArray, batch.instances, batch.count, visible[detail]);
        }
    }
}
