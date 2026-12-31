#pragma once
#include <deque>
#include <memory>
#include <optional>
#include <unordered_map>
#include <unordered_set>

#include "backend/Territories.hpp"
#include "creatures/Creatures.hpp"
#include "creatures/GroundMemory.hpp"

enum class Sex { Male, Female };

// A creature that lives on the ground.
struct Walker {
    int id = 0;  // from 1
    Sex sex = Sex::Male;
    Vec3 position;     // its feet
    float yaw = 0;     // 0 looks towards +z, a quarter turn towards +x
    float walkPhase = 0;
    bool walking = false;

    // Has stopped and turns around to find something, or a better path.
    bool isLookingAround() const { return scanLeft > 0; }

    // Position and rotation between the last two updates, for smooth drawing. part: 0 to 1.
    struct Pose { Vec3 position; float yaw, walkPhase, gaze; };
    Pose pose(float part) const;
    Pose previous{};

    // Internal state of the behaviour.
    double standsStillUntil = 0, timer = 0, nextLook = 0;
    int tree = -1;
    Vec2 anchor;
    std::optional<Vec2> waypoint;
    float scanLeft = 0, scanTurn = 1;  // angle, and side to which it turns
    float hope = 0;                // interest of the place where it goes, when it chose it
    std::shared_ptr<GroundMemory> memory;  // what it has seen; a copy of the creature shares it
    double nextObservation = 0;
    float gaze = 0;                // direction of the head, compared with the body
    float walkedSinceScan = 1e9f;  // it begins by looking around
    bool sawEverything = false;    // the last time it chose, nothing was left to discover
    bool avoidsOldGround = false;  // stays away from the places where it has already been
    std::unordered_set<int64_t> walked;    // squares of the map just around its way
    Vec2 danger;                           // place to avoid for some time, because of an enemy
    double dangerUntil = 0;
    std::optional<Vec2> lastRemembered;
    std::deque<Vec2> path;  // way around an obstacle
    std::optional<Vec2> pathGoal;
    bool hasNoWay = false;
    float timeAtEdge = 0;  // of its range, that holds it back on this way
    std::unordered_map<int, double> ignored;  // until when; see the keys below
};

// What the creatures that walk have in common: sight, search of an unknown place, and walk.
class Walkers : public Species {
public:
    float drawPart() const { return pending_ / step_; }  // for Walker::pose()

protected:
    void applyCommon(const Parameters& parameters) { common_ = parameters.creatures; }
    Walkers(const Parameters& parameters, const World& world, uint64_t seed);

    // How a creature explores: only on low ground, where the fruit trees grow, or anywhere. It may
    // also walk some distance before it stops to look around again. speed: 0 for a usual walk.
    struct Search { bool lowGround; float walkBeforeScan = 0, speed = 0; };
    // The ground where it accepts to search and to walk, unless there is no other way.
    virtual bool likes(const Walker&, Vec2 /*place*/) const { return true; }

    // Unlike likes(), this has no exception.
    bool canEnter(Vec2 place) const { return !range_ || range_->at(place) != 0; }

    // What can be ignored for a while.
    static int treeKey(int tree) { return tree; }
    static int creatureKey(Kind kind, int id) { return (int(kind) + 1) * 10'000'000 + id; }
    static int houseKey(int house) { return -house; }

    // Forgets the current move, and waits before the next one if there is a duration.
    static void restart(Walker& w, double duration = 0);

    // Senses. 'scale' is the size of the creature, 1 for the largest.
    bool looks(Walker& w);  // the eyes work a few times per second
    // Or -1. onlyNew: ignores the trees where it has already walked, except the nearest ones.
    int findFruitTree(const Walker& w, float scale, bool onlyNew = false) const;
    Sight sight(const Walker& w, float scale) const;  // for drawing, see sees()
    bool sees(const Walker& w, float scale, Vec3 point, int targetTree = -1) const;
    bool isIgnored(const Walker& w, int key) const;
    bool isDangerous(const Walker& w, Vec2 place) const;  // nearer to an enemy that it avoids

    void observe(Walker& w, float scale);  // remembers the ground that it sees

    // Movement.
    void explore(Walker& w, float scale, Search search, float seconds);
    void rememberPlace(Walker& w) const;
    void stroll(Walker& w, float scale, Vec2 center, float radius, float seconds);
    // Goes to a point, around the sea and the cliffs if needed. True on arrival.
    bool walk(Walker& w, float scale, Vec2 goal, float stopDistance, float speed, float seconds);
    bool givesUp(Walker& w, std::optional<int> key);  // when there is no way
    Vec3 onGround(Vec2 p, float scale) const;
    Vec2 randomPoint(Vec2 center, float minRadius, float maxRadius);
    Vec2 wayOut(const Walker& w);  // a random place that is not far
    Vec2 randomPlace();  // on the main land or in the range, never on an islet or a ledge

    // True if a ray meets the creature, with a small tolerance, before "distance", then updated.
    static bool isAimedAt(Vec3 position, float scale, Vec3 origin, Vec3 direction, float& distance);

    // The trunk or the house that leaves no room for the creature at this place.
    struct Obstacle { Vec2 center; float room; };  // room: distance to keep from the center
    std::optional<Obstacle> obstacleAt(Vec2 p, float scale) const;

    CreatureParameters common_;
    const World& world_;
    Random random_;
    PathSearch search_;
    ViewField field_{11, 20};
    const float highestTree_;
    const float step_;    // seconds between two updates
    std::optional<Territories> range_;  // the only ground where this species goes; nothing for no limit
    float pending_ = 0;
    double time_ = 0;

private:
    float interestAround(const Walker& w, Vec2 place) const;
    void beginScan(Walker& w) const;
    std::optional<Vec2> bestPlace(Walker& w, Search search);
    bool isKnown(const Walker& w, Vec2 place) const { return (!w.memory || w.memory->hasSeen(place)) && likes(w, place) && canEnter(place); }
    bool isLineKnown(const Walker& w, Vec2 from, Vec2 to) const;
    bool isLineOpen(Vec2 from, Vec2 to) const;
    bool staysInRange(Vec2 from, Vec2& to) const;  // false if it had to turn aside
    Vec2 aroundObstacles(Vec2 from, Vec2 to, float scale) const;
};
