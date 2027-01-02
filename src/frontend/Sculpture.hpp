#pragma once
#include <cstdint>
#include <vector>

#include "core/Math.hpp"

struct WalkerVertex {  // looking towards +z
    Vec3 position, normal, color;
    float swing = 0;               // part of the swing of the legs that it follows, from -1 to 1, 0 for the body
    float jointY = 0, jointZ = 0;  // around this joint
    float fur = 0;                 // 0 for skin, 1 for fur, -1 for a wet eye
};

struct WalkerMesh {
    std::vector<WalkerVertex> vertices;
    std::vector<uint32_t> indices;
};

// How a limb swings: see WalkerVertex.
struct Joint { float swing = 0, y = 0, z = 0; };

// A body made of simple volumes that melt into each other like clay, then covered by a smooth
// skin of triangles. The color, and the movement of the limbs, blend in the same way.
class Sculpture {
public:
    // fine: rounder eyes, horns and other details.
    explicit Sculpture(bool fine = false) : fine_(fine) {}

    // blend: distance in meters over which it melts into what is already there. tilt: rotation
    // that lifts the front, in radians.
    void ellipsoid(Vec3 center, Vec3 radii, Vec3 color, float blend = 0.1f, float tilt = 0, Joint joint = {}, float fur = 1);
    void cone(Vec3 from, Vec3 to, float fromRadius, float toRadius, Vec3 color, float blend = 0.1f, Joint joint = {}, float fur = 1);
    // The last volume stops at this height: the bottom of a dress.
    void cutBelow(float height) { parts_.back().lowest = height; }
    // Changes only the color inside this volume, with a soft edge.
    void paint(Vec3 center, Vec3 radii, Vec3 color, float softness = 0.05f, float fur = 1);

    // Details that are too thin for the clay: added as they are.
    void ball(Vec3 center, Vec3 radii, Vec3 color, Joint joint = {}, float fur = 0);
    // Through all the points. ridges: number of rings along a horn.
    void tube(const std::vector<Vec3>& points, float fromRadius, float toRadius, Vec3 color, int ridges = 0, Joint joint = {}, float fur = 0);

    // detail: side of the triangles in meters.
    WalkerMesh mesh(float detail) const;

private:
    struct Part {
        bool isCone;
        Vec3 a, b;       // center and radii, or both ends
        float ra, rb;    // of a cone
        Vec3 color;
        float blend, tilt;
        Joint joint;
        float fur;
        float lowest = -1e9f;
        float distance(Vec3 p) const;
    };
    float distance(Vec3 p) const;
    WalkerVertex vertex(Vec3 p, float detail) const;

    bool fine_;
    std::vector<Part> parts_, paints_;
    WalkerMesh details_;
};
