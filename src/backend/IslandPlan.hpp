#pragma once
#include <functional>
#include <vector>

#include "core/Parameters.hpp"

// The cells of the largest piece of land of a square grid, connected by their sides.
std::vector<bool> largestPiece(int side, const std::function<bool(size_t)>& isLand);

// What the seed decides about the island, before the ground is raised: its outline, its mountains,
// its hills and its number of rivers. The same seed always gives the same plan.
class IslandPlan {
public:
    explicit IslandPlan(const Parameters& parameters);

    // Height of the ground at a place, rivers not yet dug.
    float height(float x, float z) const;
    int riverCount() const { return rivers_; }
    // 1 or more if the island has enough room for the trees, the mountain goats and the walkers.
    float quality() const { return quality_; }

private:
    struct Disc { Vec2 center; float radius; };
    struct Peak { Vec2 top; float height, radius; };

    void roundIsland();
    void draw(Random& random);
    void drawOutline(Random& random);
    void fitOutline(Random& random);
    void drawMountains(Random& random);
    void addRange(Random& random, size_t limit, float radius, float height);
    bool addPeak(Vec2 top, float height, float radius);
    float outline(Vec2 p) const;
    // Meters to the shore, about: positive on land, negative at sea.
    float inland(float x, float z) const;
    Vec2 randomPlace(Random& random) const;
    float measure() const;  // of the quality

    const Parameters& p_;
    uint32_t noise_;  // the numbers of all the noises follow this one
    std::vector<Disc> lands_, bays_;
    float joint_ = 1;      // how softly the lands melt into each other
    float warp_ = 0;       // meters, bends the whole outline
    float coast_, hills_, ridgeScale_;
    Vec2 center_;          // of the outline, and its scale
    float scale_ = 1, area_ = 0;
    std::vector<Peak> peaks_;
    int rivers_;
    float quality_ = 1;
    int shape_ = 0, relief_ = 0;  // which kind of outline and of mountains
    float rough_ = 0;  // how far from circles the feet of the mountains are
};
