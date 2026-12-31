#include "creatures/Birds.hpp"

namespace {

constexpr float kBodyRadius = 0.3f;    // collider
constexpr float kBodyHeight = 0.075f;  // from the feet to the middle of the body, in wingspans

Vec3 limit(Vec3 v, float longest) {
    const float l = length(v);
    return l > longest ? v * (longest / l) : v;
}
float approach(float rate, float dt) { return 1 - std::exp(-rate * dt); }

Vec3 centerOf(const Flock& flock) {
    Vec3 sum;
    for (const Bird& bird : flock.birds) sum += bird.position;
    return sum * (1 / float(flock.birds.size()));
}

}  // namespace

void Birds::apply(const Parameters& p) {
    const float wingspan = p_.wingspan;  // the bodies are already drawn with it
    p_ = p.birds;
    p_.wingspan = wingspan;
}

Birds::Birds(const Parameters& p, const World& world)
    : p_(p.birds), simulation_(p.simulation), islandRadius_(p.terrain.island_radius),
      ceiling_(p.terrain.sea_level + p.mountains.height * p.birds.ceiling_mountain_ratio),
      random_(uint64_t(p.terrain.seed) * 1000u + 5) {
    for (int f = 0; f < p_.flock_count; ++f) {
        Flock flock(DecisionClock(simulation_.decisions_per_second, random_));
        flock.color = p_.colors[random_.next() % p_.colors.size()];
        chooseGoal(flock, {}, world);
        const Vec3 start = flock.goal;
        chooseGoal(flock, start, world);
        flock.flightTime = random_.range(0, p_.flight_seconds_max);
        flock.altitude = random_.range(p_.min_altitude, p_.max_altitude);
        const float ground = std::max(world.terrain.height(start.x, start.z), world.seaLevel);
        const Vec3 heading = normalize(Vec3{flock.goal.x - start.x, 0, flock.goal.z - start.z});
        const float spread = p_.separation_distance * 2;
        for (int i = random_.integer(p_.min_per_flock, p_.max_per_flock); i > 0; --i) {
            Bird bird;
            bird.position = {start.x + random_.range(-spread, spread),
                             std::min(ground + flock.altitude, ceiling_ - 2) + random_.range(-1, 1),
                             start.z + random_.range(-spread, spread)};
            while (!world.isFree(bird.position, kBodyRadius)) bird.position.y += 0.5f;
            bird.velocity = heading * mix(p_.min_speed, p_.max_speed, 0.5f);
            bird.facing = heading;
            bird.stateTime = 10;
            bird.flapPhase = random_.range(0, 2 * kPi);
            flock.birds.push_back(bird);
        }
        flocks_.push_back(std::move(flock));
    }
}

size_t Birds::count() const {
    size_t n = 0;
    for (const Flock& flock : flocks_) n += flock.birds.size();
    return n;
}

void Birds::addTo(CreatureGrid& grid) const {
    for (const Flock& flock : flocks_)
        for (const Bird& bird : flock.birds) grid.add({Kind::Bird, bird.position, bird.velocity});
}

Vec3 Birds::groupPosition(size_t flock) const {
    // A real bird rather than the center, where there may be nothing to see.
    const Vec3 center = centerOf(flocks_[flock]);
    Vec3 best = flocks_[flock].birds[0].position;
    for (const Bird& bird : flocks_[flock].birds)
        if (length(bird.position - center) < length(best - center)) best = bird.position;
    return best;
}

void Birds::update(float dt, const Frame& frame) {
    for (Flock& flock : flocks_) {
        flock.pending += dt;
        const bool far = length(centerOf(flock) - frame.eye) > simulation_.far_distance;
        if (far && flock.pending < 1 / simulation_.far_updates_per_second) continue;
        if (const float elapsed = flock.clock.due(flock.pending)) decide(flock, elapsed, frame);
        // Long frames are cut into short steps, so the flight stays stable at any frame rate.
        const int steps = std::max(1, int(std::ceil(flock.pending * 30)));
        for (int s = 0; s < steps; ++s) move(flock, flock.pending / float(steps), frame.world);
        flock.pending = 0;
    }
}

