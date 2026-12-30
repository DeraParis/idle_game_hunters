#include "frontend/Renderer.hpp"

#include <cstddef>
#include <stdexcept>

#include "frontend/Bodies.hpp"
#include "frontend/Buildings.hpp"
#include "frontend/Shaders.hpp"

namespace {

struct Vertex {
    Vec3 position, normal;
};

struct TerrainVertex {
    Vec3 position;
    int8_t normal[3];
    int8_t riverDistance;  // in kRiverUnits, 127 = far away
};
constexpr float kRiverUnits = 8;  // steps per meter

constexpr int kChunkCells = 64;

// The volume seen through a projection matrix, perspective or orthographic.
class Frustum {
public:
    explicit Frustum(const Mat4& m) {
        for (int i = 0; i < 6; ++i) {
            const int row = i / 2;
            const float sign = i % 2 ? -1.0f : 1.0f;
            const auto k = [&](int c) { return m.m[size_t(c * 4 + 3)] + sign * m.m[size_t(c * 4 + row)]; };
            const Vec3 n{k(0), k(1), k(2)};
            const float inv = 1 / length(n);
            planes_[size_t(i)] = {n * inv, k(3) * inv};
        }
    }
    bool seesSphere(Vec3 center, float radius) const {
        for (const Plane& p : planes_)
            if (dot(p.normal, center) + p.offset < -radius) return false;
        return true;
    }
    bool seesBox(Vec3 low, Vec3 high) const {
        for (const Plane& p : planes_) {
            const Vec3 corner{p.normal.x > 0 ? high.x : low.x, p.normal.y > 0 ? high.y : low.y,
                              p.normal.z > 0 ? high.z : low.z};
            if (dot(p.normal, corner) + p.offset < 0) return false;
        }
        return true;
    }

private:
    struct Plane { Vec3 normal; float offset; };
    std::array<Plane, 6> planes_;
};

struct BirdVertex {
    Vec3 position;  // for a wingspan of 1, looking towards -z
    float part;     // 0 = body, 1 = wing, 2 = beak
};

struct BirdInstance {
    Vec3 position, facing;
    float roll, innerFlap, outerFlap, fold;
    Vec3 color;
};

struct WalkerInstance {
    Vec3 position;
    float scale;
    float yaw, phase, swing, roll;
    float light;
};

struct BlobInstance {
    Vec3 position;
    float radius;
};

constexpr Vec3 kGorillaMouth{0, 1.56f, 1.42f};  // where it carries a fruit

struct WaterVertex {
    Vec3 position;
    float along, across, fade;
};

struct Instance {
    Vec3 position, scale;
    float yaw;
    Vec3 color;
};

GLuint createBuffer(GLenum target, const void* data, size_t bytes) {
    GLuint buffer;
    gl::GenBuffers(1, &buffer);
    gl::BindBuffer(target, buffer);
    gl::BufferData(target, GLsizeiptr(bytes), data, GL_STATIC_DRAW);
    return buffer;
}

GLuint createVertexArray() {
    GLuint array;
    gl::GenVertexArrays(1, &array);
    gl::BindVertexArray(array);
    return array;
}

void attribute(GLuint location, int components, size_t stride, size_t offset, GLuint divisor = 0) {
    gl::EnableVertexAttribArray(location);
    gl::VertexAttribPointer(location, components, GL_FLOAT, GL_FALSE, GLsizei(stride),
                            reinterpret_cast<const void*>(offset));
    gl::VertexAttribDivisor(location, divisor);
}

void set(GLuint program, const char* name, float v) { gl::Uniform1f(gl::GetUniformLocation(program, name), v); }
void set(GLuint program, const char* name, int v) { gl::Uniform1i(gl::GetUniformLocation(program, name), v); }
void set(GLuint program, const char* name, Vec3 v) {
    gl::Uniform3f(gl::GetUniformLocation(program, name), v.x, v.y, v.z);
}
void set(GLuint program, const char* name, const Mat4& v) {
    gl::UniformMatrix4fv(gl::GetUniformLocation(program, name), 1, GL_FALSE, v.m.data());
}

template <class T>
void drawInstances(GLuint vertexArray, GLuint buffer, GLsizei vertexCount, const std::vector<T>& instances) {
    if (instances.empty()) return;
    gl::BindBuffer(GL_ARRAY_BUFFER, buffer);
    gl::BufferData(GL_ARRAY_BUFFER, GLsizeiptr(instances.size() * sizeof(T)), instances.data(), GL_STREAM_DRAW);
    gl::BindVertexArray(vertexArray);
    gl::DrawArraysInstanced(GL_TRIANGLES, 0, vertexCount, GLsizei(instances.size()));
}

using Triangles = std::vector<Vertex>;

void addFlat(Triangles& out, Vec3 a, Vec3 b, Vec3 c) {  // counter-clockwise from outside
    const Vec3 n = normalize(cross(b - a, c - a));
    out.insert(out.end(), {{a, n}, {b, n}, {c, n}});
}

// Unit radius at the bottom, unit height.
Triangles frustum(int sides, float topRadius, bool caps = true) {
    Triangles out;
    for (int i = 0; i < sides; ++i) {
        const float a0 = 2 * kPi * float(i) / float(sides), a1 = 2 * kPi * float(i + 1) / float(sides);
        const Vec3 p0{std::cos(a0), 0, std::sin(a0)}, p1{std::cos(a1), 0, std::sin(a1)};
        const Vec3 q0 = p0 * topRadius + Vec3{0, 1, 0}, q1 = p1 * topRadius + Vec3{0, 1, 0};
        addFlat(out, p1, p0, q0);
        if (topRadius > 0) {
            addFlat(out, p1, q0, q1);
            if (caps) addFlat(out, q1, q0, {0, 1, 0});
        }
        if (caps) addFlat(out, p0, p1, {0, 0, 0});
    }
    return out;
}

// Sphere of radius 1, dented like foliage or smooth.
Triangles ball(int subdivisions, bool foliage) {
    std::vector<std::array<Vec3, 3>> faces;
    for (const float sx : {-1.0f, 1.0f})
        for (const float sy : {-1.0f, 1.0f})
            for (const float sz : {-1.0f, 1.0f}) {
                std::array<Vec3, 3> f{Vec3{sx, 0, 0}, Vec3{0, sy, 0}, Vec3{0, 0, sz}};
                if (sx * sy * sz < 0) std::swap(f[1], f[2]);
                faces.push_back(f);
            }
    for (int s = 0; s < subdivisions; ++s) {
        std::vector<std::array<Vec3, 3>> finer;
        for (const auto& [a, b, c] : faces) {
            const Vec3 ab = normalize(a + b), bc = normalize(b + c), ca = normalize(c + a);
            finer.insert(finer.end(), {{a, ab, ca}, {ab, b, bc}, {ca, bc, c}, {ab, bc, ca}});
        }
        faces = std::move(finer);
    }
    const auto dent = [&](Vec3 v) { return foliage ? v * blobSurface(v) : v; };
    Triangles out;
    for (const auto& [a, b, c] : faces) addFlat(out, dent(a), dent(b), dent(c));
    if (!foliage)
        for (Vertex& v : out) v.normal = normalize(v.position);
    return out;
}

Vec3 linear(Vec3 c) { return {std::pow(c.x, 2.2f), std::pow(c.y, 2.2f), std::pow(c.z, 2.2f)}; }  // from sRGB
Vec3 lighter(Vec3 c) { return {mix(c.x, 1, 0.4f), mix(c.y, 1, 0.4f), mix(c.z, 1, 0.4f)}; }

// Depth at which the sea reaches its darkest color.
float seaDeepDepth(const Parameters& p) { return p.terrain.sea_depth * 0.6f; }

std::string lit(const char* fragment) { return std::string(shaders::kCommon) + fragment; }

}  // namespace

