#include "frontend/Camera.hpp"

#include <limits>

constexpr float kStartDistance = 60;  // meters to the coast

Camera::Camera(const CameraParameters& parameters, const World& world)
    : p_(parameters), position_(parameters.start_position), yaw_(radians(parameters.start_yaw_degrees)) {
    // A start over the sea is moved in front of the coast, whatever the shape of the island.
    const Vec3 ahead{std::sin(yaw_), 0, -std::cos(yaw_)};
    const auto isSea = [&](Vec3 at) { return world.terrain.height(at.x, at.z) <= world.seaLevel; };
    const float half = world.terrain.size() / 2;
    if (isSea(position_))
        for (Vec3 next = position_; std::abs(next.x) < half && std::abs(next.z) < half; next += ahead)
            if (!isSea(next + ahead * kStartDistance)) {
                position_ = next;
                break;
            }
    // A start point inside a mountain or a tree is moved up into the open.
    while (!world.isFree(position_, p_.collision_radius)) position_.y += 0.25f;
}

void Camera::update(const CameraInput& input, float dt, const World& world, bool locked) {
    if (input.moves()) late_ = {};  // the player chose this place
    const Vec3 forward{std::sin(yaw_), 0, -std::cos(yaw_)}, right{std::cos(yaw_), 0, std::sin(yaw_)};
    Vec3 move = forward * input.forward + right * input.right;
    if (length(move) > 1) move = normalize(move);  // diagonals are not faster
    const Vec3 target = move * p_.move_speed + Vec3{0, input.up * p_.vertical_speed, 0};

    const float blend = p_.smoothing > 0 ? 1 - std::exp(-p_.smoothing * dt) : 1;
    if (!locked) {
        locked_ = false;
        tilt_ -= tilt_ * blend;
    }
    yawError_ -= yawError_ * blend;
    pitchError_ -= pitchError_ * blend;
    velocity_ += (target - velocity_) * blend;
    turnVelocity_ += (input.turn * radians(p_.turn_speed_degrees) - turnVelocity_) * blend;
    turn_ = locked ? turnVelocity_ * dt : 0;
    if (!locked) yaw_ = std::remainder(yaw_ + turnVelocity_ * dt, 2 * kPi);

    const Vec3 zoomStep = zoom_ * (1 - std::exp(-12 * dt));
    zoom_ = zoom_ - zoomStep;
    Vec3 wanted = position_ + velocity_ * dt + zoomStep;
    wanted.y = std::min(wanted.y, std::max(position_.y, p_.max_altitude));
    const float distance = std::hypot(wanted.x, wanted.z);
    if (distance > p_.max_distance_from_center) {
        const float k = p_.max_distance_from_center / distance;
        wanted.x *= k;
        wanted.z *= k;
    }
    const Vec3 before = position_;
    position_ = world.moveSphere(position_, wanted - position_, p_.collision_radius);
    moved_ = dt > 0 ? (position_ - before) * (1 / dt) : Vec3{};
}

Vec3 Camera::ray(float x, float y, float aspect) const {
    const Vec3 forward = viewDirection();
    const Vec3 right = normalize(cross(forward, {0, 1, 0})), up = cross(right, forward);
    const float edge = std::tan(radians(p_.field_of_view_degrees) / 2);
    return normalize(forward + right * (x * edge * aspect) + up * (y * edge));
}

void Camera::zoom(float notches, float x, float y, float aspect, const World& world) {
    const Vec3 direction = ray(x, y, aspect);
    // From where the previous notches will lead.
    zoomBy(direction, world.rayToGround(position_ + zoom_, direction, p_.far_plane), notches);
}

void Camera::zoomTo(Vec3 target, float notches) {
    const Vec3 to = target - (position_ + zoom_);
    zoomBy(normalize(to), length(to), notches);
}

void Camera::zoomBy(Vec3 direction, float distance, float notches) {
    const float step = std::clamp(distance * p_.zoom_fraction, p_.zoom_min_step, p_.zoom_max_step);
    // Stop in front of the target, rather than slide past it.
    zoom_ += direction * std::min(notches * step, std::max(0.0f, distance - p_.zoom_closest));
}

