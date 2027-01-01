#include "creatures/Humans.hpp"

#include <limits>
#include <tuple>

using State = HumanState;

namespace {
// From the middle of a house to the place where the humans go in.
constexpr float kDoorDistance = kHouseRadius + 0.7f;

float towards(Vec3 from, Vec3 to) { return std::atan2(to.x - from.x, to.z - from.z); }

bool areMotherAndChild(const Human& a, const Human& b) { return a.mother == b.id || b.mother == a.id; }
bool areSiblings(const Human& a, const Human& b) { return a.mother != 0 && a.mother == b.mother; }
bool isFollower(const Human& h) { return h.sex == Sex::Female && h.partner != 0; }
}  // namespace

Humans::Humans(const Parameters& p, const World& world)
    : Walkers(p, world, uint64_t(p.terrain.seed) * 1000u + 7), p_(p.humans), names_(uint64_t(p.terrain.seed) * 1000u + 9) {
    for (int i = 0; i < p_.initial_males; ++i) humans_.push_back(create(Sex::Male, startPlace()));
    for (int i = 0; i < p_.initial_females; ++i) humans_.push_back(create(Sex::Female, startPlace()));
}

Human Humans::create(Sex sex, Vec2 position, int mother) {
    Human h;
    h.id = nextId_++;
    h.sex = sex;
    h.mother = mother;
    h.growthLeft = mother ? p_.growth_time : 0;
    h.lifeLeft = p_.initial_life;
    h.position = onGround(position, 1);
    h.anchor = position;
    h.yaw = random_.range(0, 2 * kPi);
    h.previous = {h.position, h.yaw, 0, 0};
    enter(h, firstState(h));
    giveName(h);
    return h;
}

// Two humans of the island never have the same first name, and two families start with
// different names, as long as a few attempts are enough to find a free one.
void Humans::giveName(Human& h) {
    const auto isTaken = [&](std::string Human::*name, const std::string& value) {
        const auto has = [&](const Human& o) { return o.*name == value; };
        return std::any_of(humans_.begin(), humans_.end(), has) || std::any_of(born_.begin(), born_.end(), has);
    };
    for (int attempt = 0; attempt < 50; ++attempt)
        if (h.firstName = names_.first(h.sex == Sex::Male); !isTaken(&Human::firstName, h.firstName)) break;
    if (const Human* mother = find(h.mother)) {
        h.familyName = mother->familyName;
        return;
    }
    for (int attempt = 0; attempt < 50; ++attempt)
        if (h.familyName = names_.family(); !isTaken(&Human::familyName, h.familyName)) break;
}

// Near a fruit tree: the first seconds of life are not enough to cross a desert.
Vec2 Humans::startPlace() {
    for (int attempt = 0; attempt < 200; ++attempt) {
        const Vec2 place = randomPlace();
        const float reach = common_.view_distance / 2;
        bool hasFruit = false;
        world_.forest.visitNear(place.x, place.z, reach, [&](const Tree& t) {
            hasFruit = hasFruit || (t.standing && t.ripeFruits() > 0 && length(flat(t.position) - place) <= reach);
        });
        if (hasFruit) return place;
    }
    return randomPlace();
}

const Human* Humans::find(int id) const {
    for (const Human& h : humans_)
        if (h.id == id) return &h;
    return nullptr;
}
Human* Humans::find(int id) { return const_cast<Human*>(std::as_const(*this).find(id)); }

size_t Humans::count() const {
    return size_t(std::count_if(humans_.begin(), humans_.end(), [](const Human& h) { return h.isAlive(); }));
}

std::vector<Population> Humans::population() const {
    size_t men = 0, women = 0, children = 0;
    for (const Human& h : humans_)
        if (h.isAlive()) ++(!h.isAdult() ? children : h.sex == Sex::Male ? men : women);
    return {{"Men", men}, {"Women", women}, {"Human children", children}};
}

float Humans::scale(const Human& h) const {
    return (h.sex == Sex::Male ? 1.0f : 0.92f) * (1 - 0.6f * float(std::min(1.0, h.growthLeft / p_.growth_time)));
}

void Humans::addTo(CreatureGrid& grid) const {
    for (const Human& h : humans_)
        if (h.isAlive() && !h.isInHouse())
            grid.add({Kind::Human, h.position, (h.position - h.previous.position) * (1 / step_), h.id, h.canBeAttacked(),
                      h.state == State::GoingToPrey && h.preyKind == Kind::Gorilla ? h.prey : 0});
}

void Humans::update(float dt, const Frame& frame) {
    frame_ = &frame;
    for (pending_ += dt; pending_ >= step_; pending_ -= step_) {
        time_ += step_;
        areFew_ = int(count()) < p_.few_humans;
        for (Human& h : humans_) {
            h.previous = {h.position, h.yaw, h.walkPhase, h.gaze};
            live(h, step_);
        }
        endMothers();
        for (Site& house : houses_) age(house, step_);
        std::erase_if(humans_, [](const Human& h) { return !h.isAlive() && h.timer <= 0; });
        humans_.insert(humans_.end(), born_.begin(), born_.end());
        born_.clear();
    }
    if (housesChanged_) frame.actions.showHouses({houses_.begin(), houses_.end()});
    housesChanged_ = false;
    frame_ = nullptr;
}

