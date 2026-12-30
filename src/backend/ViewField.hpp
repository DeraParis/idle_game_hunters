#pragma once
#include <vector>

#include "backend/World.hpp"

// What a creature can see: a sector of 'angle' radians in front of its eyes.
struct Sight {
    Vec3 eyes;
    float yaw, angle, distance;
};

// The ground of that sector as a fan of points, each one seen or hidden. A place is hidden when
// the ground or a tree stands between the eyes and a creature that would be there: the same
// rule, with the same colliders, as Walkers::sees().
class ViewField {
public:
    static constexpr int kRays = 81, kSteps = 60;
    // Fewer rays and steps are enough for the creatures themselves.
    explicit ViewField(int rays = kRays, int steps = kSteps) : rays_(rays), steps_(steps) {}

    struct Point {
        Vec3 position;  // on the ground, or on the water
        float seen;     // 1 or 0
    };

    void update(const Sight& sight, const World& world);
    // One point per ray for each step, from the eyes to the farthest.
    const std::vector<Point>& points() const { return points_; }

private:
    int rays_, steps_;
    std::vector<Point> points_;
    std::vector<const Tree*> trees_;  // near the sector
};
