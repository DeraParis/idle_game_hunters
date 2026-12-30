#pragma once
#include <array>

#include "backend/Simulation.hpp"
#include "frontend/Camera.hpp"
#include "frontend/Gl.hpp"
#include "frontend/Sculpture.hpp"

// Draws the world with OpenGL 3.3. Its GL objects live as long as the context.
class Renderer {
public:
    Renderer(const Parameters& parameters, const World& world);

    // In the part of the window that starts at 'bottom', in pixels.
    void draw(const Simulation& simulation, const Camera& camera, int bottom, int width, int height, float time);

    // -1 and {} for none.
    void highlight(int tree, int house, Simulation::Selection creature) {
        selectedTree_ = tree, selectedHouse_ = house, selectedCreature_ = creature;
    }

private:
    struct Mesh {
        GLuint vertexArray = 0;
        GLsizei count = 0;
    };
    struct Batch {  // one shape drawn many times
        Mesh mesh;
        GLuint instanceBuffer = 0;
    };
    enum BatchIndex {
        kTrunks, kFarTrunks, kCones, kFarCones, kBlobs, kFarBlobs, kVeryFarBlobs, kFruits, kFarFruits, kBatchCount
    };
    struct Chunk {  // square piece of the ground
        Vec3 low, high;
        GLint firstVertex;
        bool hasRiver;
    };
    struct Level {  // indices of a chunk that uses every 2^n-th vertex
        GLsizei count;
        size_t offset;
    };
    struct ShadowMap {
        GLuint texture = 0, framebuffer = 0;
        Mat4 matrix;
        float extent = 0, depthRange = 0;
        Vec3 center;
        std::pair<int, int> revision{-1, -1};  // of the trees and of the houses that it shows
    };

    void buildTerrain(const Parameters& p, const Terrain& terrain);
    void buildWater(const World& world);
    void buildBird();
    void drawBirds(const Birds& birds);
    using Levels = std::array<Batch, 2>;  // near and far
    static Batch walkerBatch(const WalkerMesh& mesh);
    template <class T>
    static void drawIndexed(const Batch& batch, const std::vector<T>& instances);
    void buildBodies();
    void buildHouses();
    void buildBlob();
    void buildSight();
    void drawSight(const World& world, const Mat4& viewProjection, Vec3 eye);
    void drawWalkers(const Simulation& simulation, const Mat4& viewProjection, Vec3 eye);
    void drawHouses(const World& world, const Mat4& viewProjection, Vec3 eye, bool shadowsOnly);
    void drawCarriedFruits(const Gorillas& gorillas);
    void drawBlobs(const Simulation& simulation);
    void buildShadowMap(ShadowMap& map, float extent);
    void drawTerrain(const Mat4& viewProjection, Vec3 eye);
    void drawForest(const Forest& forest, const Mat4& viewProjection, Vec3 eye, bool shadowsOnly);
    void updateShadows(const World& world, Vec3 eye);
    void renderShadows(ShadowMap& map, const World& world, Vec3 center, Vec3 eye);
    void useLit(GLuint program, const Mat4& viewProjection, Vec3 eye) const;

    Parameters p_;
    Vec3 sun_;
    GLuint skyProgram_, terrainProgram_, objectProgram_, waterProgram_, terrainDepthProgram_, objectDepthProgram_,
        birdProgram_, walkerProgram_, walkerDepthProgram_, blobProgram_, sightProgram_;
    GLuint emptyVertexArray_ = 0;
    GLuint terrainVertexArray_ = 0;
    std::vector<Chunk> chunks_;
    std::vector<std::pair<float, const Chunk*>> visibleChunks_;  // with their distance
    std::array<Level, 4> levels_{};
    Mesh sea_, rivers_;
    std::array<Batch, kBatchCount> batches_;
    Batch bird_, blob_;
    Mesh sight_;
    GLuint sightBuffer_ = 0;
    ViewField viewField_;
    std::array<Levels, 2> gorillas_, humans_, goats_, rabbits_;  // by sex
    std::array<Levels, 3> houses_;                     // by state
    GLuint heightMap_ = 0;
    ShadowMap nearShadow_, farShadow_;
    int shadowSize_ = 0;
    const ShadowMap* lastShadow_ = nullptr;  // drawn last
    int selectedTree_ = -1, selectedHouse_ = -1;
    Simulation::Selection selectedCreature_;
};