State Humans::firstState(const Human& h) const {
    if (!h.isAdult()) return State::GrowingUp;
    if (h.sex == Sex::Male) return h.partner ? State::Hunting : State::SearchingFemale;
    if (h.partner) return State::Following;
    return h.leavesFamily ? State::LeavingFamily : State::WaitingForMale;
}

void Humans::enter(Human& h, State state, double duration) const {
    h.state = state;
    h.gaze = 0;
    h.avoidsOldGround = state == State::SearchingFemale;
    restart(h, duration);
    if (state == State::WaitingForMale) h.anchor = flat(h.position);
}

double Humans::life(const Human& h) const {
    const Human* partner = find(h.partner);
    return partner ? std::min(h.lifeLeft, partner->lifeLeft) : h.lifeLeft;
}

void Humans::live(Human& h, float seconds) {
    h.walking = false;
    if (!h.isAlive()) {
        h.timer -= seconds;
        return;
    }
    if (!h.isAdult()) {
        grow(h, seconds);
        return;
    }
    h.lifeLeft -= seconds;
    if (h.state != State::Resting) h.awakeTime += seconds;
    if (h.lifeLeft <= 0) {
        die(h, "Died because of a lack of fruits");
        return;
    }
    if (h.state == State::Hunting || h.state == State::LeavingFamily || (h.sex == Sex::Male && !h.partner)) rememberPlace(h);
    if (h.state != State::Resting && !isFollower(h)) observe(h, scale(h));
    if (h.leavesFamily && length(flat(h.position) - h.anchor) > p_.family_distance) h.leavesFamily = false;

    if (h.state == State::Fighting) {
        fight(h, seconds);
    } else if (time_ < h.standsStillUntil) {
        return;
    } else if (h.state == State::Eating) {
        h.timer -= seconds;
        if (h.timer > 0) return;
        h.lifeLeft += p_.life_per_fruit;
        if (++h.fruitsEaten >= p_.female_max_fruits && h.sex == Sex::Female) {
            die(h, "Died after eating " + std::to_string(h.fruitsEaten) + " fruits");
            return;
        }
        enter(h, isFollower(h) ? State::Following : State::GoingToFood);
    } else if (isFollower(h)) {
        liveAsFollower(h, *partnerOf(h), seconds);
    } else if (h.state == State::AvoidingGorilla) {
        avoid(h, seconds);
    } else if (!meetsPrey(h)) {
        liveAsLeader(h, seconds);
    }
}

// She stays near him, eats at the same tree and rests in the same house.
void Humans::liveAsFollower(Human& female, Human& male, float seconds) {
    const float size = scale(female);
    if (male.state == State::Resting) {
        female.house = male.house;
        if (female.state != State::Resting && walk(female, size, flat(male.position), 1, p_.run_speed, seconds))
            enter(female, State::Resting);
        return;
    }
    if (female.state == State::Resting) enter(female, State::Following);

    if ((male.state == State::GoingToFood || male.state == State::Eating) && female.lifeLeft < p_.satisfied) {
        const Tree& tree = world_.forest.trees()[size_t(male.tree)];
        if (length(flat(tree.position) - flat(male.position)) < 5 && tree.standing && tree.ripeFruits() > 0) {
            if (walk(female, size, flat(tree.position), 1.6f, common_.walk_speed, seconds)) takeFruit(female, male.tree);
            return;
        }
    }
    const bool isBehind = length(female.position - male.position) > 5;
    walk(female, size, flat(male.position), 2.5f, isBehind ? common_.hurry_speed : common_.walk_speed, seconds);
}

