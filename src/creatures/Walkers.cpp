#include "creatures/Walkers.hpp"

namespace {

constexpr float kSquare = 10;  // the ground just around its way is remembered by squares of this size

// Choice of the next place to explore, in meters.
constexpr float kAround = 34;    // what can be discovered from a place, at least
constexpr float kEffort = 40;    // so that a poor place does not win only because it is near
constexpr float kNearest = 12;
constexpr float kHighest = 0.7f;  // interest of the best places: a part of their surroundings is always known

int64_t square(Vec2 p) {
    return int64_t(std::floor(p.x / kSquare)) * 100000 + int64_t(std::floor(p.z / kSquare));
}

// Distance to keep from the middle of a trunk.
float trunkRoom(const Tree& tree, float scale) { return tree.parts[0].scale.x + 0.45f * scale; }

}  // namespace

Walker::Pose Walker::pose(float part) const {
    return {previous.position + (position - previous.position) * part,
            previous.yaw + std::remainder(yaw - previous.yaw, 2 * kPi) * part,
            mix(previous.walkPhase, walkPhase, part), mix(previous.gaze, gaze, part)};
}

Walkers::Walkers(const Parameters& p, const World& world, uint64_t seed)
    : common_(p.creatures), world_(world), random_(seed), search_(world.paths),
      highestTree_(p.terrain.sea_level + p.trees.max_height_above_sea), step_(1 / p.creatures.updates_per_second) {}

void Walkers::restart(Walker& w, double duration) {
    w.timer = duration;
    w.waypoint.reset();
    w.scanLeft = 0;
    w.path.clear();
    w.pathGoal.reset();
    w.hasNoWay = false;
    w.timeAtEdge = 0;
}

bool Walkers::looks(Walker& w) {
    // Not all of them in the same step, although they are born together.
    if (w.nextLook == 0) w.nextLook = time_ + 0.05 * (w.id % 4);
    if (time_ < w.nextLook) return false;
    w.nextLook = time_ + 0.2;
    return true;
}

int Walkers::findFruitTree(const Walker& w, float scale, bool onlyNew) const {
    int found = -1;
    float nearest = common_.view_distance;
    world_.forest.visitNear(w.position.x, w.position.z, nearest, [&](const Tree& tree) {
        const float distance = length(flat(tree.position) - flat(w.position));
        if (distance >= nearest || !tree.standing || tree.ripeFruits() == 0 || isIgnored(w, treeKey(tree.id)) ||
            isDangerous(w, flat(tree.position)) ||
            (onlyNew && distance > common_.walked_radius && w.walked.count(square(flat(tree.position)))) ||
            !sees(w, scale, tree.position + Vec3{0, 2.5f, 0}, tree.id))
            return;
        nearest = distance;
        found = tree.id;
    });
    return found;
}

Sight Walkers::sight(const Walker& w, float scale) const {
    const Walker::Pose pose = w.pose(drawPart());
    return {pose.position + Vec3{0, 1.7f * scale, 0}, pose.yaw + pose.gaze, radians(common_.view_angle), common_.view_distance};
}

// True if a point is in the field of view and neither a hill nor another tree hides it.
bool Walkers::sees(const Walker& w, float scale, Vec3 point, int targetTree) const {
    const Vec2 offset = flat(point) - flat(w.position);
    const float distance = length(offset);
    if (distance > common_.view_distance) return false;
    if (distance > 0.01f && dot(offset * (1 / distance), directionOf(w.yaw + w.gaze)) < std::cos(radians(common_.view_angle / 2)))
        return false;
    const Vec3 eyes = w.position + Vec3{0, 1.7f * scale, 0};
    return !world_.groundHides(eyes, point) && !world_.forest.hides(eyes, point, targetTree);
}

bool Walkers::isIgnored(const Walker& w, int key) const {
    const auto found = w.ignored.find(key);
    return found != w.ignored.end() && time_ < found->second;
}

bool Walkers::isDangerous(const Walker& w, Vec2 place) const {
    if (time_ >= w.dangerUntil) return false;
    const float distance = length(place - w.danger);
    return distance < common_.danger_radius && distance < length(flat(w.position) - w.danger);
}

// The eyes fill the memory a few times per second. What a tree or a hill hides stays unknown.
void Walkers::observe(Walker& w, float scale) {
    if (time_ < w.nextObservation) return;
    w.nextObservation = time_ + (w.nextObservation == 0 ? 0.05 * (1 + w.id % 4) : 0.2);
    if (!w.memory) w.memory = std::make_shared<GroundMemory>(world_.terrain.size());
    const Vec2 position = flat(w.position);
    for (float x = -6; x <= 6; x += 6)
        for (float z = -6; z <= 6; z += 6) w.memory->see(position + Vec2{x, z}, time_);
    field_.update({w.position + Vec3{0, 1.7f * scale, 0}, w.yaw + w.gaze, radians(common_.view_angle), common_.view_distance}, world_);
    for (const ViewField::Point& point : field_.points())
        if (point.seen > 0.5f) w.memory->see(flat(point.position), time_);
}