Renderer::Renderer(const Parameters& parameters, const World& world)
    : p_(parameters), sun_(normalize(parameters.lighting.sun_direction)) {
    skyProgram_ = gl::buildProgram(shaders::kSkyVertex, lit(shaders::kSkyFragment));
    terrainProgram_ = gl::buildProgram(shaders::kTerrainVertex, lit(shaders::kTerrainFragment));
    objectProgram_ = gl::buildProgram(shaders::kObjectVertex, lit(shaders::kObjectFragment));
    waterProgram_ = gl::buildProgram(shaders::kWaterVertex, lit(shaders::kWaterFragment));
    terrainDepthProgram_ = gl::buildProgram(shaders::kTerrainVertex, shaders::kDepthFragment);
    objectDepthProgram_ = gl::buildProgram(shaders::kObjectVertex, shaders::kDepthFragment);

    birdProgram_ = gl::buildProgram(shaders::kBirdVertex, lit(shaders::kBirdFragment));

    walkerProgram_ = gl::buildProgram(shaders::kWalkerVertex, lit(shaders::kWalkerFragment));
    walkerDepthProgram_ = gl::buildProgram(shaders::kWalkerVertex, shaders::kDepthFragment);
    blobProgram_ = gl::buildProgram(shaders::kBlobVertex, shaders::kBlobFragment);

    sightProgram_ = gl::buildProgram(shaders::kSightVertex, shaders::kSightFragment);

    emptyVertexArray_ = createVertexArray();
    buildTerrain(p_, world.terrain);
    buildWater(world);

    const Triangles shapes[kBatchCount] = {
        frustum(7, kTrunkTopRatio), frustum(4, kTrunkTopRatio, false), frustum(kConeSides, 0), frustum(5, 0, false),
        ball(2, true), ball(1, true), ball(0, true), ball(2, false), ball(1, false)};
    for (int i = 0; i < kBatchCount; ++i) {
        Batch& batch = batches_[size_t(i)];
        batch.mesh = {createVertexArray(), GLsizei(shapes[i].size())};
        createBuffer(GL_ARRAY_BUFFER, shapes[i].data(), shapes[i].size() * sizeof(Vertex));
        attribute(0, 3, sizeof(Vertex), offsetof(Vertex, position));
        attribute(1, 3, sizeof(Vertex), offsetof(Vertex, normal));
        batch.instanceBuffer = createBuffer(GL_ARRAY_BUFFER, nullptr, 0);
        attribute(2, 3, sizeof(Instance), offsetof(Instance, position), 1);
        attribute(3, 3, sizeof(Instance), offsetof(Instance, scale), 1);
        attribute(4, 1, sizeof(Instance), offsetof(Instance, yaw), 1);
        attribute(5, 3, sizeof(Instance), offsetof(Instance, color), 1);
    }
    buildBird();
    buildBodies();
    buildHouses();
    buildBlob();
    buildSight();
    GLint largest = 0;
    gl::GetIntegerv(GL_MAX_TEXTURE_SIZE, &largest);
    shadowSize_ = std::clamp(p_.lighting.shadow_map_size, 256, int(largest));
    buildShadowMap(nearShadow_, p_.lighting.sharp_shadow_distance);
    buildShadowMap(farShadow_, std::min(p_.terrain.island_radius * 1.35f, p_.terrain.size * 0.71f));
    gl::Enable(GL_DEPTH_TEST);
    gl::Enable(GL_MULTISAMPLE);
    gl::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void Renderer::buildTerrain(const Parameters& p, const Terrain& terrain) {
    const int n = terrain.verticesPerSide();
    constexpr int kSide = kChunkCells + 1;
    // Below this depth the water is opaque, see kWaterFragment.
    const float hidden = p.terrain.sea_level - seaDeepDepth(p) * 0.6f - 0.5f;
    const float skirt = 8 * terrain.size() / float(n - 1);

    std::vector<TerrainVertex> vertices;
    for (int cj = 0; cj < n - 1; cj += kChunkCells)
        for (int ci = 0; ci < n - 1; ci += kChunkCells) {
            const size_t first = vertices.size();
            Chunk chunk{terrain.vertex(ci, cj), terrain.vertex(ci, cj), GLint(first), false};
            const auto add = [&](int di, int dj, float drop) {
                // The last chunks may stick out of the grid: fold them back onto its edge.
                const int i = std::min(ci + di, n - 1), j = std::min(cj + dj, n - 1);
                const Vec3 v = terrain.vertex(i, j), normal = terrain.vertexNormal(i, j) * 127;
                const float river = terrain.riverDistanceAt(i, j);
                chunk.low = {std::min(chunk.low.x, v.x), std::min(chunk.low.y, v.y), std::min(chunk.low.z, v.z)};
                chunk.high = {std::max(chunk.high.x, v.x), std::max(chunk.high.y, v.y), std::max(chunk.high.z, v.z)};
                chunk.hasRiver = chunk.hasRiver || river < 0;
                vertices.push_back({v - Vec3{0, drop, 0},
                                    {int8_t(normal.x), int8_t(normal.y), int8_t(normal.z)},
                                    int8_t(std::clamp(river * kRiverUnits, -127.0f, 127.0f))});
            };
            for (int j = 0; j < kSide; ++j)
                for (int i = 0; i < kSide; ++i) add(i, j, 0);
            if (chunk.high.y < hidden) {
                vertices.resize(first);
                continue;
            }
            // Skirts hang from the four edges and fill the gaps between levels of detail.
            for (int k = 0; k < kSide; ++k) add(k, 0, skirt);
            for (int k = 0; k < kSide; ++k) add(k, kChunkCells, skirt);
            for (int k = 0; k < kSide; ++k) add(0, k, skirt);
            for (int k = 0; k < kSide; ++k) add(kChunkCells, k, skirt);
            chunks_.push_back(chunk);
        }

    std::vector<uint16_t> indices;  // shared by all chunks
    for (size_t level = 0; level < levels_.size(); ++level) {
        const size_t first = indices.size();
        const int step = 1 << level;
        const auto grid = [](int i, int j) { return uint16_t(j * kSide + i); };
        const auto hanging = [](int side, int k) { return uint16_t(kSide * kSide + side * kSide + k); };
        for (int j = 0; j < kChunkCells; j += step)
            for (int i = 0; i < kChunkCells; i += step) {
                // Same diagonal as Terrain::height() and Terrain::pushOut().
                const uint16_t a = grid(i, j), b = grid(i, j + step), c = grid(i + step, j), d = grid(i + step, j + step);
                indices.insert(indices.end(), {a, b, c, c, b, d});
            }
        for (int k = 0; k < kChunkCells; k += step) {
            const int e = kChunkCells, m = k + step;
            const auto wall = [&](uint16_t a, uint16_t b, uint16_t lowA, uint16_t lowB) {
                indices.insert(indices.end(), {lowA, lowB, b, lowA, b, a});
            };
            wall(grid(m, 0), grid(k, 0), hanging(0, m), hanging(0, k));
            wall(grid(k, e), grid(m, e), hanging(1, k), hanging(1, m));
            wall(grid(0, k), grid(0, m), hanging(2, k), hanging(2, m));
            wall(grid(e, m), grid(e, k), hanging(3, m), hanging(3, k));
        }
        levels_[level] = {GLsizei(indices.size() - first), first * sizeof(uint16_t)};
    }

    terrainVertexArray_ = createVertexArray();
    createBuffer(GL_ARRAY_BUFFER, vertices.data(), vertices.size() * sizeof(TerrainVertex));
    createBuffer(GL_ELEMENT_ARRAY_BUFFER, indices.data(), indices.size() * sizeof(uint16_t));
    attribute(0, 3, sizeof(TerrainVertex), offsetof(TerrainVertex, position));
    gl::EnableVertexAttribArray(1);
    gl::VertexAttribPointer(1, 4, GL_BYTE, GL_FALSE, sizeof(TerrainVertex),
                            reinterpret_cast<const void*>(offsetof(TerrainVertex, normal)));

    // The water shader reads the ground height to know its own depth.
    gl::GenTextures(1, &heightMap_);
    gl::BindTexture(GL_TEXTURE_2D, heightMap_);
    gl::PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    gl::TexImage2D(GL_TEXTURE_2D, 0, GL_R32F, n, n, 0, GL_RED, GL_FLOAT, terrain.heights().data());
    for (const GLenum filter : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER})
        gl::TexParameteri(GL_TEXTURE_2D, filter, GL_LINEAR);
    for (const GLenum wrap : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T})
        gl::TexParameteri(GL_TEXTURE_2D, wrap, GL_CLAMP_TO_EDGE);
}

