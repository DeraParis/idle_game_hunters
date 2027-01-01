#pragma once
#include "creatures/Names.hpp"
#include "creatures/Walkers.hpp"

enum class HumanState {
    // Alone
    SearchingFemale, GoingToFemale, WaitingForMale, LeavingFamily,
    // Couple: the male leads, the female follows
    Hunting, GoingToPrey, Following,
    // Child: follows its mother
    GrowingUp,
    // All
    AvoidingGorilla, Fighting, SearchingFood, GoingToFood, Eating,
    GoingToTree, CuttingTree, CarryingWood, GoingToHouse, Resting, Dead
};

struct Human : Walker {
    std::string firstName, familyName;  // the children have the family name of their mother
    HumanState state = HumanState::GrowingUp;
    double growthLeft = 0;  // child: seconds before it is an adult
    double lifeLeft = 0;    // adult: seconds before it dies; each fruit adds some
    int fruitsEaten = 0;
    double awakeTime = 0;
    int partner = 0;        // the other member of the couple, 0 for none
    int mother = 0;         // 0 for the first humans
    int house = 0;          // that it builds or goes to
    std::string causeOfDeath;

    bool isAdult() const { return growthLeft <= 0; }
    bool isAlive() const { return state != HumanState::Dead; }
    bool isInHouse() const { return state == HumanState::Resting; }  // the gorillas cannot come
    bool canFight() const { return isAlive() && !isInHouse() && state != HumanState::Fighting; }
    // The gorillas do not go for the children, but these fight next to their mother.
    bool canBeAttacked() const { return canFight() && isAdult(); }

    // Internal state of the behaviour.
    bool leavesFamily = false;  // young woman still near the place where she grew up
    bool raisedSon = false, raisedDaughter = false;  // that became adults in this step
    int target = 0;             // female that a male goes to
    int prey = 0;               // that it hunts, avoids or fights
    Kind preyKind = Kind::Gorilla;
    double nextHouseSearch = 0, nextDangerLook = 0;
    std::unordered_map<int, double> lastTalks;  // male: when he told another one where he has been
};

// Life of the human hunters. Their life is short, but each fruit makes it longer. A male searches
// for a female, who waits near the fruit trees. Then they stay together and the male leads. The groups,
// which are the couples and the mothers with children, hunt the adult gorillas, goats and rabbits that
// they see, if the parameters allow it (hunt_gorillas, hunt_goats, hunt_rabbits). Only the couples build houses, with the trees that they cut, and have
// children there; the male then dies. The children follow their mother, and leave her when
// they are adults. She dies at that moment if there are a male and a female among them,
// otherwise she can find another male. A woman also dies after her last fruit (female_max_fruits). A human alone that is tired rests in a house that is already built. An empty
// house becomes a ruin, that a couple repairs rather than build a new house.
// Humans alone avoid the gorillas; the groups that do not hunt them ignore them. In a group they all
// fight. The children grow up at once if they kill a gorilla, then leave to find a partner. A goat or
// a rabbit never harms them, but it may escape. Two males that meet tell each other where they have searched.
// A mother and her son are never a couple. A brother and a sister are one only when few humans are
// left, and if they see nobody else.
class Humans : public Walkers {
public:
    Humans(const Parameters& parameters, const World& world);
    void apply(const Parameters& parameters) { applyCommon(parameters), p_ = parameters.humans; }

    // Living humans, and the bodies that have not disappeared yet.
    const std::vector<Human>& humans() const { return humans_; }
    float scale(const Human& human) const;  // 1 for a man

    std::string name() const override { return "Humans"; }
    size_t count() const override;
    std::vector<Population> population() const override;
    void update(float dt, const Frame& frame) override;
    void addTo(CreatureGrid& grid) const override;
    size_t groupCount() const override { return humans_.size(); }
    Vec3 groupPosition(size_t group) const override { return middle(humans_[group], humans_[group].position); }
    int groupId(size_t group) const override { return humans_[group].id; }
    int pick(Vec3 origin, Vec3 direction, float& distance) const override;
    std::optional<Vec3> positionOf(int id) const override;
    std::optional<Description> describe(int id) const override;
    std::optional<Sight> sightOf(int id) const override;
    std::optional<Description> describeHouse(int id) const;