// The male of a couple, or a human alone.
void Humans::liveAsLeader(Human& h, float seconds) {
    // He waits for her.
    if (const Human* partner = partnerOf(h);
        partner && h.state != State::Resting && length(partner->position - h.position) > p_.lost_distance)
        return;

    // A man alone that sees a free woman goes to her, even if he was on his way to a fruit or to
    // a house. Only a starving one goes on.
    if ((h.state == State::GoingToFood || h.state == State::GoingToHouse) && looks(h) && goToFemale(h)) return;

    const float size = scale(h);
    switch (h.state) {
        case State::SearchingFemale: case State::WaitingForMale: case State::LeavingFamily:
        case State::Hunting: case State::SearchingFood:
            if (!findSomethingToDo(h)) search(h, seconds);
            break;

        case State::GoingToFemale: {
            Human* female = find(h.target);
            if (!female || !isAvailable(*female) || (areSiblings(h, *female) && !areFew_)) {
                enterFirstState(h);
                break;
            }
            // She stops when he is close, otherwise he could never catch up with her.
            if (length(h.position - female->position) < 15 && female->state != State::AvoidingGorilla)
                female->standsStillUntil = time_ + step_ * 2;
            if (walk(h, size, flat(female->position), 2.2f, common_.walk_speed, seconds)) becomeCouple(h, *female);
            else if (givesUp(h, creatureKey(Kind::Human, female->id))) enterFirstState(h);
            break;
        }

        case State::GoingToPrey: {
            const Sighting* target = prey(h);
            if (!target || life(h) < p_.starving || length(h.position - target->position) > common_.view_distance * 1.5f) enterFirstState(h);
            else if (walk(h, size, flat(target->position), 2.5f, p_.run_speed, seconds)) frame_->actions.attack(h.preyKind, h.prey, h.id);
            else if (givesUp(h, creatureKey(h.preyKind, h.prey))) enterFirstState(h);
            break;
        }

        case State::GoingToFood: {
            const Tree& tree = world_.forest.trees()[size_t(h.tree)];
            if (!tree.standing || tree.ripeFruits() == 0 || life(h) >= p_.satisfied) {
                enterFirstState(h);
            } else if (!walk(h, size, flat(tree.position), 1.6f, common_.walk_speed, seconds)) {
                if (givesUp(h, treeKey(h.tree))) enterFirstState(h);
            } else if (h.lifeLeft < p_.satisfied) {  // otherwise his partner still eats
                takeFruit(h, h.tree);
            }
            break;
        }

        default: liveAsBuilder(h, seconds); break;
    }
}

// Looks around for a fruit or a female. A couple, or a tired human, looks for a house.
bool Humans::findSomethingToDo(Human& h) {
    h.gaze = 0;
    if (h.state == State::SearchingFemale && h.waypoint) {
        // He looks from side to side while he walks: he finds more without stopping.
        const float phase = float(std::fmod(time_ / p_.head_period, 1.0));
        h.gaze = radians(p_.head_angle) * (4 * std::abs(phase - 0.5f) - 1);
    }
    if (!looks(h)) return false;
    if (h.sex == Sex::Female && !h.partner) callMale(h);
    if (h.state == State::SearchingFemale) talkToMale(h);
    const double left = life(h);
    if (left < p_.starving && goToFood(h)) return true;
    if (goToFemale(h)) return true;
    if (left < p_.satisfied && goToFood(h)) return true;
    return needsHouse(h) && left >= p_.healthy && time_ >= h.nextHouseSearch && goToHouse(h);
}

bool Humans::goToFemale(Human& h) {
    if (h.sex != Sex::Male || h.partner) return false;
    if (h.state != State::SearchingFemale && h.state != State::SearchingFood && h.lifeLeft < p_.starving) return false;
    const Human* female = nearestPartner(h, [&](const Human& o) { return isAvailable(o); });
    if (!female) return false;
    h.target = female->id;
    enter(h, State::GoingToFemale);
    return true;
}

void Humans::search(Human& h, float seconds) {
    // A male alone does not lose time for a house. The others need some life left to build or rest.
    const bool wantsHouse = h.sex == Sex::Female || h.partner;
    const bool needsFood = life(h) < (needsHouse(h) && wantsHouse ? p_.healthy : p_.starving);
    const State state = needsFood ? State::SearchingFood : firstState(h);
    if (h.state != state) enter(h, state);

    if (state != State::WaitingForMale) {
        explore(h, scale(h), {state == State::SearchingFood, state == State::SearchingFemale ? p_.long_walk : 0}, seconds);
        return;
    }
    stroll(h, scale(h), h.anchor, p_.waiting_radius, seconds);
    if (!h.walking) h.yaw += radians(common_.scan_speed) / 2 * seconds;  // looks around
}

bool Humans::goToFood(Human& h) {
    // He does not turn back for a fruit while he has enough time to find another one.
    const int tree = findFruitTree(h, scale(h), h.avoidsOldGround && h.lifeLeft > p_.turn_back_life);
    if (tree < 0) return false;
    h.tree = tree;
    enter(h, State::GoingToFood);
    return true;
}

void Humans::takeFruit(Human& h, int tree) {
    if (frame_->actions.takeFruit(world_.forest, tree)) enter(h, State::Eating, p_.eat_time);
}

// ---- Couples

// She raises her children first.
bool Humans::isAvailable(const Human& h) const {
    if (h.sex != Sex::Female || h.partner || !h.canBeAttacked()) return false;
    const auto isHerChild = [&](const Human& o) { return o.mother == h.id && !o.isAdult(); };
    return std::none_of(humans_.begin(), humans_.end(), isHerChild) && std::none_of(born_.begin(), born_.end(), isHerChild);
}

Human* Humans::nearestPartner(const Human& from, const std::function<bool(const Human&)>& condition) {
    Human* found = nearestHuman(from, [&](const Human& o) { return condition(o) && !areMotherAndChild(from, o) && !areSiblings(from, o); });
    if (!found && areFew_) found = nearestHuman(from, [&](const Human& o) { return condition(o) && areSiblings(from, o); });
    return found;
}