void Renderer::buildWater(const World& world) {
    const auto upload = [](const std::vector<WaterVertex>& vertices) {
        const Mesh mesh{createVertexArray(), GLsizei(vertices.size())};
        createBuffer(GL_ARRAY_BUFFER, vertices.data(), vertices.size() * sizeof(WaterVertex));
        attribute(0, 3, sizeof(WaterVertex), offsetof(WaterVertex, position));
        attribute(1, 2, sizeof(WaterVertex), offsetof(WaterVertex, along));
        attribute(2, 1, sizeof(WaterVertex), offsetof(WaterVertex, fade));
        return mesh;
    };

    const float e = p_.camera.far_plane + p_.camera.max_distance_from_center, y = world.seaLevel;
    const auto corner = [&](float x, float z) { return WaterVertex{{x, y, z}, x, z, 1}; };
    sea_ = upload({corner(-e, -e), corner(-e, e), corner(e, -e), corner(e, -e), corner(-e, e), corner(e, e)});

    std::vector<WaterVertex> vertices;
    for (const River& river : world.terrain.rivers()) {
        // One cross-section per point, wide enough to end inside the banks.
        std::vector<std::array<WaterVertex, 2>> sections;
        float along = 0;
        for (size_t i = 0; i < river.size(); ++i) {
            const RiverPoint &q = river[i], &before = river[i > 3 ? i - 3 : 0],
                             &after = river[std::min(i + 3, river.size() - 1)];
            const Vec3 flow = normalize(Vec3{after.x - before.x, 0, after.z - before.z});
            if (i > 0) along += std::hypot(q.x - river[i - 1].x, q.z - river[i - 1].z);
            const float opening = smoothstep(0, 12, along);
            const float half = q.halfWidth + p_.rivers.bank_width * 0.5f * opening;
            // Dissolve into the sea at the mouth.
            const float fade = smoothstep(0.03f, 1.5f, q.waterLevel - world.seaLevel) * opening;
            const Vec3 middle{q.x, q.waterLevel, q.z}, side{-flow.z * half, 0, flow.x * half};
            sections.push_back({WaterVertex{middle - side, along, -half, fade},
                                WaterVertex{middle + side, along, half, fade}});
        }
        for (size_t i = 0; i + 1 < sections.size(); ++i) {
            const auto &a = sections[i], &b = sections[i + 1];
            vertices.insert(vertices.end(), {a[0], a[1], b[0], b[0], a[1], b[1]});
        }
    }
    rivers_ = upload(vertices);
}