    // For Fights.
    bool canBeAttacked(int id) const;
    bool isAlive(int id) const;
    // The partner and the children help if they are near. Returns the fighters.
    std::vector<int> startFighting(int id, Kind kind, int prey);
    void win(const std::vector<int>& fighters);   // against a gorilla: makes adults of the children of the group
    void lose(const std::vector<int>& fighters);  // against a gorilla
    void stopFighting(const std::vector<int>& fighters);

private:
    struct Site : House {
        int owner = 0;
        double emptyTime = 0;  // since somebody was inside
    };

    Vec3 middle(const Human& h, Vec3 feet) const { return feet + Vec3{0, 1.1f * scale(h), 0}; }
    Human create(Sex sex, Vec2 position, int mother = 0);
    Vec2 startPlace();
    const Human* find(int id) const;
    Human* find(int id);
    Human* partnerOf(const Human& h) { return find(h.partner); }

    void live(Human& human, float seconds);
    void liveAsFollower(Human& female, Human& male, float seconds);
    void liveAsLeader(Human& human, float seconds);
    void liveAsBuilder(Human& human, float seconds);
    bool findSomethingToDo(Human& human);
    void search(Human& human, float seconds);

    double life(const Human& human) const;  // of the weakest of the couple
    HumanState firstState(const Human& human) const;
    void enter(Human& human, HumanState state, double duration = 0) const;
    void enterFirstState(Human& human) const { enter(human, firstState(human)); }
    bool isTired(const Human& human) const { return human.awakeTime > p_.tired_after; }
    bool needsHouse(const Human& human) const { return isTired(human) || human.partner; }

    bool goToFemale(Human& human);  // that he sees
    bool goToFood(Human& human);
    void takeFruit(Human& human, int tree);

    bool isAvailable(const Human& human) const;  // a female alone that a male can approach
    // The nearest one outside the family, else a brother or a sister when few humans are left.
    Human* nearestPartner(const Human& from, const std::function<bool(const Human&)>& condition);
    Human* nearestHuman(const Human& from, const std::function<bool(const Human&)>& condition);
    bool hunts(Kind kind) const;
    bool isGroup(const Human& human);  // a couple, or a mother with children
    const Sighting* nearestPrey(const Human& human, const std::function<bool(Kind)>& accepts) const;
    const Sighting* prey(const Human& human) const;  // null if it cannot be hunted any more
    void takePrey(Human& human, const Sighting& prey, HumanState state) const;
    void callMale(Human& female);
    void talkToMale(Human& male);
    void becomeCouple(Human& male, Human& female) const;
    void die(Human& human, const std::string& cause);

    void haveChildren(Human& male, Human& female);
    void grow(Human& child, float seconds);
    void growUp(Human& child);
    void endMothers();
    std::vector<Human*> childrenWith(const Human& mother);

    bool meetsPrey(Human& human);
    void avoid(Human& human, float seconds);
    Vec2 refuge(const Human& human);
    void fight(Human& human, float seconds);

    Site* site(int id);
    const Site* site(int id) const { return const_cast<Humans*>(this)->site(id); }
    bool isFree(const Site& house, const Human& human) const;
    bool goToHouse(Human& human);
    void goToTree(Human& human, const Site& house);
    std::optional<Vec2> findSite(Vec2 position);
    bool isFlat(Vec2 place) const;
    void age(Site& house, float seconds);

    void giveName(Human& human);

    HumanParameters p_;
    Names names_;
    bool areFew_ = false;  // at the start of the step
    std::vector<Human> humans_, born_;
    std::vector<Site> houses_;
    bool housesChanged_ = false;
    int nextId_ = 1;
    const Frame* frame_ = nullptr;  // during update()
};