void Birds::chooseGoal(Flock& flock, Vec3 from, const World& world) {
    // Prefer an open place that can be reached in a straight line, else any open place.
    for (int attempt = 0; attempt < 60; ++attempt) {
        const float angle = random_.range(0, 2 * kPi), r = std::sqrt(random_.uniform()) * islandRadius_ * 0.8f;
        const Vec3 goal{std::cos(angle) * r, 0, std::sin(angle) * r};
        bool open = !blocked(world, goal.x, goal.z);
        for (int i = 0; i < 8; ++i)  // with room around it for the whole flock
            open = open && !blocked(world, goal.x + 12 * std::cos(float(i) * kPi / 4),
                                    goal.z + 12 * std::sin(float(i) * kPi / 4));
        if (!open) continue;
        flock.goal = goal;
        if (std::hypot(goal.x - from.x, goal.z - from.z) > 80 && clearPath(world, from, goal)) break;
    }
    flock.goalTime = 40;
}

bool Birds::clearPath(const World& world, Vec3 from, Vec3 to) const {
    const Vec3 way{to.x - from.x, 0, to.z - from.z};
    const float distance = length(way);
    const Vec3 forward = normalize(way), side{-forward.z * 12, 0, forward.x * 12};
    for (float along = 0; along < distance; along += 10) {
        const Vec3 p = from + forward * along;
        if (blocked(world, p.x, p.z) || blocked(world, p.x + side.x, p.z + side.z) ||
            blocked(world, p.x - side.x, p.z - side.z))
            return false;
    }
    return true;
}

Vec3 Birds::clearHeading(const World& world, Vec3 position, Vec3 heading, Vec3 current) const {
    const auto clear = [&](Vec3 d) {
        for (const float ahead : {8.0f, 18.0f, 30.0f, 45.0f})
            if (blocked(world, position.x + d.x * ahead, position.z + d.z * ahead)) return false;
        return true;
    };
    if (clear(heading)) return heading;
    Vec3 best = heading * -1;
    float bestScore = -10;
    for (int i = -8; i <= 8; ++i) {
        const float angle = float(i) * radians(20), c = std::cos(angle), s = std::sin(angle);
        const Vec3 turned{heading.x * c - heading.z * s, 0, heading.x * s + heading.z * c};
        const float score = dot(turned, heading) + dot(turned, current);
        if (score > bestScore && clear(turned)) best = turned, bestScore = score;
    }
    return best;
}

void Birds::advance(Bird& bird, float dt, const World& world, bool collide) const {
    const Vec3 displacement = bird.velocity * dt;
    Vec3 next = collide ? world.moveSphere(bird.position, displacement, kBodyRadius) : bird.position + displacement;
    // Branches may be ignored, the ground never.
    if (!collide) next.y = std::max(next.y, world.terrain.height(next.x, next.z) + kBodyRadius);
    if (blocked(world, next.x, next.z) && !blocked(world, bird.position.x, bird.position.z)) {
        // Steering was too late: slide along the mountain side.
        const Vec3 p = bird.position;
        const auto h = [&](float dx, float dz) { return world.terrain.height(p.x + dx, p.z + dz); };
        const Vec3 uphill = normalize({h(2, 0) - h(-2, 0), 0, h(0, 2) - h(0, -2)});
        bird.velocity += uphill * -(std::max(0.0f, dot(bird.velocity, uphill)) + 1);
        next = world.moveSphere(p, bird.velocity * dt, kBodyRadius);
        if (blocked(world, next.x, next.z)) next = p;
    }
    if (next.y > ceiling_) {
        next.y = ceiling_;
        bird.velocity.y = std::min(bird.velocity.y, 0.0f);
    }
    bird.position = next;
}

