#pragma once
#include <array>

#include "backend/World.hpp"
#include "frontend/Drawing.hpp"

// What only the high quality shows on the ground: grass that the wind moves, and stones on the
// slopes of the mountains. Nothing here is solid, and the creatures do not know it.
class Scenery {
public:
    Scenery(const Parameters& parameters, const World& world);

    // The programs must be in use, with everything that is common to all programs. bodies: places and sizes of the
    // creatures that push the grass aside.
    void drawGrass(GLuint program, const World& world, const Mat4& viewProjection, Vec3 eye, const std::vector<std::array<float, 4>>& bodies);
    void drawStones(const Mat4& viewProjection, Vec3 eye, bool shadowsOnly) const;

    static constexpr int kMostBodies = 24;
    static constexpr int kMeadowUnit = 6;  // texture unit

private:
    void buildGrass();
    void placeStones(const World& world);
    void updateMeadow(const World& world);
    float meadowAt(const Terrain& terrain, int i, int j) const;

    struct Tile { Vec3 low, high; };
    struct Batch { GLuint vertexArray = 0, instances = 0; GLsizei count = 0; };
    static constexpr int kShapes = 6, kDetails = 2;

    Parameters p_;
    GLuint meadow_ = 0;  // where the grass grows, one texel per vertex of the ground
    int housesRevision_ = -1;
    std::vector<Tile> tiles_;
    std::array<Batch, 5> grass_;  // from all the blades of a tile to a few
    std::array<std::array<Batch, kDetails>, kShapes> shapes_;
    std::array<std::vector<Instance>, kShapes> stones_;
};
