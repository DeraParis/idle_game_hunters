#include "backend/World.hpp"

#include "core/Parallel.hpp"

World::World(const Parameters& p)
    : seaLevel(p.terrain.sea_level), terrain(p), paths(terrain, seaLevel, p.creatures.max_slope), forest(p, terrain),
      ceilingSide_(int(std::ceil(terrain.size() / kCeilingCell))) {
    ceilings_.assign(size_t(ceilingSide_) * size_t(ceilingSide_), seaLevel);
    // Houses are built later: room is kept for one everywhere.
    const int n = terrain.verticesPerSide();
    const float spacing = terrain.size() / float(n - 1), reach = kMargin + kHouseHalfWidth * 1.42f + spacing;
    const auto first = [&](int cell) { return std::max(0, int((float(cell) * kCeilingCell - reach) / spacing)); };
    const auto last = [&](int cell) { return std::min(n - 1, int((float(cell + 1) * kCeilingCell + reach) / spacing) + 1); };
    parallelRows(ceilingSide_, [&](int cz) {
        for (int cx = 0; cx < ceilingSide_; ++cx) {
            float highest = seaLevel;
            for (int j = first(cz); j <= last(cz); ++j)
                for (int i = first(cx); i <= last(cx); ++i)
                    highest = std::max(highest, terrain.heights()[size_t(j) * size_t(n) + size_t(i)] + kHouseHeight);
            ceilings_[size_t(cz * ceilingSide_ + cx)] = highest;
        }
    });
    for (const Tree& tree : forest.trees()) {
        const Vec3 at = tree.position;
        const float r = tree.boundingRadius + kMargin;
        for (int j = ceilingCell(at.z - r); j <= ceilingCell(at.z + r); ++j)
            for (int i = ceilingCell(at.x - r); i <= ceilingCell(at.x + r); ++i) {
                float& ceiling = ceilings_[size_t(j * ceilingSide_ + i)];
                ceiling = std::max(ceiling, tree.top);
            }
    }
}

int World::ceilingCell(float v) const {
    return std::clamp(int(std::floor((v + terrain.size() / 2) / kCeilingCell)), 0, ceilingSide_ - 1);
}

float World::ceiling(Vec3 p) const {
    return ceilings_[size_t(ceilingCell(p.z) * ceilingSide_ + ceilingCell(p.x))];
}

// A house is a solid box.
static bool pushOutOfHouse(const House& house, Vec3& center, float radius) {
    const Vec3 offset = center - house.position;
    if (length(flat(offset)) > kHouseHalfWidth * 1.42f + radius || offset.y > house.height() + radius) return false;
    const Vec2 ahead = directionOf(house.yaw), side{ahead.z, -ahead.x};
    const Vec3 p{dot(flat(offset), side), offset.y, dot(flat(offset), ahead)};
    const float w = kHouseHalfWidth, h = house.height();
    const Vec3 nearest{std::clamp(p.x, -w, w), std::min(p.y, h), std::clamp(p.z, -w, w)};
    Vec3 out = p - nearest;
    float distance = length(out);
    if (distance >= radius) return false;
    if (distance < 1e-4f) {  // inside: by the nearest side
        const float toX = w - std::abs(p.x), toZ = w - std::abs(p.z), toTop = h - p.y;
        if (toTop <= toX && toTop <= toZ) out = {0, 1, 0}, distance = -toTop;
        else if (toX <= toZ) out = {p.x < 0 ? -1.0f : 1.0f, 0, 0}, distance = -toX;
        else out = {0, 0, p.z < 0 ? -1.0f : 1.0f}, distance = -toZ;
    } else {
        out = out * (1 / distance);
    }
    const Vec2 ground = side * out.x + ahead * out.z;
    center += Vec3{ground.x, out.y, ground.z} * (radius - distance);
    return true;
}