bool Birds::isThreat(Kind kind) const {
    switch (kind) {
        case Kind::Camera: return p_.camera_is_threat;
        case Kind::Bird:
        case Kind::Goat:
        case Kind::Rabbit: return false;
        case Kind::Gorilla:
        case Kind::Human: return true;
    }
    return false;
}

// A threat must be close and coming closer; only a very close one frightens while still.
// The faster it comes, the sooner birds leave, as real ones do.
bool Birds::frightens(const Sighting& threat, Vec3 position) const {
    const Vec3 to = position - threat.position;
    const float distance = length(to);
    if (distance < p_.panic_distance) return true;
    const float closing = dot(threat.velocity, to) / distance;
    return closing > p_.threat_min_approach_speed &&
           distance < std::max(p_.threat_distance, closing * p_.threat_reaction_seconds);
}

void Birds::spreadTakeoff(Flock& flock, Vec3 origin, float spreadSeconds) {
    for (Bird& bird : flock.birds) {
        if (bird.state == Bird::State::Flying) continue;
        // About one spreadSeconds per 10 m, with individual reaction times. Stragglers
        // still on their way do not wait longer than the edge of the flock.
        const float delay =
            spreadSeconds * (std::min(length(bird.position - origin), 30.0f) * 0.1f + random_.range(0, 0.6f));
        bird.takeoffDelay = bird.takeoffDelay < 0 ? delay : std::min(bird.takeoffDelay, delay);
    }
    flock.flightTime = random_.range(p_.flight_seconds_min, p_.flight_seconds_max);
    flock.altitude = random_.range(p_.min_altitude, p_.max_altitude);
}

bool Birds::chooseLanding(Flock& flock, const Frame& frame) {
    const World& world = frame.world;
    const auto& trees = world.forest.trees();
    if (trees.empty()) return false;
    // The nearest of a few random trees, but not right below: leave room to descend.
    const Vec3 center = centerOf(flock);
    const Tree* best = nullptr;
    float bestDistance = 250;
    for (int i = 0; i < 60; ++i) {
        const Tree& tree = trees[random_.next() % trees.size()];
        const float d = std::hypot(tree.position.x - center.x, tree.position.z - center.z);
        if (!tree.standing || d < 40 || d >= bestDistance) continue;
        bool safe = tree.top + 2 < ceiling_ && clearPath(world, center, tree.position);
        if (safe)
            frame.creatures.visitNear(tree.position, p_.threat_distance * 1.5f,
                                      [&](const Sighting& other) { safe = safe && !isThreat(other.kind); });
        if (safe) best = &tree, bestDistance = d;
    }
    if (!best) return false;

    // Share out the perches of that tree and its neighbours, except those already taken.
    struct Spot { int tree; Vec3 position; };
    std::vector<Spot> spots;
    world.forest.visitNear(best->position.x, best->position.z, 15, [&](const Tree& tree) {
        if (!tree.standing || tree.top + 2 > ceiling_ || length(tree.position - best->position) > 20) return;
        for (const Vec3 point : perches(tree)) {
            const Vec3 position = point + Vec3{0, kBodyHeight * p_.wingspan, 0};
            bool taken = blocked(world, position.x, position.z);  // or out of reach
            for (const Flock& other : flocks_)
                for (const Bird& bird : other.birds)
                    taken = taken || (bird.state != Bird::State::Flying && length(bird.perch - position) < 0.6f);
            if (!taken) spots.push_back({tree.id, position});
        }
    });
    if (spots.size() < flock.birds.size()) return false;
    for (Bird& bird : flock.birds) {
        const size_t pick = random_.next() % spots.size();
        bird.state = Bird::State::Landing;
        bird.stateTime = 0;
        bird.takeoffDelay = -1;
        bird.tree = spots[pick].tree;
        bird.perch = spots[pick].position;
        spots[pick] = spots.back();
        spots.pop_back();
    }
    return true;
}