// How much there is to discover around a place, from 0 to 1. The sea and the cliffs count only
// as long as it has not seen that they are there.
float Walkers::interestAround(const Walker& w, Vec2 place) const {
    float sum = 0;
    for (int x = -2; x <= 2; ++x)
        for (int z = -2; z <= 2; ++z) {
            const Vec2 point = place + Vec2{float(x), float(z)} * 12;
            const float interest = w.memory->interest(point, time_, common_.memory_time);
            if (interest == 1 || world_.paths.isOpen(point)) sum += interest;
        }
    return sum / 25;
}

// Turns only as far as there is something to discover, by the shorter side.
void Walkers::beginScan(Walker& w) const {
    constexpr int kDirections = 18;
    const Vec2 position = flat(w.position);
    int left = 0, right = 0;  // directions to pass on each side
    for (int i = 0; i < kDirections; ++i) {
        const Vec2 direction = directionOf(w.yaw + float(i) * 2 * kPi / kDirections);
        float interest = 0;
        for (const float distance : {15.0f, 30.0f, 45.0f}) interest += w.memory->interest(position + direction * distance, time_, common_.memory_time);
        if (interest < 0.6f) continue;
        right = std::max(right, i);
        left = std::max(left, (kDirections - i) % kDirections);
    }
    w.scanTurn = right <= left ? 1.0f : -1.0f;
    w.scanLeft = float(std::min(left, right)) * 2 * kPi / kDirections;
}

// The limit between what it has seen and the rest is what attracts it. It chooses the place where
// it hopes to discover the most for the distance to walk, and goes there through ground that it
// has seen. It never looks at the map of the island.
std::optional<Vec2> Walkers::bestPlace(Walker& w, Search search) {
    const Vec2 position = flat(w.position), ahead = directionOf(w.yaw);
    const auto allowed = [&](Vec2 p) { return isKnown(w, p) && !isDangerous(w, p); };
    const auto value = [&](Vec2 p) {
        const Vec2 way = p - position;
        const float distance = length(way);
        if (distance < kNearest) return 0.0f;
        float interest = interestAround(w, p);
        if (interest < 0.04f || obstacleAt(p, 1)) return 0.0f;
        if (search.lowGround && world_.terrain.height(p.x, p.z) > highestTree_) interest *= 0.3f;
        return std::min(interest, kHighest) * (1 + 0.25f * dot(way, ahead) / distance);  // rather straight on
    };
    const auto place = search_.findBest(position, kEffort, 1.25f * kHighest, allowed, value);
    if (place) w.hope = interestAround(w, *place);
    return place;
}

// It does not know where to go: it looks around, walks to the most promising place among those
// that it has seen, and starts again.
void Walkers::explore(Walker& w, float scale, Search search, float seconds) {
    if (!w.memory) observe(w, scale);
    if (!w.memory) return;  // it opens its eyes in a moment
    if (w.waypoint) {
        const Vec2 waypoint = *w.waypoint;
        const Vec2 start = flat(w.position);
        const bool arrived = walk(w, scale, waypoint, 1, search.speed > 0 ? search.speed : common_.walk_speed, seconds);
        w.walkedSinceScan += length(flat(w.position) - start);
        if (arrived || givesUp(w, std::nullopt)) {
            restart(w);
            if (w.walkedSinceScan < search.walkBeforeScan) w.memory->giveUpAround(flat(w.position), kAround, time_);
            else beginScan(w);
            if (w.scanLeft > 0) return;
        } else if (time_ + step_ / 2 < w.nextObservation || interestAround(w, waypoint) > w.hope * 0.35f) {
            return;
        }
        // On its way, it has already seen most of what it wanted to see there: goes on elsewhere.
        restart(w);
    } else if (w.scanLeft <= 0 && w.walkedSinceScan >= std::max(search.walkBeforeScan, 1.0f)) {
        beginScan(w);
        w.walkedSinceScan = 0;
    }
    if (w.scanLeft > 0) {
        const float turn = std::min(w.scanLeft, radians(common_.scan_speed) * seconds);
        w.yaw += turn * w.scanTurn;
        w.scanLeft -= turn;
        if (w.scanLeft > 0) return;
        w.scanLeft = 0;
        w.walkedSinceScan = 0;
        w.memory->giveUpAround(flat(w.position), kAround, time_);
    }
    w.waypoint = bestPlace(w, search);
    w.sawEverything = !w.waypoint;
    if (!w.waypoint) w.waypoint = wayOut(w);  // boxed in: any way out
}

