#include "creatures/Gorillas.hpp"

using State = GorillaState;

namespace {
constexpr size_t kRememberedFootprints = 80;
constexpr float kLostDistance = 20;  // a male waits for the female that follows him
constexpr double kAlmostStarved = 60;  // seconds: food comes before a partner
constexpr float kReachTree = 1.6f, kReachMate = 2.2f;  // meters
}  // namespace

Gorillas::Gorillas(const Parameters& p, const World& world)
    : Walkers(p, world, uint64_t(p.terrain.seed) * 1000u + 6), p_(p.gorillas) {
    for (int i = 0; i < p_.initial_males; ++i) gorillas_.push_back(create(Sex::Male, randomPlace()));
    for (int i = 0; i < p_.initial_females; ++i) gorillas_.push_back(create(Sex::Female, randomPlace()));
}

Gorilla Gorillas::create(Sex sex, Vec2 position) {
    Gorilla g;
    g.id = nextId_++;
    g.sex = sex;
    g.state = firstState(sex);
    g.hungerLeft = hungerDelay(sex);
    g.position = onGround(position, 1);
    g.anchor = position;
    g.yaw = random_.range(0, 2 * kPi);
    g.previous = {g.position, g.yaw, 0, 0};
    return g;
}

const Gorilla* Gorillas::find(int id) const {
    for (const Gorilla& g : gorillas_)
        if (g.id == id) return &g;
    return nullptr;
}
Gorilla* Gorillas::find(int id) { return const_cast<Gorilla*>(std::as_const(*this).find(id)); }

size_t Gorillas::count() const {
    return size_t(std::count_if(gorillas_.begin(), gorillas_.end(), [](const Gorilla& g) { return g.isAlive(); }));
}

std::vector<Population> Gorillas::population() const {
    size_t males = 0, females = 0, children = 0;
    for (const Gorilla& g : gorillas_)
        if (g.isAlive()) ++(!g.isAdult() ? children : g.sex == Sex::Male ? males : females);
    return {{"Male gorillas", males}, {"Female gorillas", females}, {"Gorilla children", children}};
}

float Gorillas::scale(const Gorilla& g) const {
    const float adult = g.sex == Sex::Male ? 1.0f : 0.8f;
    return adult * (1 - 0.6f * float(std::min(1.0, g.growthLeft / p_.growth_time)));
}

void Gorillas::addTo(CreatureGrid& grid) const {
    for (const Gorilla& g : gorillas_)
        if (g.isAlive())
            grid.add({Kind::Gorilla, g.position, (g.position - g.previous.position) * (1 / step_), g.id,
                      g.isAdult() && g.state != State::Fighting, g.state == State::Attacking ? g.prey : 0});
}

void Gorillas::update(float dt, const Frame& frame) {
    frame_ = &frame;
    // At a fixed pace, whatever the frame rate: the drawing fills the gaps.
    for (pending_ += dt; pending_ >= step_; pending_ -= step_) {
        time_ += step_;
        for (Gorilla& g : gorillas_) {
            g.previous = {g.position, g.yaw, g.walkPhase, g.gaze};
            live(g, step_);
        }
        endMothers();
        std::erase_if(gorillas_, [](const Gorilla& g) { return !g.isAlive() && g.timer <= 0; });
        gorillas_.insert(gorillas_.end(), born_.begin(), born_.end());
        born_.clear();
    }
    frame_ = nullptr;
}

void Gorillas::enterFirstState(Gorilla& g) {
    if (g.sex == Sex::Female) enter(g, g.follows ? State::Following : State::SearchingMale);
    else enter(g, g.carriesFruit && g.hasEaten ? State::SearchingFemale : State::SearchingFood);
}

State Gorillas::firstState(Sex sex) { return sex == Sex::Male ? State::SearchingFood : State::SearchingMale; }

double Gorillas::hungerDelay(Sex sex) const {
    return sex == Sex::Male ? p_.male_hunger_delay : p_.female_hunger_delay;
}