bool World::pushOut(Vec3& center, float radius) const {
    bool touched = terrain.pushOut(center, radius);
    touched = forest.pushOut(center, radius) || touched;
    for (const House& house : houses) touched = pushOutOfHouse(house, center, radius) || touched;
    if (center.y < seaLevel + radius) {
        center.y = seaLevel + radius;
        touched = true;
    }
    return touched;
}

bool World::isFree(Vec3 center, float radius) const {
    return !pushOut(center, radius);
}

Vec3 World::moveSphere(Vec3 from, Vec3 displacement, float radius) const {
    constexpr int kIterations = 16;
    constexpr float kSkin = 0.002f;  // resolve slightly too far, so rounding never leaves a contact
    // In the open sky, like most birds: there is nothing to touch.
    const float reach = length(displacement) + radius + kSkin;
    if (reach < kMargin && from.y - reach > ceiling(from)) return from + displacement;
    // Short steps: the sphere cannot jump over a thin trunk.
    const int steps = std::max(1, int(std::ceil(length(displacement) / (radius * 0.5f))));
    Vec3 position = from;
    for (int s = 0; s < steps; ++s) {
        Vec3 candidate = position + displacement * (1.0f / float(steps));
        for (int i = 0; i < kIterations && pushOut(candidate, radius + kSkin); ++i) {}
        // Wedged between colliders with no way out: stay where we were.
        if (!isFree(candidate, radius)) break;
        position = candidate;
    }
    return position;
}

float World::rayToGround(Vec3 origin, Vec3 direction, float maxDistance) const {
    const auto above = [&](float d) {
        const Vec3 p = origin + direction * d;
        return p.y - std::max(seaLevel, terrain.height(p.x, p.z));
    };
    float before = 0;
    for (float d = 0; d < maxDistance;) {
        const float height = above(d);
        if (height <= 0) {  // just went through: find where
            float after = d;
            for (int i = 0; i < 12; ++i) {
                const float middle = (before + after) / 2;
                (above(middle) > 0 ? before : after) = middle;
            }
            return after;
        }
        before = d;
        d += std::max(0.3f, height * 0.3f);  // short enough for the steepest slopes
    }
    return maxDistance;
}

bool World::groundHides(Vec3 from, Vec3 to) const {
    const float distance = length(to - from);
    const Vec3 direction = normalize(to - from);
    for (float d = 0; d < distance - 1;) {
        const Vec3 p = from + direction * d;
        const float clearance = p.y - terrain.height(p.x, p.z);
        if (clearance < 0) return true;
        d += std::max(0.5f, clearance * 0.2f);
    }
    return false;
}

int World::pickTree(Vec3 origin, Vec3 direction, float maxDistance) const {
    return forest.pick(origin, direction, rayToGround(origin, direction, maxDistance));
}

int World::pickHouse(Vec3 origin, Vec3 direction, float& distance) const {
    int found = -1;
    for (const House& house : houses) {
        // The part of the ray that is inside the solid box, seen from the house.
        const Vec2 ahead = directionOf(house.yaw), side{ahead.z, -ahead.x};
        const Vec3 offset = origin - house.position;
        const float from[] = {dot(flat(offset), side), offset.y, dot(flat(offset), ahead)};
        const float along[] = {dot(flat(direction), side), direction.y, dot(flat(direction), ahead)};
        const float low[] = {-kHouseHalfWidth, -1, -kHouseHalfWidth}, high[] = {kHouseHalfWidth, house.height(), kHouseHalfWidth};
        float enter = 0, leave = distance;
        for (int axis = 0; axis < 3 && enter < leave; ++axis) {
            if (std::abs(along[axis]) < 1e-6f) {
                if (from[axis] < low[axis] || from[axis] > high[axis]) leave = -1;
                continue;
            }
            const float a = (low[axis] - from[axis]) / along[axis], b = (high[axis] - from[axis]) / along[axis];
            enter = std::max(enter, std::min(a, b));
            leave = std::min(leave, std::max(a, b));
        }
        if (enter >= leave) continue;
        distance = enter;
        found = house.id;
    }
    return found;
}