void Walkers::rememberPlace(Walker& w) const {
    const Vec2 position = flat(w.position);
    if (w.lastRemembered && length(*w.lastRemembered - position) < kSquare / 2) return;
    w.lastRemembered = position;
    const float radius = common_.walked_radius;
    for (float x = -radius; x <= radius; x += kSquare)
        for (float z = -radius; z <= radius; z += kSquare)
            w.walked.insert(square(position + Vec2{x, z}));
}

bool Walkers::isLineKnown(const Walker& w, Vec2 from, Vec2 to) const {
    const int steps = w.memory ? int(length(to - from) / 3) : 0;
    for (int i = 1; i < steps; ++i)
        if (!isKnown(w, from + (to - from) * (float(i) / float(steps)))) return false;
    return true;
}

// Neither the sea, nor a cliff, nor ground where it never goes.
bool Walkers::isLineOpen(Vec2 from, Vec2 to) const {
    const int steps = range_ ? int(length(to - from)) + 1 : 0;
    for (int i = 1; i <= steps; ++i)
        if (!canEnter(from + (to - from) * (float(i) / float(steps)))) return false;
    return world_.paths.isLineWalkable(from, to);
}

// At the edge of its range, it follows the edge.
bool Walkers::staysInRange(Vec2 from, Vec2& to) const {
    if (canEnter(to)) return true;
    const Vec2 alongX{to.x, from.z}, alongZ{from.x, to.z};
    to = from;
    for (const Vec2 p : {alongX, alongZ})
        if (canEnter(p) && world_.paths.isWalkable(p) && length(p - from) > length(to - from)) to = p;
    return false;
}

Vec2 Walkers::wayOut(const Walker& w) {
    const Vec2 position = flat(w.position);
    std::vector<Vec2> places;
    for (const Vec2 place : world_.paths.mainLand()) {
        const float distance = length(place - position);
        if (distance > common_.shortest_path && distance < common_.view_distance && likes(w, place) && canEnter(place)) places.push_back(place);
    }
    return places.empty() ? randomPlace() : places[random_.next() % places.size()];
}

// Short slow walks around a point, with pauses.
void Walkers::stroll(Walker& w, float scale, Vec2 center, float radius, float seconds) {
    w.timer -= seconds;
    if (w.timer > 0) return;
    if (!w.waypoint) w.waypoint = randomPoint(center, 0, radius);
    const Vec2 waypoint = *w.waypoint;
    // One that is left behind hurries.
    const float speed = length(flat(w.position) - center) > radius * 2 ? common_.walk_speed : common_.stroll_speed;
    if (!walk(w, scale, waypoint, 0.5f, speed, seconds) && !givesUp(w, std::nullopt)) return;
    restart(w, random_.range(2, 8));
}

bool Walkers::walk(Walker& w, float scale, Vec2 goal, float stopDistance, float speed, float seconds) {
    const Vec2 position = flat(w.position);
    if (length(goal - position) <= stopDistance) return true;

    // The goal may be a creature that walks: check the way again when it is not where it was.
    // A trunk may keep the walker at a few centimeters of the old place.
    if (!w.pathGoal || length(goal - *w.pathGoal) > 3 || length(position - *w.pathGoal) < 0.5f) {
        w.pathGoal = goal;
        w.path.clear();
        const bool straight = isLineOpen(position, goal);
        if (!straight || !isLineKnown(w, position, goal)) {
            const auto avoided = [&](Vec2 p) { return (w.avoidsOldGround && w.walked.count(square(p))) || isDangerous(w, p); };
            std::function<bool(Vec2)> avoid;
            if (w.avoidsOldGround || time_ < w.dangerUntil) avoid = avoided;
            if (w.memory) w.path = search_.find(position, goal, avoid, [&](Vec2 p) { return isKnown(w, p); });
            // What it wants is in sight, but it has not seen how to get there: it finds out.
            if (w.path.empty() && !straight) {
                std::function<bool(Vec2)> allowed;
                if (range_) allowed = [&](Vec2 p) { return canEnter(p); };
                w.path = search_.find(position, goal, avoid, allowed);
            }
        }
        w.hasNoWay = !straight && w.path.empty();
    }
    if (w.hasNoWay) return false;
    // A point inside a trunk or a house cannot be reached: next to it is enough.
    const auto isNextTo = [&](Vec2 point) {
        const auto obstacle = obstacleAt(point, scale);
        return obstacle && length(obstacle->center - position) < obstacle->room + 0.4f;
    };
    if (w.path.size() <= 1 && isNextTo(goal)) return true;
    while (w.path.size() > 1) {
        const float left = length(w.path.front() - position);
        if (left >= 0.5f && !isNextTo(w.path.front())) break;
        w.path.pop_front();
    }
    const Vec2 offset = (w.path.empty() ? *w.pathGoal : w.path.front()) - position;
    const float distance = length(offset);

    const float wanted = std::atan2(offset.x, offset.z);
    const float difference = std::remainder(wanted - w.yaw, 2 * kPi);
    const float turn = radians(common_.turn_speed) * seconds;
    w.yaw += std::clamp(difference, -turn, turn);
    if (std::abs(difference) > 0.8f) return false;  // turn first

    if (world_.terrain.surface(position.x, position.z) > w.position.y + 0.3f) speed *= 0.5f;  // wade
    // Exactly on the line that was checked, even if the body is still turning.
    const Vec2 next = position + directionOf(wanted) * std::min(speed * seconds, distance);
    Vec2 place = aroundObstacles(position, next, scale);
    if (!staysInRange(position, place) && (w.timeAtEdge += seconds) > 2) w.hasNoWay = true;
    const auto isSea = [&](Vec2 p) { return world_.terrain.surface(p.x, p.z) <= world_.seaLevel; };
    if (isSea(place) && !isSea(position)) {  // pushed off its way near a thin piece of coast: it looks for the way again
        w.pathGoal.reset();
        if ((w.timeAtEdge += seconds) > 2) w.hasNoWay = true;
        return false;
    }
    w.position = onGround(place, scale);
    w.walking = true;
    w.walkPhase += speed * seconds * 1.6f / scale;
    return false;
}