Human* Humans::nearestHuman(const Human& from, const std::function<bool(const Human&)>& condition) {
    Human* found = nullptr;
    float nearest = common_.view_distance;
    for (Human& other : humans_) {
        const float distance = length(flat(other.position) - flat(from.position));
        if (&other == &from || distance >= nearest || !condition(other) || isIgnored(from, creatureKey(Kind::Human, other.id)) ||
            !sees(from, scale(from), other.position + Vec3{0, 1.2f, 0}))
            continue;
        nearest = distance;
        found = &other;
    }
    return found;
}

// A female that sees a male calls him, even if he has not seen her.
void Humans::callMale(Human& female) {
    if (!isAvailable(female)) return;
    Human* male = nearestPartner(female, [&](const Human& h) {
        const bool isFree = h.state == State::SearchingFemale || ((h.state == State::SearchingFood || h.state == State::GoingToFood) &&
                                                                  h.sex == Sex::Male && !h.partner && h.lifeLeft >= p_.starving);
        return isFree && !isIgnored(h, creatureKey(Kind::Human, female.id));
    });
    if (!male) return;
    male->target = female.id;
    enter(*male, State::GoingToFemale);
}

// Two males that search tell each other where they have already been, so that neither searches
// there again.
void Humans::talkToMale(Human& male) {
    Human* other = nearestHuman(male, [&](const Human& h) {
        if (h.state != State::SearchingFemale || length(h.position - male.position) >= p_.meeting_distance) return false;
        const auto last = male.lastTalks.find(h.id);
        return last == male.lastTalks.end() || time_ >= last->second + p_.talk_delay;
    });
    if (!other) return;
    if (male.memory && other->memory) {
        male.memory->learn(*other->memory);
        other->memory->learn(*male.memory);
    }
    male.walked.insert(other->walked.begin(), other->walked.end());
    other->walked = male.walked;
    male.lastTalks[other->id] = other->lastTalks[male.id] = time_;
    male.yaw = towards(male.position, other->position);
    other->yaw = towards(other->position, male.position);
    for (Human* h : {&male, other}) {
        h->standsStillUntil = time_ + p_.talk_time;
        restart(*h);  // his goal may be a place where the other one has been
        h->walkedSinceScan = 1e9f;
    }
}

void Humans::becomeCouple(Human& male, Human& female) const {
    male.partner = female.id;
    female.partner = male.id;
    enterFirstState(male);
    enterFirstState(female);
}

void Humans::die(Human& h, const std::string& cause) {
    Human* partner = partnerOf(h);
    h.partner = 0;
    h.causeOfDeath = cause;
    enter(h, State::Dead, p_.body_time);
    if (!partner) return;
    // The other one is alone again, but remembers where they have been.
    partner->partner = 0;
    if (partner->isAlive() && partner->state != State::Fighting && partner->state != State::Eating) enterFirstState(*partner);
}

// ---- Children

// The children are born in the house. The male dies at the door, and she keeps the house.
void Humans::haveChildren(Human& male, Human& female) {
    const int count = random_.integer(p_.min_children, p_.max_children);
    for (int i = 0; i < count; ++i) {
        const Sex sex = random_.integer(0, 1) ? Sex::Male : Sex::Female;
        born_.push_back(create(sex, randomPoint(flat(female.position), 1, 3), female.id));
    }
    site(male.house)->owner = female.id;
    female.house = male.house;
    die(male, "Died after having " + std::to_string(count) + (count == 1 ? " child" : " children"));
}

// A child stays with its mother and does not need fruits. Without her, it stays where she died.
void Humans::grow(Human& child, float seconds) {
    child.growthLeft -= seconds;
    if (child.isAdult()) {
        growUp(child);
        return;
    }
    if (child.state == State::Fighting) {
        fight(child, seconds);
        return;
    }
    const float size = scale(child);
    const Human* mother = find(child.mother);
    if (mother && !mother->isAlive()) mother = nullptr;
    if (mother) child.anchor = flat(mother->position);
    if (mother && mother->isInHouse()) {
        if (!child.isInHouse() && walk(child, size, child.anchor, 1, p_.run_speed, seconds)) enter(child, State::Resting);
        return;
    }
    if (child.isInHouse()) enter(child, State::GrowingUp);
    if (!mother) {
        stroll(child, size, child.anchor, 5, seconds);
        return;
    }
    // Not all at the same distance, so that brothers and sisters are not at the same place.
    const float distance = 2 + float(child.id % 3);
    const bool isBehind = length(child.position - mother->position) > distance + 2;
    walk(child, size, child.anchor, distance, isBehind ? common_.hurry_speed : common_.walk_speed, seconds);
}

void Humans::growUp(Human& child) {
    if (Human* mother = find(child.mother)) (child.sex == Sex::Male ? mother->raisedSon : mother->raisedDaughter) = true;
    child.growthLeft = 0;
    child.anchor = flat(child.position);
    child.leavesFamily = child.sex == Sex::Female;  // a male goes away anyway, to search for a female
    if (child.state != State::Fighting) enterFirstState(child);
}