// Everything that needs to be thought about only a few times per second.
void Birds::decide(Flock& flock, float elapsed, const Frame& frame) {
    const World& world = frame.world;
    bool allFlying = true;
    for (const Bird& bird : flock.birds) allFlying = allFlying && bird.state == Bird::State::Flying;
    const Vec3 center = centerOf(flock);

    flock.threats.clear();
    const float reach = 30 + std::max(p_.threat_distance, frame.creatures.fastest() * p_.threat_reaction_seconds);
    frame.creatures.visitNear(center, reach, [&](const Sighting& other) {
        if (isThreat(other.kind)) flock.threats.push_back(other);
    });

    flock.goalTime -= elapsed;
    if (flock.goalTime < 0 || std::hypot(flock.goal.x - center.x, flock.goal.z - center.z) < 30) chooseGoal(flock, center, world);
    flock.route = clearHeading(world, center, normalize(Vec3{flock.goal.x - center.x, 0, flock.goal.z - center.z}), flock.route);
    if (allFlying) {
        flock.flightTime -= elapsed;
        if (flock.flightTime < 0 && !chooseLanding(flock, frame)) flock.flightTime = 1;  // retry soon
    }

    // Decisions of single birds, which the others then follow.
    for (const Bird& bird : flock.birds) {
        if (bird.state == Bird::State::Flying || bird.takeoffDelay >= 0) continue;
        const Sighting* scary = nullptr;
        for (const Sighting& threat : flock.threats)
            if (frightens(threat, bird.position)) scary = &threat;
        if (scary) {
            spreadTakeoff(flock, bird.position, p_.alarm_spread_seconds);
            const Vec3 away = center - scary->position;
            const Vec3 goal = center + normalize(Vec3{away.x, 0, away.z}) * 150;
            flock.goal = limit({goal.x, 0, goal.z}, islandRadius_ * 0.9f);
            flock.goalTime = 15;
            break;
        }
        const bool bored = bird.state == Bird::State::Perched && bird.stateTime > p_.rest_seconds_min &&
                           random_.uniform() < p_.takeoff_chance_per_second * elapsed;
        const bool lost = bird.state == Bird::State::Landing && bird.stateTime > 25;  // cannot reach its perch
        if (bored || lost || !world.forest.trees()[size_t(bird.tree)].standing) {
            spreadTakeoff(flock, bird.position, bored || lost ? p_.calm_spread_seconds : p_.alarm_spread_seconds);
            break;
        }
    }

    // Look out for peaks: along the flight, or on the way to the perch.
    for (Bird& bird : flock.birds) {
        bird.detouring = false;
        if (bird.state == Bird::State::Perched) continue;
        const Vec3 way = bird.state == Bird::State::Landing ? bird.perch - bird.position : bird.velocity;
        const Vec3 current = bird.state == Bird::State::Landing ? normalize(bird.velocity) : flock.route;
        const Vec3 heading = normalize({way.x, 0, way.z});
        bird.detour = clearHeading(world, bird.position, heading, current);
        bird.detouring = length(bird.detour - heading) > 0.01f;
    }
}

void Birds::move(Flock& flock, float dt, const World& world) {
    for (Bird& bird : flock.birds) {
        bird.stateTime += dt;
        if (bird.takeoffDelay >= 0 && (bird.takeoffDelay -= dt) < 0) {
            if (bird.state == Bird::State::Perched) {  // jump up and forward
                const Vec3 ahead = normalize(Vec3{bird.facing.x, 0, bird.facing.z});
                bird.velocity = ahead * (p_.min_speed * 0.5f) + Vec3{0, p_.min_speed * 0.6f, 0};
            }
            bird.state = Bird::State::Flying;
            bird.stateTime = 0;
        }
        switch (bird.state) {
            case Bird::State::Flying: fly(flock, bird, dt, world); break;
            case Bird::State::Landing: land(flock, bird, dt, world); break;
            case Bird::State::Perched: rest(flock, bird, dt); break;
        }
    }
}

