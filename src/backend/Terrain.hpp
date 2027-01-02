#pragma once
#include <vector>

#include "backend/Hydraulics.hpp"
#include "backend/IslandPlan.hpp"

// Island heightfield: a square grid centered on the origin, y up.
class Terrain {
public:
    explicit Terrain(const Parameters& parameters);

    int verticesPerSide() const { return n_; }
    float size() const { return size_; }
    float landRadius() const { return landRadius_; }  // no land further from the center
    const std::vector<float>& heights() const { return heights_; }
    const std::vector<River>& rivers() const { return rivers_; }

    Vec3 vertex(int i, int j) const { return {i * cell_ - size_ / 2, at(i, j), j * cell_ - size_ / 2}; }
    Vec3 vertexNormal(int i, int j) const;

    // Matches the rendered triangles exactly.
    float height(float x, float z) const;
    // Height of the ground, or of the water that covers it.
    float surface(float x, float z) const;
    float slopeDegrees(float x, float z) const;
    // Distance from a river's water edge; <= 0 inside the river, large when far away.
    float riverDistance(float x, float z) const;
    // Level of the nearest river; only has a meaning near one.
    float riverLevel(float x, float z) const;
    float riverDistanceAt(int i, int j) const { return riverDistance_[index(i, j)]; }

    // Moves the sphere out of its deepest contact with the ground.
    // Returns false if there was no contact.
    bool pushOut(Vec3& center, float radius) const;

private:
    size_t index(int i, int j) const { return size_t(j) * size_t(n_) + size_t(i); }
    float at(int i, int j) const {
        return heights_[index(std::clamp(i, 0, n_ - 1), std::clamp(j, 0, n_ - 1))];
    }
    void raiseIsland(const IslandPlan& plan);
    void sinkIslets(float seaDepth);
    void traceRivers(const Parameters& p, int count);
    void wind(River& river, float seaLevel, uint32_t seed) const;
    void carveRivers(const Parameters& p);

    int n_;
    float size_, cell_;
    std::vector<float> heights_;
    std::vector<float> riverDistance_, riverLevel_;
    float seaLevel_, landRadius_ = 0;
    std::vector<River> rivers_;
};
