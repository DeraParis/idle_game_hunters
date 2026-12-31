#pragma once
#include <map>

#include "creatures/Walkers.hpp"

enum class HerdState {
    Searching, Mating, Dead,
    Crossing,                             // goes to another home
    GoingToPartner,                       // male
    GoingToRival, Fighting,               // male
    Resting,                              // mother with children
    Caught,                               // by humans, that try to kill it
    GrowingUp                             // child: follows its mother
};

struct HerdAnimal : Walker {
    HerdState state = HerdState::Searching;
    double age = 0;         // seconds; it dies at the end of its life time
    double growthLeft = 0;  // child: seconds before it is an adult
    int home = 0;           // where it lives, 0 while it changes
    int victories = 0;
    bool flees = false;     // has lost a fight, or escaped from humans
    int mother = 0;         // 0 for the first ones
    std::string causeOfDeath;

    bool isAdult() const { return growthLeft <= 0; }
    bool isAlive() const { return state != HerdState::Dead; }

    // Internal state of the behaviour.
    int partner = 0, rival = 0;
    bool raisedSon = false, raisedDaughter = false;  // that became adults in this step
    double homeSince = 0, crossingSince = 0, nextFight = 0, nextChoice = 0;
    int left = 0;                         // home that it leaves
    std::optional<Vec2> destination;      // in another home, that it has seen
    std::map<int, double> visits;         // when it left each home
    Vec2 fightCenter, fightDirection;
};

// What makes a species of herd animals different from another one.
struct HerdNature {
    Kind kind;
    std::string name, one, home, between;  // "Goats", "goat", "mountain", "Valley"
    float size;           // of an adult male; 1 is as large as a gorilla
    bool runsWhileCrossing;  // from the first step, and not only between two homes
};

// Where they live. They never leave the range, if there is one.
struct Habitat {
    Territories homes;
    std::optional<Territories> range = std::nullopt;
};

// Life of the goats and of the rabbits. They do not eat, and have a fixed life time. Each one lives
// in a home, a mountain or a meadow, and looks for a partner there. When it finds nobody, it goes to
// another home that it has seen, and runs on its way. Two males that meet fight: the younger one wins
// more often. The loser runs away to another home, or sometimes dies. The male dies after having
// children. They follow their mother, who stays in her home until they are adults. She dies at that
// moment if there are a male and a female among them. They do not see the humans that hunt them,
// but one that escapes runs away to another home.
class Herds : public Walkers, public Prey {
public:
    Herds(const Parameters& parameters, const World& world, const HerdParameters& rules, HerdNature nature, Habitat habitat, uint64_t seed);
    void apply(const Parameters& parameters, const HerdParameters& rules) { applyCommon(parameters), p_ = rules; }

    // Living animals, and the bodies that have not disappeared yet.
    const std::vector<HerdAnimal>& animals() const { return animals_; }
    const Territories& homes() const { return homes_; }
    float scale(const HerdAnimal& animal) const;

    std::string name() const override { return nature_.name; }
    size_t count() const override;
    std::vector<Population> population() const override;
    void update(float dt, const Frame& frame) override;
    void addTo(CreatureGrid& grid) const override;
    size_t groupCount() const override { return animals_.size(); }
    Vec3 groupPosition(size_t group) const override { return middle(animals_[group], animals_[group].position); }
    int groupId(size_t group) const override { return animals_[group].id; }
    int pick(Vec3 origin, Vec3 direction, float& distance) const override;
    std::optional<Vec3> positionOf(int id) const override;
    std::optional<Description> describe(int id) const override;
    std::optional<Sight> sightOf(int id) const override;

    // For Fights.
    bool canFight(int id) const override;
    bool isAlive(int id) const override;
    void startFighting(int id, int human) override;
    void stopFighting(int id) override;  // it runs away
    void kill(int id, const std::string& cause) override;

private:
    Vec3 middle(const HerdAnimal& g, Vec3 feet) const { return feet + Vec3{0, 1.1f * scale(g), 0}; }
    HerdAnimal create(Sex sex, Vec2 position);
    HerdAnimal* find(int id);
    const HerdAnimal* find(int id) const;
    bool likes(const Walker& walker, Vec2 place) const override;  // it stays in its home

    void live(HerdAnimal& animal, float seconds);
    void liveAsAdult(HerdAnimal& animal, float seconds);
    void enter(HerdAnimal& animal, HerdState state, double duration = 0);
    void settle(HerdAnimal& animal);  // in the home where it is, or looks for one
    void die(HerdAnimal& animal, const std::string& cause);
    float pace(const HerdAnimal& animal) const;
    void roam(HerdAnimal& animal, Vec2 center, float seconds);

    void cross(HerdAnimal& animal, bool flees);
    void travel(HerdAnimal& animal, float seconds);
    std::optional<Vec2> otherHome(const HerdAnimal& animal) const;

    bool canBeHunted(const HerdAnimal& animal) const;
    bool isBusy(const HerdAnimal& animal) const;
    bool hasYoung(const HerdAnimal& animal) const;
    bool isFree(const HerdAnimal& animal) const;  // for a partner
    bool goToPartner(HerdAnimal& animal);
    void haveChildren(HerdAnimal& male, HerdAnimal& female);
    void grow(HerdAnimal& child, float seconds);
    void endMothers();

    bool canFight(const HerdAnimal& animal) const;
    bool goToRival(HerdAnimal& male);
    void fight(HerdAnimal& male, HerdAnimal& rival, float seconds);
    void endFight(HerdAnimal& a, HerdAnimal& b);

    HerdParameters p_;
    HerdNature nature_;
    Territories homes_;
    std::vector<HerdAnimal> animals_, born_;
    int nextId_ = 1;
};