void Birds::fly(Flock& flock, Bird& bird, float dt, const World& world) {
    // The three rules of boids: keep apart, fly the same way, stay together.
    Vec3 apart, sumVelocity, sumPosition;
    int others = 0;
    for (const Bird& other : flock.birds) {
        if (&other == &bird || other.state != Bird::State::Flying) continue;
        const Vec3 d = bird.position - other.position;
        const float distance = std::max(length(d), 0.05f);
        if (distance < p_.separation_distance) apart += d * (1 / (distance * distance));
        sumVelocity += other.velocity;
        sumPosition += other.position;
        ++others;
    }
    Vec3 pull = apart * p_.separation_weight;
    if (others > 0) {
        const float inv = 1 / float(others);
        pull += (sumVelocity * inv - bird.velocity) * p_.alignment_weight;
        pull += (sumPosition * inv - bird.position) * p_.cohesion_weight;
    }
    pull += flock.route * p_.goal_weight;

    // A slowly changing whim keeps the flock from looking mechanical.
    bird.wander += Vec3{random_.range(-1, 1), random_.range(-0.4f, 0.4f), random_.range(-1, 1)} * (4 * std::sqrt(dt));
    bird.wander = bird.wander * (1 - approach(1, dt));
    pull += bird.wander * p_.wander_weight;

    bool fleeing = false;
    for (const Sighting& threat : flock.threats) {
        const Vec3 away = bird.position - threat.position;
        const float distance = length(away);
        if (distance >= p_.threat_distance) continue;
        pull += normalize(away) * (2 * p_.max_acceleration * (1 - distance / p_.threat_distance));
        fleeing = true;
    }
    // Peaks above the ceiling matter more than anything else.
    const Vec3 level{bird.velocity.x, 0, bird.velocity.z};
    if (bird.detouring) pull = pull * 0.2f + (bird.detour * p_.max_speed - level) * 3;
    Vec3 acceleration = limit(pull, p_.max_acceleration);

    // Follow the relief, looking ahead to climb before reaching a slope.
    float ground = world.seaLevel;
    for (const float seconds : {0.0f, 1.0f, 2.5f})
        ground = std::max(ground, world.terrain.height(bird.position.x + bird.velocity.x * seconds,
                                                       bird.position.z + bird.velocity.z * seconds));
    const float height = std::min(ground + flock.altitude, ceiling_ - 2);
    const float climb = (height - bird.position.y) * 0.6f - bird.velocity.y * 1.1f;
    acceleration.y += std::clamp(climb, -p_.max_acceleration * 0.5f, p_.max_acceleration);

    bird.velocity += acceleration * dt;
    const float horizontal = std::hypot(bird.velocity.x, bird.velocity.z);
    const float started = std::min(1.0f, bird.stateTime / 1.5f);  // still gathering speed after take-off
    const float steepest = horizontal * mix(1.5f, 0.7f, started) + 0.5f;
    bird.velocity.y = std::clamp(bird.velocity.y, -steepest, steepest);
    const float speed = length(bird.velocity);
    const float wanted = std::clamp(speed, p_.min_speed * started, p_.max_speed * (fleeing ? 1.3f : 1.0f));
    if (speed > 0.01f) bird.velocity = bird.velocity * (wanted / speed);

    // Just after take-off, it is still leaving the branches it was sitting on.
    advance(bird, dt, world, bird.stateTime >= 0.8f || bird.tree < 0);
    animate(bird, acceleration, dt);
}