void Gorillas::getsFruit(Gorilla& adult) const {
    adult.hungerLeft = hungerDelay(adult.sex);
    ++adult.fruitsEaten;
}

// She finishes her meal, or her fight, before she dies.
bool Gorillas::hasEatenAll(const Gorilla& g) const {
    return g.sex == Sex::Female && g.fruitsEaten >= p_.female_max_fruits && g.state != State::Eating && g.state != State::BeingFed &&
           g.state != State::Attacking && g.state != State::Fighting;
}

void Gorillas::enter(Gorilla& g, State state, double duration) {
    g.state = state;
    restart(g, duration);
}

void Gorillas::live(Gorilla& g, float seconds) {
    g.walking = false;
    if (!g.isAlive()) {
        g.timer -= seconds;
    } else if (!g.isAdult()) {
        grow(g, seconds);
    } else {
        // The watchdog: only a meal resets it.
        g.hungerLeft -= seconds;
        if (g.hungerLeft <= 0) die(g, "Died of hunger");
        else if (g.state == State::Attacking || g.state == State::Fighting || isAttacked(g)) attack(g, seconds);
        else if (time_ >= g.standsStillUntil) liveAsAdult(g, seconds);
        // At once, before another gorilla brings her one more.
        if (g.isAlive() && hasEatenAll(g)) die(g, "Died after eating " + std::to_string(g.fruitsEaten) + " fruits");
        if (g.sex == Sex::Female) leaveFootprint(g);
        observe(g, scale(g));
    }
}

// ---- Adults

void Gorillas::liveAsAdult(Gorilla& g, float seconds) {
    const float size = scale(g);
    switch (g.state) {
        case State::SearchingFood: {
            if (waitsForCompanion(g)) break;
            const bool look = looks(g);
            if (look && goToMate(g)) break;
            if (look && (g.tree = findFruitTree(g, size)) >= 0) enter(g, State::GoingToFood);
            else explore(g, size, {true}, seconds);
            break;
        }

        case State::GoingToFood:
            if (waitsForCompanion(g) || (looks(g) && goToMate(g))) break;
            if (fruitsOf(g.tree) == 0) enterFirstState(g);
            else if (walk(g, size, flat(world_.forest.trees()[size_t(g.tree)].position), kReachTree, common_.walk_speed, seconds)) takeFruitAsAdult(g);
            else if (givesUp(g, treeKey(g.tree))) enterFirstState(g);
            break;

        case State::SearchingMale: {
            const bool look = looks(g);
            if (look && goToMate(g)) break;
            if (look && g.hungerLeft < p_.hungry_female && (g.tree = findFruitTree(g, size)) >= 0) enter(g, State::GoingToFood);
            else explore(g, size, {false}, seconds);
            break;
        }

        // Stays with a male that has no fruit for her yet.
        case State::Following: {
            const Gorilla* male = find(g.follows);
            if (!male || !hasCompanion(*male)) {
                g.follows = 0;
                enter(g, State::SearchingMale);
            } else if (looks(g) && g.hungerLeft < p_.hungry_female && (g.tree = findFruitTree(g, size)) >= 0) {
                enter(g, State::GoingToFood);
            } else {
                const float speed = length(male->position - g.position) > 6 ? common_.hurry_speed : common_.walk_speed;
                walk(g, size, flat(male->position), 3, speed, seconds);
                if (givesUp(g, creatureKey(Kind::Gorilla, male->id))) {
                    g.follows = 0;
                    enter(g, State::SearchingMale);
                }
            }
            break;
        }

        case State::GoingToMale: {
            Gorilla* male = find(g.partner);
            // He may have seen her too. Otherwise he stops when she is close.
            const bool comesToHer = male && male->state == State::GoingToFemale && male->partner == g.id;
            if (!male || !(comesToHer || isFreeMale(*male))) {
                enter(g, State::SearchingMale);
                break;
            }
            if (!comesToHer && length(male->position - g.position) < 15) male->standsStillUntil = time_ + step_ * 2;
            if (walk(g, size, flat(male->position), kReachMate, common_.walk_speed, seconds)) {
                male->yaw = g.yaw + kPi;
                meet(*male, g);
            } else if (givesUp(g, creatureKey(Kind::Gorilla, male->id))) {
                enter(g, State::SearchingMale);
            }
            break;
        }

        default:
            if (g.sex == Sex::Male) {
                liveAsMale(g, seconds);
            } else if (g.state == State::Eating) {
                g.timer -= seconds;
                if (g.timer <= 0) enterFirstState(g);
            }
            break;
    }
}

