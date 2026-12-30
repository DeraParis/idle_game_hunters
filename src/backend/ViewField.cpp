#include "backend/ViewField.hpp"

#include <limits>

void ViewField::update(const Sight& sight, const World& world) {
    const Vec2 start = flat(sight.eyes);
    // The circle around the sector, which is narrower than a quarter turn or else as wide as the sight.
    const bool narrow = sight.angle < kPi / 2;
    const float radius = narrow ? sight.distance / (2 * std::cos(sight.angle / 2)) : sight.distance;
    const Vec2 center = narrow ? start + directionOf(sight.yaw) * radius : start;
    trees_.clear();
    world.forest.visitNear(center.x, center.z, radius + world.forest.largestRadius(), [&](const Tree& tree) {
        if (tree.standing && length(flat(tree.position) - center) < radius + tree.boundingRadius) trees_.push_back(&tree);
    });

    points_.resize(size_t(rays_ * steps_));
    const float step = sight.distance / float(steps_);
    std::vector<std::pair<float, const Tree*>> onTheWay;  // where the ray may enter the tree
    for (int ray = 0; ray < rays_; ++ray) {
        const Vec2 direction = directionOf(sight.yaw + sight.angle * (float(ray) / float(rays_ - 1) - 0.5f));
        onTheWay.clear();
        for (const Tree* tree : trees_) {
            const Vec2 offset = flat(tree->position) - start;
            const float along = dot(offset, direction), across2 = dot(offset, offset) - along * along;
            const float r = tree->boundingRadius;
            if (across2 < r * r && along > -r) onTheWay.push_back({along - r, tree});
        }
        // Steepest ground met so far, seen from the eyes. The last meter does not hide.
        float horizon = std::numeric_limits<float>::lowest(), next = horizon;
        for (int i = 0; i < steps_; ++i) {
            const float distance = step * float(i + 1);
            const Vec2 p = start + direction * distance;
            const float ground = world.terrain.height(p.x, p.z);
            const float surface = world.terrain.surface(p.x, p.z);
            // In water, a creature sinks up to the chest at most.
            const Vec3 body{p.x, std::max(ground, surface - 0.8f) + 1.2f, p.z};
            const Vec3 line = body - sight.eyes;
            const float far = length(line);
            bool seen = line.y / distance >= horizon;
            for (size_t k = 0; k < onTheWay.size() && seen; ++k) {
                const auto [enter, tree] = onTheWay[k];
                if (enter >= distance || world.forest.distanceTo(*tree, sight.eyes, line * (1 / far), far) >= far) continue;
                seen = false;
                std::swap(onTheWay[0], onTheWay[k]);  // it probably hides the next point too
            }
            points_[size_t(i * rays_ + ray)] = {{p.x, surface, p.z}, seen ? 1.0f : 0.0f};
            horizon = std::max(horizon, next);
            next = (ground - sight.eyes.y) / distance;
        }
    }
}
