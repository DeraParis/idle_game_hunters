#pragma once
#include "backend/Forest.hpp"
#include "backend/House.hpp"
#include "backend/Paths.hpp"
#include "backend/Terrain.hpp"

struct World {
    explicit World(const Parameters& parameters);
    World(const World&) = delete;  // paths refers to terrain
    World& operator=(const World&) = delete;

    // True if a sphere here touches no collider (ground, sea, trees or houses).
    bool isFree(Vec3 center, float radius) const;
    // Moves a sphere, sliding along colliders. If 'from' is free, so is the result.
    Vec3 moveSphere(Vec3 from, Vec3 displacement, float radius) const;

    // Distance along a ray to the ground or the sea, at most maxDistance.
    float rayToGround(Vec3 origin, Vec3 direction, float maxDistance) const;
    // True if the relief is between two points.
    bool groundHides(Vec3 from, Vec3 to) const;
    // The tree seen in a direction, or -1 if there is none or the ground hides it.
    int pickTree(Vec3 origin, Vec3 direction, float maxDistance) const;

    // The id of the house that a ray meets before 'distance', which is then updated; or -1.
    int pickHouse(Vec3 origin, Vec3 direction, float& distance) const;

    float seaLevel;
    Terrain terrain;
    Paths paths;
    Forest forest;
    std::vector<House> houses;
    int housesRevision = 0;  // changes with the houses

private:
    // Nothing solid is higher than this near a point (within kMargin).
    float ceiling(Vec3 p) const;
    int ceilingCell(float v) const;
    static constexpr float kCeilingCell = 16, kMargin = 2;
    std::vector<float> ceilings_;
    int ceilingSide_;

    bool pushOut(Vec3& center, float radius) const;
};