void Gorillas::liveAsMale(Gorilla& male, float seconds) {
    male.timer -= seconds;
    Gorilla* female = find(male.partner);
    switch (male.state) {
        case State::Eating:
            if (male.timer > 0) break;
            male.hasEaten = true;
            if (male.carriesFruit) enter(male, State::SearchingFemale);
            else takeFruitAsAdult(male);
            break;

        case State::PickingFruit:
            if (male.timer <= 0) enter(male, State::SearchingFemale);
            break;

        case State::SearchingFemale:
            if (hasCompanion(male)) {  // he has the fruit that she waits for
                enter(male, State::GoingToFemale);
            } else if (male.hungerLeft < p_.hungry_male) {
                male.hasEaten = false;
                enter(male, State::SearchingFood);
            } else if (!looks(male) || !goToMate(male)) {
                explore(male, scale(male), {false}, seconds);
            }
            break;

        case State::GoingToFemale:
            if (!female || !(isAvailable(*female) || hasCompanion(male))) {
                enterFirstState(male);
                break;
            }
            // She stops when he is close, otherwise he could never catch up with her.
            if (length(male.position - female->position) < 15) female->standsStillUntil = time_ + step_ * 2;
            if (walk(male, scale(male), flat(female->position), kReachMate, common_.walk_speed, seconds)) {
                meet(male, *female);
            } else if (givesUp(male, creatureKey(Kind::Gorilla, female->id))) {
                female->follows = 0;
                enterFirstState(male);
            }
            break;

        case State::Feeding:
            if (male.timer > 0) break;
            enter(male, State::Mating, p_.mating_time);
            if (female) female->state = State::Mating;
            break;

        case State::Mating:
            if (male.timer > 0) break;
            if (female) makeChildren(male, *female);
            else enter(male, State::SearchingFood);
            break;

        default: break;
    }
}

int Gorillas::fruitsOf(int tree) const {
    const Tree& t = world_.forest.trees()[size_t(tree)];
    return t.standing ? t.ripeFruits() : 0;
}

bool Gorillas::takeFruit(Gorilla& g) {
    if (!frame_->actions.takeFruit(world_.forest, g.tree)) return false;
    g.fruitColor = world_.forest.trees()[size_t(g.tree)].fruitColor;
    return true;
}

// The first fruit is eaten. A male then takes a second one for a female, which may come from
// another tree.
void Gorillas::takeFruitAsAdult(Gorilla& g) {
    if (!takeFruit(g)) {
        enterFirstState(g);
    } else if (!g.hasEaten) {
        getsFruit(g);
        enter(g, State::Eating, p_.eat_time);
    } else {
        g.carriesFruit = true;
        enter(g, State::PickingFruit, p_.pick_time);
    }
}

// He gives her his fruit. If he has none, she comes with him to find one.
void Gorillas::meet(Gorilla& male, Gorilla& female) {
    male.partner = female.id;
    if (male.carriesFruit) {
        feed(male, female);
        return;
    }
    female.follows = male.id;
    enter(female, State::Following);
    if (male.state != State::GoingToFood) enter(male, State::SearchingFood);
}