std::optional<Walkers::Obstacle> Walkers::obstacleAt(Vec2 p, float scale) const {
    std::optional<Obstacle> found;
    float deepest = 0;
    const auto consider = [&](Vec2 center, float room) {
        const float inside = room - length(p - center);
        if (inside > deepest) found = {center, room}, deepest = inside;
    };
    world_.forest.visitNear(p.x, p.z, 2, [&](const Tree& tree) {
        if (tree.standing) consider(flat(tree.position), trunkRoom(tree, scale));
    });
    for (const House& house : world_.houses) consider(flat(house.position), kHouseRadius + 0.45f * scale);
    return found;
}

// Trees and houses are solid: slides along the one that is in the way.
Vec2 Walkers::aroundObstacles(Vec2 from, Vec2 to, float scale) const {
    const auto obstacle = obstacleAt(to, scale);
    if (!obstacle) return to;
    const float room = obstacle->room;
    const Vec2 step = to - from, normal = normalize(from - obstacle->center), side{-normal.z, normal.x};
    const float along = dot(step, side) >= 0 ? 1.0f : -1.0f;
    const Vec2 slid = obstacle->center + normalize(normal * room + side * (along * length(step))) * room;
    return world_.paths.isWalkable(slid) ? slid : to;
}

bool Walkers::givesUp(Walker& w, std::optional<int> key) {
    if (!w.hasNoWay) return false;
    if (key) w.ignored[*key] = time_ + 60;
    return true;
}

Vec3 Walkers::onGround(Vec2 p, float scale) const {
    // In water, it sinks up to the chest at most.
    return {p.x, std::max(world_.terrain.height(p.x, p.z), world_.terrain.surface(p.x, p.z) - 0.8f * scale), p.z};
}

Vec2 Walkers::randomPoint(Vec2 center, float minRadius, float maxRadius) {
    for (int attempt = 0; attempt < 30; ++attempt) {
        const Vec2 point = center + directionOf(random_.range(0, 2 * kPi)) *
                                        mix(minRadius, maxRadius, std::sqrt(random_.uniform()));
        if (world_.paths.isWalkable(point) && canEnter(point) && !obstacleAt(point, 1)) return point;
    }
    return center;
}

Vec2 Walkers::randomPlace() {
    if (range_ && range_->count() == 0) return {};
    const auto& land = range_ ? range_->places(range_->largest()) : world_.paths.mainLand();
    if (land.empty()) return {};
    Vec2 place;
    for (int attempt = 0; attempt < 30; ++attempt) {
        place = land[random_.next() % land.size()];
        if (!obstacleAt(place, 1)) break;
    }
    return place;
}

bool Walkers::isAimedAt(Vec3 position, float scale, Vec3 origin, Vec3 direction, float& distance) {
    const Vec3 offset = position + Vec3{0, 1.1f * scale, 0} - origin;
    const float along = dot(offset, direction), front = along - 1.2f * scale;
    if (along <= 0 || front >= distance) return false;
    if (length(offset - direction * along) > 1.2f * scale + 0.008f * along) return false;
    distance = std::max(front, 0.0f);
    return true;
}