// Brothers and sisters become adults in the same step. If there are a male and a female among
// them, their mother dies at once, whatever she is doing.
void Humans::endMothers() {
    for (Human& h : humans_) {
        if (h.raisedSon && h.raisedDaughter && h.isAlive()) die(h, "Died after raising a son and a daughter");
        h.raisedSon = h.raisedDaughter = false;
    }
}

std::vector<Human*> Humans::childrenWith(const Human& mother) {
    std::vector<Human*> children;
    for (Human& h : humans_)
        if (h.mother == mother.id && !h.isAdult() && h.canFight() && length(h.position - mother.position) < p_.help_distance)
            children.push_back(&h);
    return children;
}

// ---- Hunting

bool Humans::hunts(Kind kind) const {
    return (kind == Kind::Gorilla && p_.hunt_gorillas) || (kind == Kind::Goat && p_.hunt_goats) || (kind == Kind::Rabbit && p_.hunt_rabbits);
}

bool Humans::isGroup(const Human& h) { return h.partner || !childrenWith(h).empty(); }

const Sighting* Humans::prey(const Human& h) const {
    const Sighting* found = frame_->creatures.find(h.preyKind, h.prey);
    return found && found->canBeAttacked ? found : nullptr;
}

const Sighting* Humans::nearestPrey(const Human& h, const std::function<bool(Kind)>& accepts) const {
    const Sighting* found = nullptr;
    float nearest = common_.view_distance;
    frame_->creatures.visitNear(h.position, nearest, [&](const Sighting& other) {
        if (!other.canBeAttacked || !accepts(other.kind)) return;
        const float distance = length(flat(other.position) - flat(h.position));
        if (distance >= nearest || isIgnored(h, creatureKey(other.kind, other.id)) || !sees(h, scale(h), other.position + Vec3{0, 1.2f, 0})) return;
        nearest = distance;
        found = &other;
    });
    return found;
}

void Humans::takePrey(Human& h, const Sighting& prey, State state) const {
    h.prey = prey.id;
    h.preyKind = prey.kind;
    enter(h, state);
}

// What a human does when it sees a gorilla, a goat or a rabbit. True if it now hunts or runs away.
// A group goes for a gorilla whatever it was doing, unless it is starving, and for a goat or a rabbit
// when it has nothing else to do. A human alone avoids the gorillas and ignores the others.
bool Humans::meetsPrey(Human& h) {
    if (h.state == State::Resting || h.state == State::GoingToPrey || time_ < h.nextDangerLook) return false;
    h.nextDangerLook = time_ + 0.2;
    const bool isHealthy = life(h) >= p_.starving, group = isGroup(h);
    if (const Sighting* seen = nearestPrey(h, [](Kind kind) { return kind == Kind::Gorilla; })) {
        if (group && isHealthy && p_.hunt_gorillas) {
            takePrey(h, *seen, State::GoingToPrey);
            return true;
        }
        const float distance = length(seen->position - h.position);
        const bool ignores = h.partner || (group && !p_.hunt_gorillas);  // it never attacks first
        if (!ignores && distance <= p_.avoid_distance && (h.lifeLeft >= p_.desperate || distance <= p_.help_distance)) {
            takePrey(h, *seen, State::AvoidingGorilla);
            return true;
        }
    }
    const bool isIdle = h.state == State::Hunting || h.state == State::WaitingForMale || h.state == State::LeavingFamily;
    if (!group || !isHealthy || !isIdle || (!p_.hunt_goats && !p_.hunt_rabbits)) return false;
    const Sighting* seen = nearestPrey(h, [&](Kind kind) { return kind != Kind::Gorilla && hunts(kind); });
    if (!seen) return false;
    takePrey(h, *seen, State::GoingToPrey);
    return true;
}

// Runs away from the gorilla, then goes on with a path that does not pass near it.
void Humans::avoid(Human& h, float seconds) {
    const Sighting* enemy = prey(h);
    const bool isChased = enemy && enemy->prey == h.id;
    if (!enemy || (!isChased && length(enemy->position - h.position) > common_.view_distance)) {
        enterFirstState(h);
        return;
    }
    h.danger = flat(enemy->position);
    h.dangerUntil = time_ + p_.danger_time;
    if (!h.waypoint) h.waypoint = refuge(h);
    const Vec2 waypoint = *h.waypoint;
    if (!walk(h, scale(h), waypoint, 1, p_.run_speed, seconds) && !givesUp(h, std::nullopt)) return;
    if (isChased) restart(h);  // still runs, to another place
    else enterFirstState(h);
}

// The place around the human that is the farthest from the danger, in a straight line.
Vec2 Humans::refuge(const Human& h) {
    const Vec2 position = flat(h.position);
    std::optional<Vec2> best;
    float bestDistance = length(position - h.danger);
    for (int i = 0; i < 16; ++i)
        for (float reach = 45; reach >= 9; reach -= 9) {
            const Vec2 place = position + directionOf(float(i) * 2 * kPi / 16) * reach;
            const float distance = length(place - h.danger);
            if (distance <= bestDistance || !world_.paths.isWalkable(place) || !world_.paths.isLineWalkable(position, place)) continue;
            bestDistance = distance;
            best = place;
        }
    return best ? *best : wayOut(h);
}