void Renderer::buildShadowMap(ShadowMap& map, float extent) {
    gl::GenTextures(1, &map.texture);
    gl::BindTexture(GL_TEXTURE_2D, map.texture);
    gl::TexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, shadowSize_, shadowSize_, 0, GL_DEPTH_COMPONENT,
                   GL_UNSIGNED_INT, nullptr);
    for (const GLenum filter : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER})
        gl::TexParameteri(GL_TEXTURE_2D, filter, GL_LINEAR);
    for (const GLenum wrap : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T})
        gl::TexParameteri(GL_TEXTURE_2D, wrap, GL_CLAMP_TO_EDGE);
    gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);

    gl::GenFramebuffers(1, &map.framebuffer);
    gl::BindFramebuffer(GL_FRAMEBUFFER, map.framebuffer);
    gl::FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, map.texture, 0);
    gl::DrawBuffer(GL_NONE);
    gl::ReadBuffer(GL_NONE);
    if (gl::CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("cannot create the shadow map framebuffer");
    gl::BindFramebuffer(GL_FRAMEBUFFER, 0);

    map.extent = extent;
    // Deep enough for mountains outside the square to cast their shadow into it.
    map.depthRange = 4 * extent + 4 * p_.mountains.height;
}

void Renderer::drawTerrain(const Mat4& viewProjection, Vec3 eye) {
    const Frustum frustum(viewProjection);
    gl::BindVertexArray(terrainVertexArray_);
    // Near to far: the GPU then skips the pixels hidden behind hills.
    const auto distanceTo = [&](const Chunk& chunk) {
        const Vec3 nearest{std::clamp(eye.x, chunk.low.x, chunk.high.x), std::clamp(eye.y, chunk.low.y, chunk.high.y),
                           std::clamp(eye.z, chunk.low.z, chunk.high.z)};
        return length(eye - nearest);
    };
    visibleChunks_.clear();
    for (const Chunk& chunk : chunks_)
        if (frustum.seesBox(chunk.low, chunk.high)) visibleChunks_.push_back({distanceTo(chunk), &chunk});
    std::sort(visibleChunks_.begin(), visibleChunks_.end());
    for (const auto& [distance, chunk] : visibleChunks_) {
        int level = 0;
        while (level + 1 < int(levels_.size()) && distance > p_.detail.terrain_distance * float(1 << level)) ++level;
        // Coarser triangles would bridge over the narrow river beds and hide the water.
        if (chunk->hasRiver) level = std::min(level, 1);
        const Level& l = levels_[size_t(level)];
        gl::DrawElementsBaseVertex(GL_TRIANGLES, l.count, GL_UNSIGNED_SHORT, reinterpret_cast<const void*>(l.offset),
                                   chunk->firstVertex);
    }
}

void Renderer::drawForest(const Forest& forest, const Mat4& viewProjection, Vec3 eye, bool shadowsOnly) {
    const Frustum frustum(viewProjection);
    static std::array<std::vector<Instance>, kBatchCount> instances;  // reused to avoid allocations
    for (auto& list : instances) list.clear();
    const float r = p_.fruits.radius;
    for (const Tree& tree : forest.trees()) {
        if (!tree.standing) {
            const TreePart& trunk = tree.parts[0];  // a stump remains
            if (!shadowsOnly && length(tree.position - eye) < p_.detail.tree_distance)
                instances[kTrunks].push_back({trunk.position, {trunk.scale.x, 0.45f, trunk.scale.z}, trunk.yaw, trunk.color});
            continue;
        }
        const float halfHeight = (tree.top - tree.position.y) / 2;
        const Vec3 center = tree.position + Vec3{0, halfHeight, 0};
        if (!frustum.seesSphere(center, std::hypot(tree.boundingRadius, halfHeight) + r)) continue;
        const float distance = length(center - eye);
        // Simple meshes fit inside the detailed ones, so they never cast a shadow on them.
        const bool far = shadowsOnly || distance > p_.detail.tree_distance;
        const bool veryFar = distance > p_.detail.tree_distance * 3;
        const bool selected = tree.id == selectedTree_;
        for (const TreePart& part : tree.parts) {
            const int batch = part.shape == PartShape::Trunk  ? (far ? kFarTrunks : kTrunks)
                              : part.shape == PartShape::Cone ? (far ? kFarCones : kCones)
                              : veryFar                       ? kVeryFarBlobs
                              : far                           ? kFarBlobs
                                                              : kBlobs;
            instances[size_t(batch)].push_back({part.position, part.scale, part.yaw, selected ? lighter(part.color) : part.color});
        }
        if (!veryFar && !shadowsOnly)
            for (const Fruit& fruit : tree.fruits)
                if (fruit.ripe) instances[far ? kFarFruits : kFruits].push_back({fruit.position, {r, r, r}, 0, tree.fruitColor});
    }
    for (size_t i = 0; i < kBatchCount; ++i)
        drawInstances(batches_[i].mesh.vertexArray, batches_[i].instanceBuffer, batches_[i].mesh.count, instances[i]);
}