void Gorillas::feed(Gorilla& male, Gorilla& female) {
    female.follows = 0;
    male.carriesFruit = false;
    enter(male, State::Feeding, p_.eat_time);
    enter(female, State::BeingFed);
    getsFruit(female);
    female.yaw = male.yaw + kPi;  // face to face
}

void Gorillas::makeChildren(Gorilla& male, Gorilla& female) {
    const int count = random_.integer(p_.min_children, p_.max_children);
    for (int i = 0; i < count; ++i) {
        Gorilla child = create(random_.integer(0, 1) ? Sex::Male : Sex::Female, randomPoint(flat(female.position), 1, 3));
        child.state = State::GrowingUp;
        child.growthLeft = p_.growth_time;
        child.mother = female.id;
        born_.push_back(std::move(child));
    }
    enter(female, State::SearchingMale);
    die(male, "Died after having " + std::to_string(count) + (count == 1 ? " child" : " children"));
}

void Gorillas::die(Gorilla& g, const std::string& cause) {
    leaveMate(g);
    enter(g, State::Dead, p_.body_time);
    g.causeOfDeath = cause;
    g.carriesFruit = false;
    g.partner = 0;
}

// When one of two gorillas that are together dies or fights, the other one must not wait.
void Gorillas::leaveMate(Gorilla& g) {
    const auto isTogether = [](const Gorilla& o) {
        return o.state == State::Feeding || o.state == State::BeingFed || o.state == State::Mating;
    };
    if (!isTogether(g)) return;
    for (Gorilla& mate : gorillas_)
        if (isTogether(mate) && (g.sex == Sex::Male ? mate.id == g.partner : mate.partner == g.id)) enterFirstState(mate);
}

// ---- Humans

// True if it has just seen a human that comes to attack it. It leaves the others alone.
bool Gorillas::isAttacked(Gorilla& g) {
    const bool isBusy = g.state != State::SearchingFood && g.state != State::GoingToFood && g.state != State::SearchingFemale &&
                        g.state != State::GoingToFemale && g.state != State::SearchingMale && g.state != State::GoingToMale && g.state != State::Following;
    if (isBusy || time_ < g.nextHumanLook) return false;
    g.nextHumanLook = time_ + 0.2;
    int found = 0;
    float nearest = p_.attack_distance;
    frame_->creatures.visitNear(g.position, nearest, [&](const Sighting& other) {
        if (other.kind != Kind::Human || other.prey != g.id || !other.canBeAttacked || isIgnored(g, creatureKey(Kind::Human, other.id))) return;
        const float distance = length(other.position - g.position);
        if (distance >= nearest || !sees(g, scale(g), other.position + Vec3{0, 1.2f, 0})) return;
        nearest = distance;
        found = other.id;
    });
    if (found == 0) return false;
    enter(g, State::Attacking);
    g.prey = found;
    return true;
}

void Gorillas::attack(Gorilla& g, float seconds) {
    const Sighting* human = frame_->creatures.find(Kind::Human, g.prey);
    if (g.state == State::Fighting) {  // Fights decides who wins
        if (human) g.yaw = std::atan2(human->position.x - g.position.x, human->position.z - g.position.z);
        g.walking = true;
        g.walkPhase += 14 * seconds;
        return;
    }
    if (!human || !human->canBeAttacked || length(human->position - g.position) > p_.give_up_distance) giveUpAttack(g);
    else if (walk(g, scale(g), flat(human->position), 2.2f, common_.hurry_speed, seconds)) frame_->actions.attack(Kind::Gorilla, g.id, g.prey);
    else if (givesUp(g, creatureKey(Kind::Human, g.prey))) giveUpAttack(g);
}

void Gorillas::giveUpAttack(Gorilla& g) {
    g.prey = 0;
    enterFirstState(g);
}