// Turns to the prey, and joins the others if it is not next to it. Fights decides who wins.
void Humans::fight(Human& h, float seconds) {
    h.walking = true;
    h.walkPhase += 14 * seconds;
    const Sighting* enemy = frame_->creatures.find(h.preyKind, h.prey);
    if (!enemy) return;
    h.yaw = towards(h.position, enemy->position);
    if (length(enemy->position - h.position) <= 2.5f) return;
    const Vec2 next = flat(h.position) + (flat(enemy->position) - flat(h.position)) * (3 * seconds);
    if (world_.paths.isWalkable(next)) h.position = onGround(next, scale(h));
}

bool Humans::canBeAttacked(int id) const {
    const Human* h = find(id);
    return h && h->canBeAttacked();
}
bool Humans::isAlive(int id) const {
    const Human* h = find(id);
    return h && h->isAlive();
}

std::vector<int> Humans::startFighting(int id, Kind kind, int prey) {
    Human& first = *find(id);
    std::vector<Human*> fighters = childrenWith(first);
    fighters.insert(fighters.begin(), &first);
    if (Human* partner = partnerOf(first); partner && partner->canBeAttacked() && length(partner->position - first.position) < p_.help_distance)
        fighters.push_back(partner);
    std::vector<int> ids;
    for (Human* h : fighters) {
        enter(*h, State::Fighting);
        h->prey = prey;
        h->preyKind = kind;
        ids.push_back(h->id);
    }
    return ids;
}

void Humans::win(const std::vector<int>& fighters) {
    const auto fought = [&](int id) { return std::count(fighters.begin(), fighters.end(), id) > 0; };
    for (Human& h : humans_)
        if (h.isAlive() && !h.isAdult() && (fought(h.id) || fought(h.mother))) growUp(h);
    endMothers();
    stopFighting(fighters);
}

void Humans::lose(const std::vector<int>& fighters) {
    for (const int id : fighters)
        if (Human* h = find(id); h && h->isAlive()) die(*h, "Killed by a gorilla");
}

void Humans::stopFighting(const std::vector<int>& fighters) {
    for (const int id : fighters)
        if (Human* h = find(id); h && h->isAlive()) enterFirstState(*h);
}

// ---- Houses

Humans::Site* Humans::site(int id) {
    return id >= 1 && id <= int(houses_.size()) ? &houses_[size_t(id - 1)] : nullptr;  // they never disappear
}

void Humans::liveAsBuilder(Human& h, float seconds) {
    Site& house = *site(h.house);
    if (h.state != State::Resting && life(h) < p_.starving) {
        enterFirstState(h);  // the house can wait
        return;
    }
    const float size = scale(h);
    const auto goTo = [&] { return walk(h, size, flat(house.position), kDoorDistance, common_.walk_speed, seconds); };
    switch (h.state) {
        case State::GoingToTree: {
            const Tree& tree = world_.forest.trees()[size_t(h.tree)];
            if (!tree.standing) goToTree(h, house);
            else if (walk(h, size, flat(tree.position), 1.3f, common_.walk_speed, seconds)) enter(h, State::CuttingTree, p_.cut_time);
            else if (givesUp(h, treeKey(h.tree))) goToTree(h, house);
            break;
        }

        case State::CuttingTree:
            h.timer -= seconds;
            h.walking = true;  // moves the arms
            h.walkPhase += 10 * seconds;
            if (h.timer > 0) break;
            if (frame_->actions.cutTree(world_.forest, h.tree)) enter(h, State::CarryingWood);
            else goToTree(h, house);  // someone else was faster
            break;

        case State::CarryingWood:
            if (goTo()) {
                if (!house.isBuilt()) {
                    housesChanged_ = true;
                    if (++house.trees >= p_.trees_per_house) {
                        house.state = HouseState::Built;
                        house.emptyTime = 0;
                    }
                }
                if (house.isBuilt()) enter(h, State::Resting, p_.rest_time);
                else goToTree(h, house);
            } else if (givesUp(h, houseKey(house.id))) {
                enterFirstState(h);
            }
            break;

        case State::GoingToHouse:
            if (!house.isBuilt()) enterFirstState(h);  // too late, it is a ruin
            else if (goTo()) enter(h, State::Resting, p_.rest_time);
            else if (givesUp(h, houseKey(house.id))) enterFirstState(h);
            break;

        case State::Resting: {
            h.timer -= seconds;
            if (h.timer > 0) break;
            h.awakeTime = 0;
            Human* partner = partnerOf(h);
            if (!partner) {
                enterFirstState(h);
            } else if (partner->isInHouse()) {  // otherwise he waits for her
                partner->awakeTime = 0;
                haveChildren(h, *partner);
            }
            break;
        }

        default: break;
    }
}