void Renderer::buildBird() {
    std::vector<BirdVertex> v;
    const auto triangle = [&](Vec3 a, Vec3 b, Vec3 c, float part) { v.insert(v.end(), {{a, part}, {b, part}, {c, part}}); };
    // The body is a tube through these rings, from the beak to the rump.
    struct Ring { float z, y, radius; };
    constexpr Ring rings[] = {{-0.35f, 0.030f, 0}, {-0.31f, 0.040f, 0.010f}, {-0.272f, 0.046f, 0.020f}, {-0.262f, 0.048f, 0.032f},
                              {-0.24f, 0.052f, 0.046f}, {-0.21f, 0.053f, 0.052f}, {-0.18f, 0.045f, 0.049f}, {-0.14f, 0.030f, 0.052f},
                              {-0.09f, 0.012f, 0.066f}, {-0.03f, 0, 0.075f}, {0.03f, -0.002f, 0.070f}, {0.09f, 0.002f, 0.054f},
                              {0.15f, 0.008f, 0.032f}, {0.21f, 0.014f, 0}};
    constexpr int kSides = 12;
    for (size_t r = 0; r + 1 < std::size(rings); ++r)
        for (int i = 0; i < kSides; ++i) {
            const auto point = [&](const Ring& ring, int side) {
                const float a = 2 * kPi * float(side) / float(kSides);
                return Vec3{std::cos(a) * ring.radius, ring.y + std::sin(a) * ring.radius, ring.z};
            };
            const Vec3 a = point(rings[r], i), b = point(rings[r], i + 1), c = point(rings[r + 1], i), d = point(rings[r + 1], i + 1);
            const float part = r < 2 ? 2 : 0;
            triangle(a, b, c, part);
            triangle(c, b, d, part);
        }
    for (int i = -2; i <= 2; ++i) {  // tail: a fan of feathers
        const float a = float(i) * 0.16f, y = 0.018f - 0.004f * float(std::abs(i));
        const auto at = [&](float along, float across) {
            return Vec3{std::sin(a) * along + std::cos(a) * across, y, 0.13f + std::cos(a) * along - std::sin(a) * across};
        };
        triangle(at(0, -0.012f), at(0, 0.012f), at(0.19f, -0.022f), 0);
        triangle(at(0.19f, -0.022f), at(0, 0.012f), at(0.19f, 0.022f), 0);
        triangle(at(0.19f, -0.022f), at(0.19f, 0.022f), at(0.215f, 0), 0);
    }
    for (const float s : {-1.0f, 1.0f}) {
        for (int i = 0; i < 6; ++i) {  // eye
            const auto at = [&](int k) { return Vec3{s * 0.0475f, 0.064f + 0.009f * std::sin(float(k) * kPi / 3), -0.232f + 0.009f * std::cos(float(k) * kPi / 3)}; };
            triangle({s * 0.052f, 0.064f, -0.232f}, at(i), at(i + 1), 3);
        }
        // Wing: a curved front edge, and feathers that end separately at the back.
        constexpr int kFeathers = 14;
        const auto front = [](float t) { return -0.09f - 0.045f * std::sin(t * kPi * 0.8f) + 0.14f * t * t * t; };
        const auto back = [](float t) { return 0.09f - 0.02f * t + 0.05f * std::sin(t * kPi) - 0.01f * t * t; };
        const auto x = [&](float t) { return s * (0.04f + 0.44f * t); };
        const auto thick = [](float t) { return 0.02f + 0.012f * (1 - t); };
        for (int i = 0; i < kFeathers; ++i) {
            const float t0 = float(i) / kFeathers, t1 = float(i + 1) / kFeathers, tm = (t0 + t1) / 2;
            const auto mid = [&](float t) { return mix(front(t), back(t), 0.35f); };
            const Vec3 a{x(t0), 0.018f, front(t0)}, b{x(t1), 0.018f, front(t1)};
            const Vec3 c{x(t0), 0.012f + thick(t0), mid(t0)}, d{x(t1), 0.012f + thick(t1), mid(t1)};
            const float shorter = back(t0) - 0.035f;
            const Vec3 e{x(t0), 0.012f, std::max(shorter, mid(t0) + 0.01f)}, f{x(t1), 0.012f, std::max(back(t1) - 0.035f, mid(t1) + 0.01f)};
            const Vec3 tip{x(tm) + s * 0.025f * tm, 0.010f, std::max(back(tm), mid(tm) + 0.03f) + 0.02f * tm};
            triangle(a, b, c, 1);
            triangle(c, b, d, 1);
            triangle(c, d, e, 1);
            triangle(e, d, f, 1);
            triangle(e, f, tip, 1);
        }
    }
    bird_.mesh = {createVertexArray(), GLsizei(v.size())};
    createBuffer(GL_ARRAY_BUFFER, v.data(), v.size() * sizeof(BirdVertex));
    attribute(0, 4, sizeof(BirdVertex), 0);
    bird_.instanceBuffer = createBuffer(GL_ARRAY_BUFFER, nullptr, 0);
    attribute(1, 3, sizeof(BirdInstance), offsetof(BirdInstance, position), 1);
    attribute(2, 3, sizeof(BirdInstance), offsetof(BirdInstance, facing), 1);
    attribute(3, 4, sizeof(BirdInstance), offsetof(BirdInstance, roll), 1);
    attribute(4, 3, sizeof(BirdInstance), offsetof(BirdInstance, color), 1);
}

void Renderer::drawBirds(const Birds& birds) {
    std::vector<BirdInstance> instances;
    for (const Flock& flock : birds.flocks())
        for (const Bird& b : flock.birds)
            // Flocks updated less often are drawn a little ahead, so they move smoothly.
            // The wing tips follow the arms with a delay.
            instances.push_back({b.position + b.velocity * flock.pending, b.facing, b.roll, 0.1f + 0.75f * b.flapStrength * std::sin(b.flapPhase),
                                 0.05f + 1.0f * b.flapStrength * std::sin(b.flapPhase - 0.9f), b.fold, flock.color});
    drawInstances(bird_.mesh.vertexArray, bird_.instanceBuffer, bird_.mesh.count, instances);
}

template <class T>
void Renderer::drawIndexed(const Batch& batch, const std::vector<T>& instances) {
    if (instances.empty()) return;
    gl::BindBuffer(GL_ARRAY_BUFFER, batch.instanceBuffer);
    gl::BufferData(GL_ARRAY_BUFFER, GLsizeiptr(instances.size() * sizeof(T)), instances.data(), GL_STREAM_DRAW);
    gl::BindVertexArray(batch.mesh.vertexArray);
    gl::DrawElementsInstanced(GL_TRIANGLES, batch.mesh.count, GL_UNSIGNED_INT, nullptr, GLsizei(instances.size()));
}

