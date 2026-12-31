#pragma once
#include <optional>

#include "backend/Census.hpp"
#include "creatures/Birds.hpp"
#include "creatures/Creatures.hpp"
#include "creatures/Fights.hpp"
#include "creatures/Goats.hpp"
#include "creatures/Rabbits.hpp"

// The world and everything that lives in it. To add a species: derive from Species, give it a
// Kind, and add it here as a member and in the species_ list.
class Simulation {
public:
    explicit Simulation(const Parameters& parameters);
    Simulation(const Simulation&) = delete;  // species_ points to the members
    Simulation& operator=(const Simulation&) = delete;

    // Changes the behaviour during the game. What only matters at the start is ignored: see LiveParameters.
    void apply(const Parameters& parameters);

    void update(float dt, Vec3 cameraPosition, Vec3 cameraVelocity);

    const World& world() const { return world_; }
    const Birds& birds() const { return birds_; }
    const Gorillas& gorillas() const { return gorillas_; }
    const Humans& humans() const { return humans_; }
    const Goats& goats() const { return goats_; }
    const Rabbits& rabbits() const { return rabbits_; }
    const Fights& fights() const { return fights_; }

    const Census& census() const { return census_; }

    // One creature, of a species whose creatures can be selected.
    struct Selection {
        const Species* species = nullptr;
        int id = -1;
        explicit operator bool() const { return species && id >= 0; }
        bool is(const Species& s, int i) const { return species == &s && id == i; }
    };
    struct Visit {
        Vec3 position;
        Selection creature;  // may be nothing, for a flock
    };
    // Goes through all the creatures of the island in turn; empty if there are none.
    std::optional<Visit> nextCreature();
    // The creature that comes after 'id' in a species, or the first one after the last; nothing
    // if there are none.
    static Selection next(const Species& species, int id);
    // The creature that a ray meets before 'distance', which is then updated.
    Selection pick(Vec3 origin, Vec3 direction, float& distance) const;

    struct Timing {
        std::string name;
        size_t count;
        float milliseconds;  // per frame
    };
    // Average since the previous call.
    std::vector<Timing> takeTimings();

private:
    World world_;
    CreatureGrid grid_;
    Actions actions_;
    Gorillas gorillas_;
    Birds birds_;
    Humans humans_;
    Goats goats_;
    Rabbits rabbits_;
    Fights fights_;
    std::vector<Species*> species_;
    Census census_;
    std::vector<double> seconds_;  // spent in each species
    int frames_ = 0;
    size_t visited_ = 0;
};