// An empty house becomes a ruin, that anybody can repair.
void Humans::age(Site& house, float seconds) {
    if (!house.isBuilt()) return;
    const bool isUsed = std::any_of(humans_.begin(), humans_.end(), [&](const Human& h) { return h.isInHouse() && h.house == house.id; });
    house.emptyTime = isUsed ? 0 : house.emptyTime + seconds;
    if (house.emptyTime < p_.ruin_delay) return;
    house.state = HouseState::Ruin;
    house.trees = p_.trees_per_house - p_.trees_per_repair;
    housesChanged_ = true;
    // Except if the owner is on the way.
    const Human* owner = find(house.owner);
    if (!owner || owner->state != State::GoingToHouse || owner->house != house.id) house.owner = 0;
}

// Only the couples build: they repair a ruin that is near, otherwise they start a house, and do not
// take one that is already built. A human alone only rests in a free house that is near.
bool Humans::goToHouse(Human& h) {
    h.nextHouseSearch = time_ + 5;
    const Vec2 position = flat(h.position);
    Site* best = nullptr;
    const auto rank = [&](const Site& s) { return std::tuple(!s.isRuin(), -s.trees, length(flat(s.position) - position)); };
    for (Site& s : houses_) {
        if (!isFree(s, h) || s.isBuilt() == bool(h.partner) || isIgnored(h, houseKey(s.id)) ||
            length(flat(s.position) - position) >= p_.house_distance)
            continue;
        if (!best || rank(s) < rank(*best)) best = &s;
    }
    if (!best) {
        if (!h.partner) return false;
        const auto place = findSite(position);
        if (!place) return false;
        Site s;
        s.id = int(houses_.size()) + 1;
        s.position = {place->x, world_.terrain.height(place->x, place->z), place->z};
        s.yaw = random_.range(0, 2 * kPi);
        houses_.push_back(s);
        housesChanged_ = true;
        best = &houses_.back();
    }
    best->owner = h.id;
    h.house = best->id;
    if (best->isBuilt()) enter(h, State::GoingToHouse);
    else goToTree(h, *best);
    return true;
}

// A house belongs to a human until death or until he or she takes another one, and to his or her
// partner. Without a partner, the owner does not finish it: anybody can.
bool Humans::isFree(const Site& house, const Human& h) const {
    const Human* owner = find(house.owner);
    return !owner || !owner->isAlive() || owner->house != house.id || (!house.isBuilt() && !owner->partner) ||
           owner->id == h.id || owner->id == h.partner;
}

// The nearest tree, but a fruit tree only if there is almost nothing else.
void Humans::goToTree(Human& h, const Site& house) {
    const Vec2 position = flat(h.position), center = flat(house.position);
    int best = -1;
    float lowest = std::numeric_limits<float>::max();
    world_.forest.visitNear(center.x, center.z, p_.wood_distance, [&](const Tree& tree) {
        if (!tree.standing || length(flat(tree.position) - center) > p_.wood_distance || isIgnored(h, treeKey(tree.id))) return;
        const float cost = length(flat(tree.position) - position) + (tree.bearsFruit ? 25.0f : 0.0f);
        if (cost < lowest) lowest = cost, best = tree.id;
    });
    if (best < 0) {
        h.ignored[houseKey(house.id)] = time_ + 60;
        enterFirstState(h);
        return;
    }
    h.tree = best;
    enter(h, State::GoingToTree);
}

// A dry, flat and empty place with enough trees around it.
std::optional<Vec2> Humans::findSite(Vec2 position) {
    for (int attempt = 0; attempt < 20; ++attempt) {
        const Vec2 place = randomPoint(position, 4, 20);
        if (!isFlat(place) || !world_.paths.isLineWalkable(position, place)) continue;
        if (std::any_of(houses_.begin(), houses_.end(), [&](const Site& s) { return length(flat(s.position) - place) < 10; })) continue;
        int wood = 0;
        bool isClear = true;
        world_.forest.visitNear(place.x, place.z, p_.wood_distance, [&](const Tree& tree) {
            const float distance = length(flat(tree.position) - place);
            isClear = isClear && distance > p_.house_clearing;
            wood += tree.standing && distance <= p_.wood_distance;
        });
        if (isClear && wood >= p_.trees_per_house) return place;
    }
    return std::nullopt;
}

bool Humans::isFlat(Vec2 place) const {
    const float height = world_.terrain.height(place.x, place.z);
    for (int x = -1; x <= 1; ++x)
        for (int z = -1; z <= 1; ++z) {
            const Vec2 p = place + Vec2{float(x), float(z)} * 2.2f;
            const float ground = world_.terrain.height(p.x, p.z);
            if (std::abs(ground - height) > 0.6f || world_.terrain.surface(p.x, p.z) > ground + 0.05f || !world_.paths.isWalkable(p)) return false;
        }
    return true;
}

// ---- For the player

int Humans::pick(Vec3 origin, Vec3 direction, float& distance) const {
    int found = -1;
    for (const Human& h : humans_)
        if (!h.isInHouse() && isAimedAt(h.position, scale(h), origin, direction, distance)) found = h.id;
    return found;
}