Renderer::Batch Renderer::walkerBatch(const WalkerMesh& m) {
    Batch batch;
    batch.mesh = {createVertexArray(), GLsizei(m.indices.size())};
    createBuffer(GL_ELEMENT_ARRAY_BUFFER, m.indices.data(), m.indices.size() * sizeof(uint32_t));
    createBuffer(GL_ARRAY_BUFFER, m.vertices.data(), m.vertices.size() * sizeof(WalkerVertex));
    attribute(0, 3, sizeof(WalkerVertex), offsetof(WalkerVertex, position));
    attribute(1, 3, sizeof(WalkerVertex), offsetof(WalkerVertex, normal));
    attribute(2, 3, sizeof(WalkerVertex), offsetof(WalkerVertex, color));
    attribute(3, 4, sizeof(WalkerVertex), offsetof(WalkerVertex, swing));
    batch.instanceBuffer = createBuffer(GL_ARRAY_BUFFER, nullptr, 0);
    attribute(4, 4, sizeof(WalkerInstance), offsetof(WalkerInstance, position), 1);
    attribute(5, 4, sizeof(WalkerInstance), offsetof(WalkerInstance, yaw), 1);
    attribute(6, 1, sizeof(WalkerInstance), offsetof(WalkerInstance, light), 1);
    return batch;
}

void Renderer::buildBodies() {
    for (const Sex sex : {Sex::Male, Sex::Female}) {
        const Sculpture gorilla = gorillaBody(sex), human = humanBody(sex), goat = goatBody(sex), rabbit = rabbitBody(sex);
        const auto levels = [](const Sculpture& body, float near, float far) {
            return Levels{walkerBatch(body.mesh(near)), walkerBatch(body.mesh(far))};
        };
        gorillas_[size_t(sex)] = levels(gorilla, 0.030f, 0.065f);
        humans_[size_t(sex)] = levels(human, 0.017f, 0.038f);
        goats_[size_t(sex)] = levels(goat, 0.022f, 0.046f);
        rabbits_[size_t(sex)] = levels(rabbit, 0.021f, 0.05f);
    }
}

void Renderer::buildHouses() {
    for (const HouseState state : {HouseState::BeingBuilt, HouseState::Built, HouseState::Ruin})
        houses_[size_t(state)] = {walkerBatch(houseModel(state, true)), walkerBatch(houseModel(state, false))};
}

// All the creatures that walk, if they are in view. The far ones have fewer triangles.
void Renderer::drawWalkers(const Simulation& simulation, const Mat4& viewProjection, Vec3 eye) {
    const Frustum frustum(viewProjection);
    const auto draw = [&](const auto& species, const auto& creatures, const std::array<Levels, 2>& bodies, float step, float width, const auto& isHidden, float hop = 0) {
        std::array<std::array<std::vector<WalkerInstance>, 2>, 2> instances;
        for (const auto& c : creatures) {
            const Walker::Pose pose = c.pose(species.drawPart());
            const float scale = species.scale(c);
            if (isHidden(c) || !frustum.seesSphere(pose.position + Vec3{0, 1.2f * scale, 0}, 2.2f * scale)) continue;
            const bool far = length(pose.position - eye) > p_.detail.creature_distance;
            // Not all exactly of the same color.
            const float shade = 0.05f * std::sin(float(c.id) * 2.4f);
            const float leap = c.walking && c.isAlive() ? hop * scale * std::max(0.0f, std::sin(pose.walkPhase)) : 0;
            const Vec3 lying{0, c.isAlive() ? leap : (width - 0.5f) * scale, 0};  // the shader raises a dead body by 0.5
            instances[size_t(c.sex)][far].push_back({pose.position + lying, scale, pose.yaw, pose.walkPhase, c.walking ? step : 0.0f, c.isAlive() ? 0 : kPi / 2,
                                                     selectedCreature_.is(species, c.id) ? 0.25f : shade});
        }
        for (size_t sex = 0; sex < 2; ++sex)
            for (size_t far = 0; far < 2; ++far) drawIndexed(bodies[sex][far], instances[sex][far]);
    };
    const auto never = [](const auto&) { return false; };
    draw(simulation.gorillas(), simulation.gorillas().gorillas(), gorillas_, 0.5f, 0.5f, never);
    draw(simulation.humans(), simulation.humans().humans(), humans_, 0.6f, 0.2f, [](const Human& h) { return h.isInHouse(); });
    draw(simulation.goats(), simulation.goats().animals(), goats_, 0.6f, 0.26f, never);
    draw(simulation.rabbits(), simulation.rabbits().animals(), rabbits_, 0.75f, 0.3f, never, 0.35f);
}

// Only the houses in view. The far ones have fewer triangles, and so have the shadows.
void Renderer::drawHouses(const World& world, const Mat4& viewProjection, Vec3 eye, bool shadowsOnly) {
    const Frustum frustum(viewProjection);
    std::array<std::array<std::vector<WalkerInstance>, 2>, 3> instances;
    for (const House& h : world.houses) {
        if (!frustum.seesSphere(h.position + Vec3{0, kHouseHeight / 2, 0}, 4.2f)) continue;
        const bool far = shadowsOnly || length(h.position - eye) > p_.detail.house_distance;
        // Not all exactly of the same color.
        const float shade = 0.03f * std::sin(float(h.id) * 2.4f);
        instances[size_t(h.state)][far].push_back({h.position, 1, h.yaw, 0, 0, 0, h.id == selectedHouse_ ? 0.25f : shade});
    }
    for (size_t state = 0; state < instances.size(); ++state)
        for (size_t far = 0; far < 2; ++far) drawIndexed(houses_[state][far], instances[state][far]);
}

void Renderer::drawCarriedFruits(const Gorillas& gorillas) {
    std::vector<Instance> fruits;
    const float r = p_.fruits.radius;
    for (const Gorilla& g : gorillas.gorillas()) {
        if (!g.carriesFruit) continue;
        const Walker::Pose pose = g.pose(gorillas.drawPart());
        const Vec2 ahead = directionOf(pose.yaw) * kGorillaMouth.z;
        fruits.push_back({pose.position + Vec3{ahead.x, kGorillaMouth.y, ahead.z} * gorillas.scale(g), {r, r, r}, 0, g.fruitColor});
    }
    drawInstances(batches_[kFruits].mesh.vertexArray, batches_[kFruits].instanceBuffer, batches_[kFruits].mesh.count, fruits);
}

void Renderer::buildBlob() {
    std::vector<Vec2> v;
    constexpr int kSides = 16, kRings = 3;
    const auto point = [](int ring, int side) { return directionOf(float(side) * 2 * kPi / kSides) * (float(ring) / kRings); };
    for (int r = 0; r < kRings; ++r)
        for (int s = 0; s < kSides; ++s)
            v.insert(v.end(), {point(r, s), point(r + 1, s), point(r + 1, s + 1), point(r, s), point(r + 1, s + 1), point(r, s + 1)});
    blob_.mesh = {createVertexArray(), GLsizei(v.size())};
    createBuffer(GL_ARRAY_BUFFER, v.data(), v.size() * sizeof(Vec2));
    attribute(0, 2, sizeof(Vec2), 0);
    blob_.instanceBuffer = createBuffer(GL_ARRAY_BUFFER, nullptr, 0);
    attribute(1, 4, sizeof(BlobInstance), 0, 1);
}