void Camera::follow(Vec3 step, Vec3 target, const World& world) {
    // Where it would be without obstacles.
    const Vec3 offset = position_ + late_ - (target - step);
    const float c = std::cos(turn_), s = std::sin(turn_);
    const Vec3 turned{offset.x * c - offset.z * s, offset.y, offset.x * s + offset.z * c};
    const Vec3 ideal = target + turned;
    turn_ = 0;

    // Rises over the hills...
    const float r = p_.collision_radius;
    const auto aboveGround = [&](Vec3 p) {
        p.y = std::max(p.y, std::max(world.seaLevel, world.terrain.height(p.x, p.z)) + 1.5f * r);
        return p;
    };
    const Vec3 goal = aboveGround(ideal);
    position_ = world.moveSphere(position_, goal - position_, r);
    // ...and when a tree holds it back, jumps to the best place that is free.
    if (length(goal - position_) > p_.jump_distance * 0.2f) {
        const Vec3 before = position_;
        const float distance = length(turned);
        float best = std::numeric_limits<float>::max();
        for (float closer = 0; closer <= distance * 0.7f && closer <= p_.jump_distance; closer += 1)
            for (float rise = 0; rise <= 8; rise += 1) {
                const Vec3 place = aboveGround(target + turned * (1 - closer / distance)) + Vec3{0, rise, 0};
                const float cost = closer + rise + 0.5f * length(place - before);
                if (cost >= best || !world.isFree(place, r)) continue;
                best = cost;
                position_ = place;
            }
    }
    late_ = ideal - position_;

    const Vec3 to = target - position_;
    const float yaw = std::atan2(to.x, -to.z), pitch = std::atan2(to.y, std::hypot(to.x, to.z)) - radians(p_.pitch_degrees);
    if (!locked_) {
        locked_ = true;
        yawError_ = std::remainder(yaw_ - yaw, 2 * kPi);
        pitchError_ = tilt_ - pitch;
    }
    yaw_ = std::remainder(yaw + yawError_, 2 * kPi);
    tilt_ = pitch + pitchError_;
}

void Camera::lookAt(Vec3 target, const World& world) {
    const float yaw = yaw_;
    velocity_ = moved_ = zoom_ = late_ = {};
    turnVelocity_ = turn_ = tilt_ = 0;
    locked_ = false;
    constexpr int kDirections = 16;
    // Nothing must be in between, even if it means coming closer. Failing that, except just
    // around the target: a bird may sit inside a tree.
    struct Try { float distance, margin; };
    const float far = p_.jump_distance;
    for (const auto [distance, margin] : {Try{far, 0.8f}, Try{far * 0.6f, 0.8f}, Try{far * 0.35f, 0.8f}, Try{far, 3}})
        for (int i = 0; i < kDirections; ++i) {
            // 0, 1, -1, 2, -2... steps away from the current direction.
            yaw_ = std::remainder(yaw + float(i % 2 ? (i + 1) / 2 : -i / 2) * 2 * kPi / kDirections, 2 * kPi);
            position_ = target - viewDirection() * distance;
            bool clear = world.isFree(position_, p_.collision_radius);
            for (float d = p_.collision_radius; clear && d < distance - margin; d += 0.5f)
                clear = world.isFree(position_ + viewDirection() * d, 0.1f);
            if (clear) return;
        }
    yaw_ = yaw;
    position_ = target - viewDirection() * p_.jump_distance;
    while (!world.isFree(position_, p_.collision_radius)) position_.y += 0.25f;
}

Vec3 Camera::viewDirection() const {
    const float pitch = std::clamp(radians(p_.pitch_degrees) + tilt_, -1.45f, 1.45f);
    return {std::sin(yaw_) * std::cos(pitch), std::sin(pitch), -std::cos(yaw_) * std::cos(pitch)};
}

Mat4 Camera::viewProjection(float aspect) const {
    return perspective(radians(p_.field_of_view_degrees), aspect, p_.near_plane, p_.far_plane) *
           lookTo(position_, viewDirection(), {0, 1, 0});
}