std::optional<Vec3> Humans::positionOf(int id) const {
    const Human* h = find(id);
    if (!h) return std::nullopt;
    return middle(*h, h->pose(drawPart()).position);
}

std::optional<Sight> Humans::sightOf(int id) const {
    const Human* h = find(id);
    if (!h || !h->isAlive() || h->isInHouse()) return std::nullopt;
    return sight(*h, scale(*h));
}

std::optional<Description> Humans::describe(int id) const {
    const Human* h = find(id);
    if (!h) return std::nullopt;
    const bool male = h->sex == Sex::Male;
    Description d;
    d.title = h->firstName + " " + h->familyName;
    const std::string prey = h->preyKind == Kind::Gorilla ? "gorilla" : h->preyKind == Kind::Goat ? "goat" : "rabbit";
    d.rows.push_back({"Human", h->isAdult() ? (male ? "Man" : "Woman") : (male ? "Boy" : "Girl")});
    switch (h->state) {
        case State::SearchingFemale: d.state = "Looking for a woman"; break;
        case State::GoingToFemale: d.state = "Going to a woman"; break;
        case State::WaitingForMale: d.state = "Waiting for a man"; break;
        case State::LeavingFamily: d.state = "Leaving her family"; break;
        case State::Hunting: d.state = p_.hunt_gorillas || p_.hunt_goats || p_.hunt_rabbits ? "Looking for prey" : "Exploring the island"; break;
        case State::GoingToPrey: d.state = "Hunting a " + prey; break;
        case State::Following: d.state = "Following her partner"; break;
        case State::GrowingUp: {
            const Human* mother = find(h->mother);
            d.state = mother && mother->isAlive() ? "Following its mother" : "Growing up without its mother";
            break;
        }
        case State::AvoidingGorilla: d.state = "Avoiding a gorilla"; break;
        case State::Fighting: d.state = "Fighting a " + prey; break;
        case State::SearchingFood: d.state = "Looking for food"; break;
        case State::GoingToFood: d.state = "Going to a fruit tree"; break;
        case State::Eating: d.state = "Eating a fruit"; break;
        case State::GoingToTree: d.state = "Going to cut down a tree"; break;
        case State::CuttingTree: d.state = "Cutting down a tree"; break;
        case State::CarryingWood: d.state = "Bringing wood to the house"; break;
        case State::GoingToHouse: d.state = "Going to the house"; break;
        case State::Resting: d.state = "Resting in the house"; break;
        case State::Dead: d.state = h->causeOfDeath; return d;
    }
    if (!h->isAdult()) {
        d.rows.push_back({"Adult in", clockText(h->growthLeft)});
        return d;
    }
    d.rows.push_back({"Life left", clockText(h->lifeLeft)});
    if (!male) d.rows.push_back({"Fruits eaten", std::to_string(h->fruitsEaten) + " / " + std::to_string(p_.female_max_fruits)});
    const Human* partner = find(h->partner);
    d.rows.push_back({"Partner", partner ? partner->firstName + " " + partner->familyName : "None"});
    d.rows.push_back({"Tired", isTired(*h) ? "Yes" : "No"});
    if (const Site* house = site(h->house); house && partner && !house->isBuilt())
        d.rows.push_back({house->isRuin() ? "Ruin to repair" : "House to build",
                          std::to_string(house->trees) + " / " + std::to_string(p_.trees_per_house) + " trees"});
    return d;
}

std::optional<Description> Humans::describeHouse(int id) const {
    const Site* house = site(id);
    if (!house) return std::nullopt;
    Description d;
    d.title = "House " + std::to_string(id);
    d.state = house->isBuilt() ? "Built" : house->isRuin() ? "In ruins" : "Being built";
    if (!house->isBuilt()) d.rows.push_back({"Trees", std::to_string(house->trees) + " / " + std::to_string(p_.trees_per_house)});

    const auto nameOf = [](const Human& h) { return h.firstName + " " + h.familyName; };
    const Human* owner = find(house->owner);
    const bool isOwned = owner && owner->isAlive() && owner->house == id && (house->isBuilt() || owner->partner);
    d.rows.push_back({"Owner", isOwned ? nameOf(*owner) : "None"});
    if (const Human* partner = isOwned ? find(owner->partner) : nullptr) d.rows.push_back({"Partner", nameOf(*partner)});
    if (!house->isBuilt()) return d;

    int adults = 0, children = 0;
    for (const Human& h : humans_) {
        if (!h.isInHouse()) continue;
        const Human* mother = h.isAdult() ? nullptr : find(h.mother);  // the children go where she is
        if (h.isAdult()) adults += h.house == id;
        else children += mother && mother->house == id;
    }
    d.rows.push_back({"Adults inside", std::to_string(adults)});
    d.rows.push_back({"Children inside", std::to_string(children)});
    if (adults == 0) d.rows.push_back({"Becomes a ruin in", clockText(std::max(0.0, p_.ruin_delay - house->emptyTime))});
    return d;
}