void Renderer::buildSight() {
    std::vector<uint16_t> indices;
    for (int i = 0; i + 1 < ViewField::kSteps; ++i)
        for (int ray = 0; ray + 1 < ViewField::kRays; ++ray) {
            const auto a = uint16_t(i * ViewField::kRays + ray), b = uint16_t(a + ViewField::kRays);
            indices.insert(indices.end(), {a, uint16_t(a + 1), b, b, uint16_t(a + 1), uint16_t(b + 1)});
        }
    sight_ = {createVertexArray(), GLsizei(indices.size())};
    sightBuffer_ = createBuffer(GL_ARRAY_BUFFER, nullptr, 0);
    createBuffer(GL_ELEMENT_ARRAY_BUFFER, indices.data(), indices.size() * sizeof(uint16_t));
    attribute(0, 3, sizeof(ViewField::Point), offsetof(ViewField::Point, position));
    attribute(1, 1, sizeof(ViewField::Point), offsetof(ViewField::Point, seen));
}

// Field of view of the selected creature, in two colors: what it sees, and what is hidden.
void Renderer::drawSight(const World& world, const Mat4& viewProjection, Vec3 eye) {
    if (!selectedCreature_) return;
    const auto sight = selectedCreature_.species->sightOf(selectedCreature_.id);
    if (!sight) return;
    viewField_.update(*sight, world);
    const auto& points = viewField_.points();
    gl::UseProgram(sightProgram_);
    set(sightProgram_, "uViewProjection", viewProjection);
    set(sightProgram_, "uEye", eye);
    set(sightProgram_, "uSeen", p_.sight.seen_color);
    set(sightProgram_, "uHidden", p_.sight.hidden_color);
    set(sightProgram_, "uOpacity", p_.sight.opacity);
    gl::BindVertexArray(sight_.vertexArray);
    gl::BindBuffer(GL_ARRAY_BUFFER, sightBuffer_);
    gl::BufferData(GL_ARRAY_BUFFER, GLsizeiptr(points.size() * sizeof(points[0])), points.data(), GL_STREAM_DRAW);
    gl::DepthMask(GL_FALSE);
    gl::DrawElements(GL_TRIANGLES, sight_.count, GL_UNSIGNED_SHORT, nullptr);
    gl::DepthMask(GL_TRUE);
}

void Renderer::drawBlobs(const Simulation& simulation) {
    std::vector<BlobInstance> blobs;
    const Gorillas& gorillas = simulation.gorillas();
    const Humans& humans = simulation.humans();
    const auto addHerd = [&](const Herds& herd, float radius) {
        for (const HerdAnimal& a : herd.animals()) blobs.push_back({a.pose(herd.drawPart()).position, radius * herd.scale(a)});
    };
    addHerd(simulation.goats(), 0.95f);
    addHerd(simulation.rabbits(), 0.8f);
    for (const Gorilla& g : gorillas.gorillas())
        blobs.push_back({g.pose(gorillas.drawPart()).position, 1.3f * gorillas.scale(g)});
    for (const Human& h : humans.humans())
        if (!h.isInHouse()) blobs.push_back({h.pose(humans.drawPart()).position, 0.65f * humans.scale(h)});
    drawInstances(blob_.mesh.vertexArray, blob_.instanceBuffer, blob_.mesh.count, blobs);
}

void Renderer::renderShadows(ShadowMap& map, const World& world, Vec3 center, Vec3 eye) {
    const Vec3 up = std::abs(sun_.y) > 0.99f ? Vec3{0, 0, 1} : Vec3{0, 1, 0};
    // Move in whole texels, so that shadow edges do not crawl when the map follows the camera.
    const Vec3 right = normalize(cross(sun_ * -1, up)), top = cross(right, sun_ * -1);
    const float texel = 2 * map.extent / float(shadowSize_);
    const auto snap = [&](Vec3 axis) { return axis * (std::round(dot(center, axis) / texel) * texel - dot(center, axis)); };
    center += snap(right) + snap(top);
    map.matrix = orthographic(map.extent, 0, map.depthRange) * lookTo(center + sun_ * (map.depthRange / 2), sun_ * -1, up);

    gl::BindFramebuffer(GL_FRAMEBUFFER, map.framebuffer);
    gl::Viewport(0, 0, shadowSize_, shadowSize_);
    gl::Clear(GL_DEPTH_BUFFER_BIT);
    gl::UseProgram(terrainDepthProgram_);
    set(terrainDepthProgram_, "uViewProjection", map.matrix);
    drawTerrain(map.matrix, eye);
    gl::UseProgram(objectDepthProgram_);
    set(objectDepthProgram_, "uViewProjection", map.matrix);
    drawForest(world.forest, map.matrix, eye, true);
    gl::UseProgram(walkerDepthProgram_);
    set(walkerDepthProgram_, "uViewProjection", map.matrix);
    drawHouses(world, map.matrix, eye, true);
    gl::BindFramebuffer(GL_FRAMEBUFFER, 0);
}

// The world is static, so shadows only change when a tree falls, a house grows, or the camera
// leaves the middle of the sharp map. Drawing a map takes a good part of a frame: only one is
// drawn per frame, in turn when both are out of date.
void Renderer::updateShadows(const World& world, Vec3 eye) {
    const std::pair<int, int> revision{world.forest.revision(), world.housesRevision};
    const auto redraw = [&](ShadowMap& map, Vec3 center) {
        renderShadows(map, world, center, eye);
        map.center = center;
        map.revision = revision;
        lastShadow_ = &map;
    };
    const Vec3 below{eye.x, world.seaLevel, eye.z}, middle{0, world.seaLevel, 0};
    if (!lastShadow_) redraw(farShadow_, middle), redraw(nearShadow_, below);
    const bool nearIsOld = nearShadow_.revision != revision || length(below - nearShadow_.center) > nearShadow_.extent * 0.25f;
    const bool farIsOld = farShadow_.revision != revision;
    if (nearIsOld && !(farIsOld && lastShadow_ == &nearShadow_)) redraw(nearShadow_, below);
    else if (farIsOld) redraw(farShadow_, middle);
}

