#pragma once
#include "creatures/Walkers.hpp"

enum class GorillaState {
    // Both
    SearchingFood, GoingToFood, Eating, Mating, GrowingUp, Attacking, Fighting, Dead,
    // Male. A child picks fruits too, for its mother.
    PickingFruit, SearchingFemale, GoingToFemale, Feeding,
    // Female
    SearchingMale, GoingToMale, Following, BeingFed,
    // Child: follows its mother when it is only growing up
    BringingFruit
};

struct Gorilla : Walker {
    GorillaState state = GorillaState::SearchingFood;
    bool hasEaten = false;      // male: his own fruit
    bool carriesFruit = false;  // male: for a female; child: for its mother
    Vec3 fruitColor;
    double hungerLeft = 0;      // adult: seconds before it dies of hunger
    int fruitsEaten = 0;        // since it is an adult
    double growthLeft = 0;      // child: seconds before it is an adult
    std::string causeOfDeath;

    bool isAdult() const { return growthLeft <= 0; }
    bool isAlive() const { return state != GorillaState::Dead; }

    // Internal state of the behaviour.
    int partner = 0, mother = 0;  // ids, 0 for none
    int follows = 0;              // female: the male that looks for a fruit for her
    int prey = 0;                 // human that it attacks or fights
    double nextHumanLook = 0;
    bool raisedSon = false, raisedDaughter = false;  // that became adults in this step
    double nextMeal = 0, nextTrailCheck = 0;  // child
    std::vector<Vec2> footprints;             // female, the last one is the most recent
};

// Life of the gorillas. A male finds a fruit tree, eats a fruit, takes another one to a female,
// makes children with her, then dies. A male and a female that see each other always join; if he
// has no fruit yet, she comes with him until he finds one. A female looks for a male, eats at
// the fruit trees that she sees on her way when she is hungry. She dies at the moment when her
// children become adults if there are a male and a female among those born together; otherwise
// she lives on. The children follow her, eat fruits and bring her some. Adults die of hunger if they
// do not eat in time, and an adult female dies after her last fruit (female_max_fruits). They never attack a human first: an adult only goes for one that it sees
// coming to attack it, unless it is busy with a meal or with another gorilla. See Fights for
// what follows.
class Gorillas : public Walkers, public Prey {
public:
    Gorillas(const Parameters& parameters, const World& world);
    void apply(const Parameters& parameters) { applyCommon(parameters), p_ = parameters.gorillas; }

    // Living gorillas, and the bodies that have not disappeared yet.
    const std::vector<Gorilla>& gorillas() const { return gorillas_; }
    float scale(const Gorilla& gorilla) const;  // 1 for an adult male

    std::string name() const override { return "Gorillas"; }
    size_t count() const override;
    std::vector<Population> population() const override;
    void update(float dt, const Frame& frame) override;
    void addTo(CreatureGrid& grid) const override;
    size_t groupCount() const override { return gorillas_.size(); }
    Vec3 groupPosition(size_t group) const override { return middle(gorillas_[group], gorillas_[group].position); }
    int groupId(size_t group) const override { return gorillas_[group].id; }
    int pick(Vec3 origin, Vec3 direction, float& distance) const override;
    std::optional<Vec3> positionOf(int id) const override;
    std::optional<Description> describe(int id) const override;
    std::optional<Sight> sightOf(int id) const override;

    // For Fights.
    bool canFight(int id) const override;
    bool isAlive(int id) const override;
    void startFighting(int id, int human) override;
    void stopFighting(int id) override;  // goes back to what it did before
    void kill(int id, const std::string& cause) override;

private:
    Vec3 middle(const Gorilla& g, Vec3 feet) const { return feet + Vec3{0, 1.1f * scale(g), 0}; }
    Gorilla create(Sex sex, Vec2 position);
    Gorilla* find(int id);
    const Gorilla* find(int id) const;

    void live(Gorilla& gorilla, float seconds);
    void liveAsAdult(Gorilla& gorilla, float seconds);
    void liveAsMale(Gorilla& male, float seconds);
    void grow(Gorilla& child, float seconds);
    void endMothers();
    void liveAsChild(Gorilla& child, float seconds);

    static void enter(Gorilla& gorilla, GorillaState state, double duration = 0);
    static GorillaState firstState(Sex sex);
    double hungerDelay(Sex sex) const;
    void getsFruit(Gorilla& adult) const;  // to eat
    bool hasEatenAll(const Gorilla& g) const;
    static void enterFirstState(Gorilla& gorilla);
    bool isFreeFemale(const Gorilla& gorilla) const;
    bool isFreeMale(const Gorilla& gorilla) const;
    bool isAvailable(const Gorilla& g) const { return isFreeFemale(g) && !g.follows; }  // for any male
    bool hasCompanion(const Gorilla& male) const;  // a female that follows him
    bool waitsForCompanion(const Gorilla& male) const;
    bool goToMate(Gorilla& gorilla);  // that it sees
    void meet(Gorilla& male, Gorilla& female);
    bool wantsFruit(const Gorilla* mother) const;

    int fruitsOf(int tree) const;
    bool takeFruit(Gorilla& gorilla);  // from gorilla.tree
    void takeFruitAsAdult(Gorilla& gorilla);
    void takeFruitAsChild(Gorilla& child);
    void eatAsChild(Gorilla& child);
    void feed(Gorilla& male, Gorilla& female);
    void makeChildren(Gorilla& male, Gorilla& female);
    void die(Gorilla& gorilla, const std::string& cause);
    void leaveMate(Gorilla& gorilla);

    bool isAttacked(Gorilla& gorilla);
    void attack(Gorilla& gorilla, float seconds);
    void giveUpAttack(Gorilla& gorilla);

    void leaveFootprint(Gorilla& female) const;
    bool follow(Gorilla& child, const Gorilla& mother, float distance, float seconds);
    int findMate(const Gorilla& gorilla) const;  // id, or 0

    GorillaParameters p_;
    std::vector<Gorilla> gorillas_, born_;
    int nextId_ = 1;
    const Frame* frame_ = nullptr;  // during update()
};