bool Gorillas::canFight(int id) const {
    const Gorilla* g = find(id);
    return g && g->isAlive() && g->isAdult() && g->state != State::Fighting;
}
bool Gorillas::isAlive(int id) const {
    const Gorilla* g = find(id);
    return g && g->isAlive();
}
void Gorillas::startFighting(int id, int human) {
    Gorilla& g = *find(id);
    leaveMate(g);
    enter(g, State::Fighting);
    g.prey = human;
}
void Gorillas::stopFighting(int id) {
    if (Gorilla* g = find(id); g && g->isAlive()) giveUpAttack(*g);
}
void Gorillas::kill(int id, const std::string& cause) {
    if (Gorilla* g = find(id); g && g->isAlive()) die(*g, cause);
}

// Not with a male yet, or only following one.
bool Gorillas::isFreeFemale(const Gorilla& g) const {
    return g.sex == Sex::Female && g.isAdult() &&
           (g.state == State::SearchingMale || g.state == State::GoingToMale || g.state == State::GoingToFood ||
            g.state == State::Eating || g.state == State::Following);
}
bool Gorillas::isFreeMale(const Gorilla& g) const {
    return g.sex == Sex::Male && g.isAdult() && !hasCompanion(g) &&
           (g.state == State::SearchingFemale || g.state == State::SearchingFood || g.state == State::GoingToFood);
}

bool Gorillas::hasCompanion(const Gorilla& male) const {
    const Gorilla* female = male.sex == Sex::Male && male.isAlive() && male.partner ? find(male.partner) : nullptr;
    return female && female->isAlive() && female->follows == male.id;
}
bool Gorillas::waitsForCompanion(const Gorilla& male) const {
    return hasCompanion(male) && length(find(male.partner)->position - male.position) > kLostDistance;
}

// A partner that it sees comes before anything else, unless it is about to die of hunger.
bool Gorillas::goToMate(Gorilla& g) {
    if (g.hungerLeft < kAlmostStarved || g.follows || hasCompanion(g)) return false;
    const int mate = findMate(g);
    if (!mate) return false;
    g.partner = mate;
    enter(g, g.sex == Sex::Male ? State::GoingToFemale : State::GoingToMale);
    return true;
}

int Gorillas::findMate(const Gorilla& g) const {
    int found = 0;
    float nearest = common_.view_distance;
    for (const Gorilla& other : gorillas_) {
        const bool wanted = g.sex == Sex::Male ? isAvailable(other) : isFreeMale(other);
        if (!wanted || isIgnored(g, creatureKey(Kind::Gorilla, other.id))) continue;
        const float distance = length(flat(other.position) - flat(g.position));
        if (distance >= nearest || !sees(g, scale(g), other.position + Vec3{0, 1.2f, 0})) continue;
        nearest = distance;
        found = other.id;
    }
    return found;
}

// ---- Children

void Gorillas::grow(Gorilla& child, float seconds) {
    child.growthLeft -= seconds;
    Gorilla* mother = find(child.mother);
    if (mother && mother->isAlive()) child.anchor = flat(mother->position);
    if (!child.isAdult()) {
        liveAsChild(child, seconds);
        return;
    }
    child.growthLeft = 0;
    if (mother) (child.sex == Sex::Male ? mother->raisedSon : mother->raisedDaughter) = true;
    child.mother = 0;
    child.carriesFruit = false;
    child.hungerLeft = hungerDelay(child.sex);
    enter(child, firstState(child.sex));
}

// Children born together become adults in the same step. If there are a male and a female among
// them, their mother dies at once, whatever she is doing.
void Gorillas::endMothers() {
    for (Gorilla& g : gorillas_) {
        if (g.raisedSon && g.raisedDaughter && g.isAlive()) die(g, "Died after raising a son and a daughter");
        g.raisedSon = g.raisedDaughter = false;
    }
}