void Renderer::useLit(GLuint program, const Mat4& viewProjection, Vec3 eye) const {
    const auto& l = p_.lighting;
    gl::UseProgram(program);
    set(program, "uViewProjection", viewProjection);
    set(program, "uEye", eye);
    set(program, "uSunDirection", sun_);
    set(program, "uSunColor", linear(l.sun_color));
    set(program, "uSunIntensity", l.sun_intensity);
    set(program, "uAmbient", l.ambient_intensity);
    set(program, "uFogDensity", l.fog_density);
    set(program, "uSkyTop", linear(p_.colors.sky_top));
    set(program, "uSkyHorizon", linear(p_.colors.sky_horizon));
    set(program, "uShadowStrength", l.shadow_strength);
    const auto shadow = [&](const ShadowMap& map, const char* matrix, const char* sampler, const char* settings, int unit) {
        const float texel = 2 * map.extent / float(shadowSize_);
        set(program, matrix, map.matrix);
        set(program, sampler, unit);
        set(program, settings, Vec3{1 / float(shadowSize_), texel, (0.25f + texel) / map.depthRange});
    };
    shadow(nearShadow_, "uNearShadowMatrix", "uNearShadowMap", "uNearShadow", 0);
    shadow(farShadow_, "uFarShadowMatrix", "uFarShadowMap", "uFarShadow", 2);
}

void Renderer::draw(const Simulation& simulation, const Camera& camera, int bottom, int width, int height,
                    float time) {
    const World& world = simulation.world();
    updateShadows(world, camera.position());

    const float aspect = float(width) / float(height);
    const Mat4 viewProjection = camera.viewProjection(aspect);
    const Vec3 eye = camera.position();
    const auto& c = p_.colors;

    gl::Viewport(0, bottom, width, height);
    gl::Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    gl::ActiveTexture(GL_TEXTURE1);
    gl::BindTexture(GL_TEXTURE_2D, heightMap_);
    gl::ActiveTexture(GL_TEXTURE2);
    gl::BindTexture(GL_TEXTURE_2D, farShadow_.texture);
    gl::ActiveTexture(GL_TEXTURE0);
    gl::BindTexture(GL_TEXTURE_2D, nearShadow_.texture);

    gl::Enable(GL_CULL_FACE);  // ground and trees are closed, their back faces are never seen
    useLit(objectProgram_, viewProjection, eye);
    drawForest(world.forest, viewProjection, eye, false);
    drawCarriedFruits(simulation.gorillas());

    useLit(terrainProgram_, viewProjection, eye);
    set(terrainProgram_, "uSand", linear(c.sand));
    set(terrainProgram_, "uGrass", linear(c.grass));
    set(terrainProgram_, "uDryGrass", linear(c.dry_grass));
    set(terrainProgram_, "uRock", linear(c.rock));
    set(terrainProgram_, "uSnow", linear(c.snow));
    set(terrainProgram_, "uSeaLevel", world.seaLevel);
    set(terrainProgram_, "uSandHeight", c.sand_height);
    set(terrainProgram_, "uSnowHeight", c.snow_height);
    drawTerrain(viewProjection, eye);
    gl::Disable(GL_CULL_FACE);

    const auto useHeightMap = [&](GLuint program) {
        set(program, "uHeightMap", 1);
        set(program, "uTerrainSize", world.terrain.size());
        set(program, "uHeightMapSize", float(world.terrain.verticesPerSide()));
    };
    gl::UseProgram(blobProgram_);
    set(blobProgram_, "uViewProjection", viewProjection);
    useHeightMap(blobProgram_);
    gl::Enable(GL_BLEND);
    gl::DepthMask(GL_FALSE);
    drawBlobs(simulation);
    gl::DepthMask(GL_TRUE);
    gl::Disable(GL_BLEND);

    useLit(walkerProgram_, viewProjection, eye);
    drawWalkers(simulation, viewProjection, eye);
    drawHouses(world, viewProjection, eye, false);

    useLit(birdProgram_, viewProjection, eye);
    set(birdProgram_, "uWingspan", p_.birds.wingspan);
    drawBirds(simulation.birds());

    useLit(skyProgram_, viewProjection, eye);
    const Vec3 forward = camera.viewDirection();
    const Vec3 right = normalize(cross(forward, {0, 1, 0})), up = cross(right, forward);
    const float tangent = std::tan(radians(p_.camera.field_of_view_degrees) / 2);
    set(skyProgram_, "uViewForward", forward);
    set(skyProgram_, "uViewRight", right * (tangent * aspect));
    set(skyProgram_, "uViewUp", up * tangent);
    gl::DepthFunc(GL_LEQUAL);  // drawn at the far plane, only where nothing else is
    gl::BindVertexArray(emptyVertexArray_);
    gl::DrawArrays(GL_TRIANGLES, 0, 3);
    gl::DepthFunc(GL_LESS);

    useLit(waterProgram_, viewProjection, eye);
    useHeightMap(waterProgram_);
    set(waterProgram_, "uTime", time);
    set(waterProgram_, "uFlowSpeed", p_.rivers.flow_speed);
    gl::Enable(GL_BLEND);
    set(waterProgram_, "uRiver", 0);
    set(waterProgram_, "uShallow", linear(c.sea_shallow));
    set(waterProgram_, "uDeep", linear(c.sea_deep));
    set(waterProgram_, "uDeepDepth", seaDeepDepth(p_));
    gl::BindVertexArray(sea_.vertexArray);
    gl::DrawArrays(GL_TRIANGLES, 0, sea_.count);
    set(waterProgram_, "uRiver", 1);
    set(waterProgram_, "uShallow", linear(c.river));
    set(waterProgram_, "uDeep", linear(c.river * 0.8f));
    set(waterProgram_, "uDeepDepth", p_.rivers.depth);
    gl::BindVertexArray(rivers_.vertexArray);
    gl::DrawArrays(GL_TRIANGLES, 0, rivers_.count);
    drawSight(world, viewProjection, eye);
    gl::Disable(GL_BLEND);
}
