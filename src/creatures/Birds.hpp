#pragma once
#include <vector>

#include "creatures/Creatures.hpp"

struct Bird {
    enum class State { Flying, Landing, Perched };
    State state = State::Flying;
    Vec3 position, velocity;
    float stateTime = 0;  // seconds since the state changed

    // Landing and Perched only.
    int tree = -1;
    Vec3 perch;
    float takeoffDelay = -1;  // counts down to take-off once the bird has reacted, else negative

    bool detouring = false;  // a peak is ahead...
    Vec3 detour;             // ...and this direction avoids it
    Vec3 wander;
    // For drawing.
    Vec3 facing{0, 0, -1};
    float roll = 0;       // positive leans to the right
    float flapPhase = 0, flapStrength = 1;
    float fold = 0;       // 0 = wings open, 1 = folded
};

struct Flock {
    explicit Flock(DecisionClock decisions) : clock(decisions) {}
    std::vector<Bird> birds;
    Vec3 color;
    Vec3 goal;            // where the flock is roaming to
    Vec3 route{0, 0, -1}; // direction to take now, around the peaks
    float goalTime = 0;   // before choosing another goal
    float flightTime = 0; // before looking for a place to land
    float altitude = 0;   // above ground
    DecisionClock clock;
    std::vector<Sighting> threats;  // frightening creatures around, as of the last decision
    float pending = 0;    // time not simulated yet, for flocks far from the camera
};

// Boids. A flock is small, so each bird simply looks at all the others of its flock.
class Birds : public Species {
public:
    Birds(const Parameters& parameters, const World& world);
    void apply(const Parameters& parameters);

    std::string name() const override { return "Birds"; }
    size_t count() const override;
    void update(float dt, const Frame& frame) override;
    void addTo(CreatureGrid& grid) const override;
    size_t groupCount() const override { return flocks_.size(); }
    Vec3 groupPosition(size_t flock) const override;

    const std::vector<Flock>& flocks() const { return flocks_; }
    float ceiling() const { return ceiling_; }  // world height that no bird exceeds

private:
    void decide(Flock& flock, float elapsed, const Frame& frame);
    void move(Flock& flock, float dt, const World& world);
    void fly(Flock& flock, Bird& bird, float dt, const World& world);
    void land(Flock& flock, Bird& bird, float dt, const World& world);
    void rest(Flock& flock, Bird& bird, float dt);
    void animate(Bird& bird, Vec3 acceleration, float dt) const;

    // Ground too close to the ceiling to fly over: birds go around it.
    bool blocked(const World& world, float x, float z) const {
        return world.terrain.height(x, z) > ceiling_ - kCeilingMargin;
    }
    // The horizontal direction closest to 'heading' that leads around the peaks. Among
    // similar ones, prefers the direction 'current' to avoid hesitating between two sides.
    Vec3 clearHeading(const World& world, Vec3 position, Vec3 heading, Vec3 current) const;
    // True if a flock can go straight from one place to the other without meeting a peak.
    bool clearPath(const World& world, Vec3 from, Vec3 to) const;
    void advance(Bird& bird, float dt, const World& world, bool collide) const;

    void chooseGoal(Flock& flock, Vec3 from, const World& world);
    bool chooseLanding(Flock& flock, const Frame& frame);
    // One bird leaves; the others follow, the nearest first.
    void spreadTakeoff(Flock& flock, Vec3 origin, float spreadSeconds);
    bool isThreat(Kind kind) const;
    bool frightens(const Sighting& threat, Vec3 position) const;

    BirdParameters p_;
    SimulationParameters simulation_;
    static constexpr float kCeilingMargin = 4;
    float islandRadius_;
    float ceiling_;
    Random random_;
    std::vector<Flock> flocks_;
};
