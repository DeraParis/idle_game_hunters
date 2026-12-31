#pragma once
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "backend/ViewField.hpp"
#include "backend/World.hpp"

// Common base of everything that lives on the island.
//
// Each frame, all species read the same snapshot of the creatures (CreatureGrid) and each
// changes only its own members. Changes to anything shared, such as felling a tree, are
// requested through Actions and carried out once every species has moved. The result does not
// depend on the order of the species, and they could be updated on several threads.

enum class Kind { Camera, Bird, Gorilla, Human, Goat, Rabbit };

// What others can see of a creature.
struct Sighting {
    Kind kind;
    Vec3 position, velocity;
    int id = 0;
    bool canBeAttacked = false;
    int prey = 0;  // id of the one that it attacks
};

// Finds creatures by place, without going through all of them.
class CreatureGrid {
public:
    explicit CreatureGrid(float worldSize);

    void clear();
    void add(const Sighting& creature);

    // Calls visit(sighting) for each creature within 'radius', measured horizontally.
    template <class Visit>
    void visitNear(Vec3 center, float radius, const Visit& visit) const {
        for (int j = cell(center.z - radius); j <= cell(center.z + radius); ++j)
            for (int i = cell(center.x - radius); i <= cell(center.x + radius); ++i)
                for (int k = first_[size_t(j * side_ + i)]; k >= 0; k = creatures_[size_t(k)].next) {
                    const Sighting& s = creatures_[size_t(k)].sighting;
                    const float dx = s.position.x - center.x, dz = s.position.z - center.z;
                    if (dx * dx + dz * dz <= radius * radius) visit(s);
                }
    }

    // By its id; null if it is not there.
    const Sighting* find(Kind kind, int id) const {
        for (const Entry& e : creatures_)
            if (e.sighting.id == id && e.sighting.kind == kind) return &e.sighting;
        return nullptr;
    }

    float fastest() const { return fastest_; }  // speed of the fastest creature present

private:
    static constexpr float kCellSize = 16;
    struct Entry {
        Sighting sighting;
        int next;  // other creature of the same cell, or -1
    };
    int cell(float v) const { return std::clamp(int(std::floor(v / kCellSize)) + side_ / 2, 0, side_ - 1); }

    int side_;
    std::vector<int> first_;
    std::vector<Entry> creatures_;
    float fastest_ = 0;
};

// Requests to change the world, applied at the end of the frame.
class Actions {
public:
    // Returns false if it is already cut, or if somebody asked for it during this frame.
    bool cutTree(const Forest& forest, int id);
    // Returns false if no fruit is left, counting those already asked for during this frame.
    bool takeFruit(const Forest& forest, int tree);
    void showHouses(const std::vector<House>& houses) { houses_ = houses; }
    void apply(World& world);

    // A human and a gorilla, a goat or a rabbit that have reached each other. See Fights.
    struct Attack { Kind kind; int prey, human; };  // kind: of the prey
    void attack(Kind kind, int prey, int human) { attacks_.push_back({kind, prey, human}); }
    std::vector<Attack> takeAttacks() { return std::exchange(attacks_, {}); }

private:
    std::vector<int> cutTrees_, takenFruits_;
    std::optional<std::vector<House>> houses_;
    std::vector<Attack> attacks_;
};

// A species that the humans can hunt. For Fights.
class Prey {
public:
    virtual ~Prey() = default;
    virtual bool canFight(int id) const = 0;
    virtual bool isAlive(int id) const = 0;
    virtual void startFighting(int id, int human) = 0;
    virtual void stopFighting(int id) = 0;  // it is free again
    virtual void kill(int id, const std::string& cause) = 0;
};

// What a species receives to update itself.
struct Frame {
    const World& world;
    const CreatureGrid& creatures;
    Actions& actions;
    Vec3 eye;  // creatures far from here may be updated less often
};

// Tells when to take decisions, a few times per second rather than every frame. Starting
// each clock at a random moment spreads the work over the frames.
class DecisionClock {
public:
    DecisionClock(float perSecond, Random& random) : interval_(1 / perSecond), left_(random.uniform() * interval_) {}
    // Returns the time since the last decision when a new one is due, else 0.
    float due(float dt) {
        elapsed_ += dt;
        if ((left_ -= dt) > 0) return 0;
        left_ = std::max(0.0f, left_ + interval_);
        const float elapsed = elapsed_;
        elapsed_ = 0;
        return elapsed;
    }

private:
    float interval_, left_, elapsed_ = 0;
};

// What the player reads about a creature.
struct Description {
    std::string title, state;
    std::vector<std::pair<std::string, std::string>> rows;
};

std::string clockText(double seconds);  // "4:05"

// Living creatures of a species that are counted together, like the young ones.
struct Population {
    std::string name;
    size_t count;
};

class Species {
public:
    virtual ~Species() = default;
    virtual std::string name() const = 0;
    virtual size_t count() const = 0;
    // For the graph of the populations: always the same names, in the same order.
    virtual std::vector<Population> population() const { return {{name(), count()}}; }
    virtual void update(float dt, const Frame& frame) = 0;
    virtual void addTo(CreatureGrid& grid) const = 0;
    // Places worth jumping to: one per creature, or one per flock, herd...
    virtual size_t groupCount() const = 0;
    virtual Vec3 groupPosition(size_t group) const = 0;

    // For species whose creatures can be selected one by one. Ids are positive and never reused.
    virtual int groupId(size_t) const { return -1; }
    // The creature that a ray meets before 'distance', which is then updated; or -1.
    virtual int pick(Vec3 /*origin*/, Vec3 /*direction*/, float& /*distance*/) const { return -1; }
    // Nothing when the creature does not exist any more.
    virtual std::optional<Vec3> positionOf(int) const { return std::nullopt; }
    virtual std::optional<Description> describe(int) const { return std::nullopt; }
    // What it sees now; nothing when it cannot see.
    virtual std::optional<Sight> sightOf(int) const { return std::nullopt; }
};