void Birds::land(Flock& flock, Bird& bird, float dt, const World& world) {
    // Glide down towards a point above the perch that sinks onto it as the bird gets near.
    const float across = std::hypot(bird.perch.x - bird.position.x, bird.perch.z - bird.position.z);
    const Vec3 target = bird.perch + Vec3{0, std::min(12.0f, across * 0.35f), 0};
    const Vec3 to = target - bird.position;
    const float distance = length(bird.perch - bird.position);
    if (distance < 0.35f) {
        bird.state = Bird::State::Perched;
        bird.stateTime = 0;
        return;
    }
    const float speed = std::clamp(distance * 0.9f, 1.8f, p_.max_speed);
    Vec3 wanted = normalize(to) * speed;
    if (distance > 5)
        for (const Bird& other : flock.birds) {
            const Vec3 d = bird.position - other.position;
            const float gap = length(d);
            if (&other != &bird && gap < p_.separation_distance && gap > 0.01f) wanted += d * (1.5f / gap);
        }
    // Relief on the way: go over it.
    const float ahead = world.terrain.height(bird.position.x + bird.velocity.x, bird.position.z + bird.velocity.z);
    if (distance > 20 && bird.position.y < ahead + 8) wanted.y = std::max(wanted.y, speed * 0.6f);

    if (distance > 20 && bird.detouring) {
        const float level = std::hypot(wanted.x, wanted.z);
        wanted = {bird.detour.x * level, wanted.y, bird.detour.z * level};
    }

    const Vec3 before = bird.velocity;
    bird.velocity += (wanted - bird.velocity) * approach(distance < 20 ? 3.5f : 1.5f, dt);
    // The last meters are inside the collider of the chosen tree.
    advance(bird, dt, world, distance >= 4);
    animate(bird, (bird.velocity - before) * (1 / dt), dt);
    if (distance < 6) bird.flapStrength = std::max(bird.flapStrength, 0.8f);  // brake
}

void Birds::rest(Flock&, Bird& bird, float dt) {
    bird.position += (bird.perch - bird.position) * approach(8, dt);
    bird.velocity = {};
    bird.fold += (1 - bird.fold) * approach(6, dt);
    bird.roll *= 1 - approach(6, dt);
    bird.flapStrength *= 1 - approach(6, dt);
    // Look around now and then; a bird sits with its head up.
    if (random_.uniform() < 0.3f * dt) {
        const float angle = random_.range(-1.2f, 1.2f), c = std::cos(angle), s = std::sin(angle);
        bird.wander = {bird.facing.x * c - bird.facing.z * s, 0, bird.facing.x * s + bird.facing.z * c};
    }
    Vec3 look{bird.wander.x, 0, bird.wander.z};
    if (length(look) < 0.05f) look = {bird.facing.x, 0, bird.facing.z};
    look = normalize(look) + Vec3{0, 0.45f, 0};
    bird.facing = normalize(bird.facing + (normalize(look) - bird.facing) * approach(8, dt));
}

void Birds::animate(Bird& bird, Vec3 acceleration, float dt) const {
    const Vec3 direction = normalize(bird.velocity);
    if (length(bird.velocity) > 0.5f) {
        const Vec3 turned = bird.facing + (direction - bird.facing) * approach(8, dt);
        if (length(turned) > 0.1f) bird.facing = normalize(turned);
    }
    const Vec3 right = normalize(cross(bird.facing, {0, 1, 0}));
    const float lean = std::clamp(dot(acceleration, right) / 12, -0.9f, 0.9f);
    bird.roll += (lean - bird.roll) * approach(4, dt);
    bird.fold *= 1 - approach(12, dt);
    // Beat the wings hard to climb or to take off, glide when going down.
    const float effort = bird.stateTime < 1.5f && bird.state == Bird::State::Flying
                             ? 1.0f
                             : std::clamp(0.45f + direction.y * 2, 0.06f, 1.0f);
    bird.flapStrength += (effort - bird.flapStrength) * approach(3, dt);
    bird.flapPhase = std::fmod(bird.flapPhase + dt * 2 * kPi * p_.flaps_per_second * (0.7f + 0.5f * bird.flapStrength),
                               2 * kPi);
}
