#pragma once
#include <array>
#include <optional>

#include "backend/Simulation.hpp"
#include "frontend/Camera.hpp"
#include "frontend/Gl.hpp"
#include "frontend/PostProcess.hpp"
#include "frontend/Scenery.hpp"
#include "frontend/Sculpture.hpp"

// Draws the world with OpenGL 3.3. Its GL objects live as long as the context.
class Renderer {
public:
    // high: for a dedicated graphics card, more triangles and effects (see 'graphics' in the parameters).
    // Without it, nothing of this is built or drawn.
    Renderer(const Parameters& parameters, const World& world, bool high);

    // In the part of the window that starts at 'bottom', in pixels.
    void draw(const Simulation& simulation, const Camera& camera, int bottom, int width, int height, float time);

    // As it is drawn: all the fruits are oranges in the high quality.
    Vec3 fruitColor(Vec3 usual) const;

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
        int size = 0;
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
    enum class Walking { Bodies, Shadows, Fur };
    void drawWalkers(const Simulation& simulation, const Mat4& viewProjection, Vec3 eye, Walking what);
    void drawHouses(const World& world, const Mat4& viewProjection, Vec3 eye, bool shadowsOnly);
    void drawCarriedFruits(const Gorillas& gorillas);
    void drawBlobs(const Simulation& simulation);
    void buildShadowMap(ShadowMap& map, float extent, int size);
    void aimShadowMap(ShadowMap& map, Vec3 center) const;
    void buildPlants();
    void drawLiveShadows(const Simulation& simulation, const Camera& camera);
    void drawFur(const Simulation& simulation, const Mat4& viewProjection, Vec3 eye);
    GLuint program(const char* vertex, const std::string& fragment, const char* options = "") const;
    void drawTerrain(const Mat4& viewProjection, Vec3 eye);
    enum class Pass { View, NearShadows, FarShadows };
    // plantProgram: for the trees of the high quality, 0 without them.
    void drawForest(const Forest& forest, const Mat4& viewProjection, Vec3 eye, Pass pass, GLuint plantProgram);
    void updateShadows(const World& world, Vec3 eye);
    void renderShadows(ShadowMap& map, const World& world, Vec3 center, Vec3 eye);
    void useLit(GLuint program, const Mat4& viewProjection, Vec3 eye) const;

    Parameters p_;
    bool high_;
    float time_ = 0;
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
    const ShadowMap* lastShadow_ = nullptr;  // drawn last
    // Only for the high quality.
    GLuint plantProgram_ = 0, plantDepthProgram_ = 0, grassProgram_ = 0, stoneProgram_ = 0, furProgram_ = 0, birdDepthProgram_ = 0;
    GLuint rockTexture_ = 0, softTexture_ = 0, gravelTexture_ = 0;
    static constexpr size_t kPlants = 4, kPlantLevels = 3, kOranges = 3;
    std::array<std::array<Batch, kPlantLevels>, kPlants> plants_;  // by shape of a TreePart, then the oranges; near to far
    ShadowMap liveShadow_;                         // of the creatures, drawn at every frame
    std::optional<Scenery> scenery_;
    std::optional<PostProcess> effects_;
    int selectedTree_ = -1, selectedHouse_ = -1;
    Simulation::Selection selectedCreature_;
};