void Gorillas::liveAsChild(Gorilla& child, float seconds) {
    const float size = scale(child);
    Gorilla* mother = find(child.mother);
    if (mother && !mother->isAlive()) mother = nullptr;
    switch (child.state) {
        case State::GrowingUp: {
            const bool wants = time_ >= child.nextMeal || wantsFruit(mother);
            const int tree = wants && looks(child) ? findFruitTree(child, size) : -1;
            if (tree >= 0 && length(flat(world_.forest.trees()[size_t(tree)].position) - child.anchor) < p_.child_range) {
                child.tree = tree;
                enter(child, State::GoingToFood);
            } else if (!mother) {
                stroll(child, size, child.anchor, 5, seconds);
            } else if (follow(child, *mother, 2.5f + float(child.id % 3), seconds) && wants) {
                // Not all at the same distance, so that brothers and sisters are not at the
                // same place. Looks around while she stands.
                child.yaw += radians(common_.scan_speed) * seconds;
            }
            break;
        }

        case State::GoingToFood:
            if (fruitsOf(child.tree) == 0 || length(flat(child.position) - child.anchor) > p_.child_range * 1.5f)
                enter(child, State::GrowingUp);
            else if (walk(child, size, flat(world_.forest.trees()[size_t(child.tree)].position), kReachTree, common_.hurry_speed, seconds))
                takeFruitAsChild(child);
            else if (givesUp(child, treeKey(child.tree)))
                enter(child, State::GrowingUp);
            break;

        case State::Eating:
            child.timer -= seconds;
            // The next fruit of the same tree is for the mother.
            if (child.timer <= 0) enter(child, wantsFruit(mother) ? State::GoingToFood : State::GrowingUp);
            break;

        case State::PickingFruit:
            child.timer -= seconds;
            if (child.timer <= 0) enter(child, State::BringingFruit);
            break;

        case State::BringingFruit: {
            if (!mother) {
                child.carriesFruit = false;
                eatAsChild(child);
                break;
            }
            const bool takes = mother->state == State::GoingToFood || mother->state == State::SearchingMale ||
                               mother->state == State::Following;
            if (takes && length(child.position - mother->position) < 10) mother->standsStillUntil = time_ + step_ * 2;
            if (!follow(child, *mother, 1.8f, seconds) || !takes) break;
            child.carriesFruit = false;
            getsFruit(*mother);
            enter(*mother, State::Eating, p_.eat_time);
            enter(child, State::GrowingUp);
            break;
        }

        default: break;
    }
}

bool Gorillas::wantsFruit(const Gorilla* mother) const {
    return mother && mother->hungerLeft < p_.mother_wants_fruit;
}

void Gorillas::takeFruitAsChild(Gorilla& child) {
    if (!takeFruit(child)) {
        enter(child, State::GrowingUp);
    } else if (time_ >= child.nextMeal) {
        eatAsChild(child);
    } else {
        child.carriesFruit = true;
        enter(child, State::PickingFruit, p_.pick_time);
    }
}

void Gorillas::eatAsChild(Gorilla& child) {
    child.nextMeal = time_ + p_.child_meal_delay;
    enter(child, State::Eating, p_.eat_time);
}

void Gorillas::leaveFootprint(Gorilla& female) const {
    const Vec2 position = flat(female.position);
    if (!female.footprints.empty() && length(female.footprints.back() - position) < 2) return;
    female.footprints.push_back(position);
    if (female.footprints.size() > kRememberedFootprints) female.footprints.erase(female.footprints.begin());
}

