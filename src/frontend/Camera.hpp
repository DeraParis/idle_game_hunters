#pragma once
#include "backend/World.hpp"

struct CameraInput {  // each axis in [-1, 1]
    float forward = 0, right = 0, up = 0, turn = 0;
    bool moves() const { return forward != 0 || right != 0 || up != 0; }
};

class Camera {
public:
    Camera(const CameraParameters& parameters, const World& world);

    // When locked on a creature, follow() must be called next: it does the turn.
    void update(const CameraInput& input, float dt, const World& world, bool locked = false);

    // Moves towards what is seen at a point of the view (x and y from -1 to 1, y up), or away
    // from it when 'notches' is negative. Far things come closer faster.
    void zoom(float notches, float x, float y, float aspect, const World& world);
    void zoomTo(Vec3 target, float notches);  // the same, towards a creature
    // Direction of what is seen at a point of the view.
    Vec3 ray(float x, float y, float aspect) const;

    // Locks the view on 'target': moves by 'step' like it, turns around it, and looks at it.
    // Rises over hills, slides along trees, and passes to a free place when they hold it back.
    void follow(Vec3 step, Vec3 target, const World& world);

    // Jumps to a free place from where 'target' is in the middle of the view, turning as
    // little as possible.
    void lookAt(Vec3 target, const World& world);

    Vec3 position() const { return position_; }
    Vec3 velocity() const { return moved_; }  // as really travelled, after collisions
    float yaw() const { return yaw_; }  // radians, 0 looks towards -z, positive turns right
    Vec3 viewDirection() const;
    Mat4 viewProjection(float aspect) const;

private:
    void zoomBy(Vec3 direction, float distance, float notches);

    CameraParameters p_;
    Vec3 position_;
    Vec3 velocity_, moved_;
    Vec3 late_;  // part of the way that obstacles prevented while following
    Vec3 zoom_;  // still to be travelled
    float yaw_, turnVelocity_ = 0;
    float tilt_ = 0;  // added to the pitch, to look at a creature
    bool locked_ = false;
    float turn_ = 0;  // left to follow()
    float yawError_ = 0, pitchError_ = 0;  // the view turns smoothly to a creature just selected
};