// Goes to the mother, or along her footprints if it cannot reach her in a straight line. At her
// speed when it is near, faster when it is left behind. True when it is next to her.
bool Gorillas::follow(Gorilla& child, const Gorilla& mother, float distance, float seconds) {
    const float speed = length(child.position - mother.position) > distance + 2 ? common_.hurry_speed : common_.walk_speed;
    const Vec2 position = flat(child.position), goal = flat(mother.position);
    if (length(goal - position) <= distance) return true;

    if (time_ >= child.nextTrailCheck || (child.waypoint && length(position - *child.waypoint) < 0.3f)) {
        child.nextTrailCheck = time_ + 0.5;
        child.waypoint.reset();
        if (!world_.paths.isLineWalkable(position, goal)) {
            const auto& steps = mother.footprints;
            int step = int(steps.size()) - 1;
            while (step >= 0 && !world_.paths.isLineWalkable(position, steps[size_t(step)])) --step;
            // Already on the best one: the next one is where she went from here.
            if (step >= 0 && step + 1 < int(steps.size()) && length(position - steps[size_t(step)]) < 0.3f) ++step;
            if (step >= 0) child.waypoint = steps[size_t(step)];
        }
    }
    if (!child.waypoint) return walk(child, scale(child), goal, distance, speed, seconds);
    const Vec2 waypoint = *child.waypoint;
    walk(child, scale(child), waypoint, 0.2f, speed, seconds);
    return false;
}

// ---- For the player

int Gorillas::pick(Vec3 origin, Vec3 direction, float& distance) const {
    int found = -1;
    for (const Gorilla& g : gorillas_)
        if (isAimedAt(g.position, scale(g), origin, direction, distance)) found = g.id;
    return found;
}

std::optional<Vec3> Gorillas::positionOf(int id) const {
    const Gorilla* g = find(id);
    if (!g) return std::nullopt;
    return middle(*g, g->pose(drawPart()).position);
}

std::optional<Sight> Gorillas::sightOf(int id) const {
    const Gorilla* g = find(id);
    if (!g || !g->isAlive()) return std::nullopt;
    return sight(*g, scale(*g));
}

std::optional<Description> Gorillas::describe(int id) const {
    const Gorilla* g = find(id);
    if (!g) return std::nullopt;
    const bool male = g->sex == Sex::Male, looking = g->isLookingAround();
    Description d;
    d.title = std::string(g->isAdult() ? (male ? "Male" : "Female") : (male ? "Young male" : "Young female")) +
              " gorilla " + std::to_string(g->id);
    switch (g->state) {
        case State::SearchingFood: d.state = looking ? "Looking around for food" : "Looking for food"; break;
        case State::GoingToFood: d.state = "Going to a fruit tree"; break;
        case State::Eating: case State::BeingFed: d.state = "Eating a fruit"; break;
        case State::PickingFruit: d.state = g->isAdult() ? "Picking a fruit for a female" : "Picking a fruit for its mother"; break;
        case State::SearchingFemale: d.state = looking ? "Looking around for a female" : "Looking for a female"; break;
        case State::GoingToFemale: d.state = "Going to a female"; break;
        case State::Feeding: d.state = "Feeding a female"; break;
        case State::SearchingMale: d.state = looking ? "Looking around for a male" : "Looking for a male"; break;
        case State::GoingToMale: d.state = "Going to a male"; break;
        case State::Following: d.state = "With a male that looks for a fruit"; break;
        case State::BringingFruit: d.state = "Bringing a fruit to its mother"; break;
        case State::Mating: d.state = "Making children"; break;
        case State::Attacking: d.state = "Attacking a human"; break;
        case State::Fighting: d.state = "Fighting"; break;
        case State::GrowingUp: {
            const Gorilla* mother = find(g->mother);
            d.state = mother && mother->isAlive() ? "Following its mother" : "Growing up without its mother";
            break;
        }
        case State::Dead: d.state = g->causeOfDeath; return d;
    }
    if (g->isAdult()) d.rows.push_back({"Dies of hunger in", clockText(g->hungerLeft)});
    else d.rows.push_back({"Adult in", clockText(g->growthLeft)});
    if (g->isAdult() && !male) d.rows.push_back({"Fruits eaten", std::to_string(g->fruitsEaten) + " / " + std::to_string(p_.female_max_fruits)});
    if (g->isAdult() && male) d.rows.push_back({"Has eaten", g->hasEaten ? "Yes" : "No"});
    if (!g->isAdult() || male) d.rows.push_back({"Carries a fruit", g->carriesFruit ? "Yes" : "No"});
    return d;
}
