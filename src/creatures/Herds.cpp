#include "creatures/Herds.hpp"

#include <cctype>
#include <limits>

using State = HerdState;

namespace {
constexpr double kAnyHome = 60;       // seconds on its way before it accepts a home where it has been
constexpr float kReachPartner = 2.4f, kReachRival = 3;  // for a size of 1
constexpr double kCharge = 1.5;           // seconds between two blows
}  // namespace

Herds::Herds(const Parameters& p, const World& world, const HerdParameters& rules, HerdNature nature, Habitat habitat, uint64_t seed)
    : Walkers(p, world, seed), p_(rules), nature_(std::move(nature)), homes_(std::move(habitat.homes)) {
    range_ = std::move(habitat.range);
    if (range_) search_.checkEvery(0.5f);
    if (homes_.count() == 0) return;  // nowhere to live
    for (int i = 0; i < p_.initial_males + p_.initial_females; ++i) {
        const auto& places = homes_.places(random_.integer(1, homes_.count()));
        Vec2 place;
        for (int attempt = 0; attempt < 30; ++attempt)
            if (place = places[random_.next() % places.size()]; !obstacleAt(place, 1)) break;
        animals_.push_back(create(i < p_.initial_males ? Sex::Male : Sex::Female, place));
        animals_.back().age = random_.range(p_.growth_time, (p_.growth_time + p_.life_time) / 2);
        settle(animals_.back());
    }
}

HerdAnimal Herds::create(Sex sex, Vec2 position) {
    HerdAnimal g;
    g.id = nextId_++;
    g.sex = sex;
    g.position = onGround(position, 1);
    g.anchor = position;
    g.yaw = random_.range(0, 2 * kPi);
    g.previous = {g.position, g.yaw, 0, 0};
    return g;
}

const HerdAnimal* Herds::find(int id) const {
    for (const HerdAnimal& g : animals_)
        if (g.id == id) return &g;
    return nullptr;
}
HerdAnimal* Herds::find(int id) { return const_cast<HerdAnimal*>(std::as_const(*this).find(id)); }

size_t Herds::count() const {
    return size_t(std::count_if(animals_.begin(), animals_.end(), [](const HerdAnimal& g) { return g.isAlive(); }));
}

std::vector<Population> Herds::population() const {
    size_t males = 0, females = 0, children = 0;
    for (const HerdAnimal& g : animals_)
        if (g.isAlive()) ++(!g.isAdult() ? children : g.sex == Sex::Male ? males : females);
    std::string one = nature_.one;
    one[0] = char(std::toupper(one[0]));
    return {{"Male " + nature_.one + "s", males}, {"Female " + nature_.one + "s", females}, {one + " children", children}};
}

float Herds::scale(const HerdAnimal& g) const {
    return nature_.size * (g.sex == Sex::Male ? 1.0f : 0.85f) * (1 - 0.6f * float(std::min(1.0, g.growthLeft / p_.growth_time)));
}

void Herds::addTo(CreatureGrid& grid) const {
    for (const HerdAnimal& g : animals_)
        if (g.isAlive()) grid.add({nature_.kind, g.position, (g.position - g.previous.position) * (1 / step_), g.id, canBeHunted(g)});
}

void Herds::update(float dt, const Frame&) {
    for (pending_ += dt; pending_ >= step_; pending_ -= step_) {
        time_ += step_;
        for (HerdAnimal& g : animals_) {
            g.previous = {g.position, g.yaw, g.walkPhase, g.gaze};
            live(g, step_);
        }
        endMothers();
        std::erase_if(animals_, [](const HerdAnimal& g) { return !g.isAlive() && g.timer <= 0; });
        animals_.insert(animals_.end(), born_.begin(), born_.end());
        born_.clear();
    }
}

bool Herds::likes(const Walker& walker, Vec2 place) const {
    const int home = static_cast<const HerdAnimal&>(walker).home;
    return home == 0 || homes_.at(place) == home;
}

void Herds::enter(HerdAnimal& g, State state, double duration) {
    g.state = state;
    restart(g, duration);
}

void Herds::settle(HerdAnimal& g) {
    const int here = homes_.at(flat(g.position));
    if (here == 0) {
        cross(g, false);
        return;
    }
    if (here != g.home) {
        g.home = here;
        g.homeSince = time_;
        g.sawEverything = false;
    }
    g.flees = false;
    enter(g, State::Searching);
}

void Herds::die(HerdAnimal& g, const std::string& cause) {
    enter(g, State::Dead, p_.body_time);
    g.causeOfDeath = cause;
}

void Herds::live(HerdAnimal& g, float seconds) {
    g.walking = false;
    g.gaze = 0;
    if (g.isAlive()) g.age += seconds;
    if (!g.isAlive()) {
        g.timer -= seconds;
    } else if (g.age >= p_.life_time) {
        die(g, "Died of old age");
    } else if (!g.isAdult()) {
        grow(g, seconds);
    } else {
        if (isBusy(g) || time_ >= g.standsStillUntil) liveAsAdult(g, seconds);
        observe(g, scale(g));
    }
}

float Herds::pace(const HerdAnimal& g) const {
    const bool leaves = nature_.runsWhileCrossing && g.state == State::Crossing;
    return g.flees || leaves || homes_.at(flat(g.position)) == 0 ? p_.run_speed : common_.walk_speed;
}

// ---- Adults

void Herds::liveAsAdult(HerdAnimal& g, float seconds) {
    const float size = scale(g);
    const bool look = looks(g);
    if (look && (goToRival(g) || goToPartner(g))) return;
    switch (g.state) {
        case State::Searching:
            if (look && hasYoung(g)) g.anchor = flat(g.position), enter(g, State::Resting);
            // Nobody here: another home may be better.
            else if (g.sawEverything || time_ - g.homeSince > p_.change_home_after) cross(g, false);
            else explore(g, size, {false, 0, pace(g)}, seconds);
            break;

        case State::Resting:
            if (!look || hasYoung(g)) {
                roam(g, g.anchor, seconds);
            } else {
                g.homeSince = time_;
                g.sawEverything = false;
                enter(g, State::Searching);
            }
            break;

        case State::Crossing: travel(g, seconds); break;

        case State::GoingToPartner: {
            HerdAnimal* female = find(g.partner);
            if (!female || !isFree(*female)) {
                settle(g);
                break;
            }
            if (g.home && homes_.at(flat(female->position)) != g.home) g.home = 0;  // she is in another home
            // She stops when he is close, otherwise he could never catch up with her.
            if (length(g.position - female->position) < 15) female->standsStillUntil = time_ + step_ * 2;
            if (walk(g, size, flat(female->position), kReachPartner * nature_.size, pace(g), seconds)) {
                female->partner = g.id;
                female->yaw = g.yaw + kPi;
                enter(g, State::Mating, p_.mating_time);
                enter(*female, State::Mating);
            } else if (givesUp(g, creatureKey(nature_.kind, female->id))) {
                settle(g);
            }
            break;
        }

        case State::Mating: {
            HerdAnimal* mate = find(g.partner);
            g.timer -= seconds;
            if (!mate || mate->state != State::Mating || mate->partner != g.id) settle(g);
            else if (g.sex == Sex::Male && g.timer <= 0) haveChildren(g, *mate);
            break;
        }

        case State::GoingToRival: case State::Fighting: {
            HerdAnimal* rival = find(g.rival);
            if (!rival || rival->rival != g.id || (rival->state != State::GoingToRival && rival->state != State::Fighting)) {
                settle(g);
            } else if (g.state == State::Fighting) {
                fight(g, *rival, seconds);
            } else if (walk(g, size, flat(rival->position), kReachRival * nature_.size, p_.run_speed, seconds)) {
                const Vec2 between = flat(rival->position) - flat(g.position);
                const Vec2 direction = length(between) > 0.01f ? normalize(between) : directionOf(g.yaw);
                const Vec2 center = flat(g.position) + between * 0.5f;
                g.fightCenter = rival->fightCenter = center;
                g.fightDirection = direction;
                rival->fightDirection = direction * -1;
                enter(g, State::Fighting, p_.fight_time);
                enter(*rival, State::Fighting, p_.fight_time);
            } else if (givesUp(g, std::nullopt)) {
                g.nextFight = rival->nextFight = time_ + p_.fight_rest;
                settle(g);
            }
            break;
        }

        case State::Caught: g.walkPhase += 12 * seconds; g.walking = true; break;  // Fights decides

        default: break;
    }
}

// Short slow walks at home, with pauses.
void Herds::roam(HerdAnimal& g, Vec2 center, float seconds) {
    g.timer -= seconds;
    if (g.timer > 0) return;
    if (!g.waypoint) {
        const Vec2 place = randomPoint(center, 0, 12);
        if (!homes_.isInside(place, 2) && homes_.at(center) != 0) return;  // tries again
        g.waypoint = place;
    }
    const Vec2 waypoint = *g.waypoint;
    const bool isFar = length(flat(g.position) - center) > 24 || homes_.at(flat(g.position)) == 0;
    if (walk(g, scale(g), waypoint, 0.5f, isFar ? pace(g) : common_.stroll_speed, seconds) || givesUp(g, std::nullopt))
        restart(g, random_.range(2, 8));
}

// ---- From one home to another

void Herds::cross(HerdAnimal& g, bool flees) {
    const int here = homes_.at(flat(g.position));
    g.left = here ? here : g.home;
    if (g.left) g.visits[g.left] = time_;
    g.home = 0;
    g.flees = flees;
    g.crossingSince = time_;
    g.nextChoice = 0;
    g.destination.reset();
    g.walkedSinceScan = 0;  // it does not stop to look around
    enter(g, State::Crossing);
}

// It goes on until it is in another home. If it has not seen any, it searches one.
void Herds::travel(HerdAnimal& g, float seconds) {
    const int here = homes_.at(flat(g.position));
    if (here && here != g.left) {
        settle(g);
        return;
    }
    if (time_ >= g.nextChoice) {
        g.nextChoice = time_ + 1;
        if (!g.destination && (g.destination = otherHome(g))) restart(g);
    }
    if (g.destination) {
        if (!walk(g, scale(g), *g.destination, 1, pace(g), seconds) && !givesUp(g, std::nullopt)) return;
        g.visits[homes_.at(*g.destination)] = time_;  // no way: not this one
        g.destination.reset();
        restart(g);
        return;
    }
    const float phase = float(std::fmod(time_ / 3, 1.0));  // looks from side to side
    g.gaze = radians(80) * (4 * std::abs(phase - 0.5f) - 1);
    explore(g, scale(g), {true, std::numeric_limits<float>::max(), pace(g)}, seconds);
}

// The nearest place that it has seen in a home where it has not been for a long time.
std::optional<Vec2> Herds::otherHome(const HerdAnimal& g) const {
    std::optional<Vec2> found;
    if (!g.memory) return found;
    const bool any = time_ - g.crossingSince > kAnyHome;
    float nearest = std::numeric_limits<float>::max();
    for (int m = 1; m <= homes_.count(); ++m) {
        const auto visit = g.visits.find(m);
        if (m == g.left || (!any && visit != g.visits.end() && time_ - visit->second < common_.memory_time)) continue;
        for (const Vec2 place : homes_.places(m)) {
            const float distance = length(place - flat(g.position));
            if (distance < nearest && g.memory->hasSeen(place)) nearest = distance, found = place;
        }
    }
    return found;
}

// ---- Partners and children

bool Herds::isBusy(const HerdAnimal& g) const {
    return g.state == State::Caught || g.state == State::Mating || g.state == State::Fighting || g.state == State::GoingToRival || g.state == State::GoingToPartner;
}

bool Herds::hasYoung(const HerdAnimal& g) const {
    const auto isHers = [&](const HerdAnimal& o) { return o.mother == g.id && !o.isAdult(); };
    return g.sex == Sex::Female && (std::any_of(animals_.begin(), animals_.end(), isHers) || std::any_of(born_.begin(), born_.end(), isHers));
}

bool Herds::isFree(const HerdAnimal& g) const {
    return g.isAlive() && g.isAdult() && !isBusy(g) && !g.flees && !hasYoung(g);
}

// The male goes to the female, whoever has seen the other one. Never a mother and her son.
bool Herds::goToPartner(HerdAnimal& g) {
    if (!isFree(g)) return false;
    HerdAnimal* found = nullptr;
    float nearest = common_.view_distance;
    for (HerdAnimal& other : animals_) {
        const float distance = length(flat(other.position) - flat(g.position));
        if (distance >= nearest || other.sex == g.sex || other.mother == g.id || g.mother == other.id || !isFree(other)) continue;
        const HerdAnimal& male = g.sex == Sex::Male ? g : other;
        if (isIgnored(male, creatureKey(nature_.kind, g.sex == Sex::Male ? other.id : g.id)) ||
            !sees(g, scale(g), other.position + Vec3{0, 1.2f, 0}))
            continue;
        nearest = distance;
        found = &other;
    }
    if (!found) return false;
    HerdAnimal& male = g.sex == Sex::Male ? g : *found;
    male.partner = g.sex == Sex::Male ? found->id : g.id;
    enter(male, State::GoingToPartner);
    return true;
}

void Herds::haveChildren(HerdAnimal& male, HerdAnimal& female) {
    // Without this limit, nothing would stop their number: they do not need food.
    const int here = homes_.at(flat(female.position));
    const auto neighbours = std::count_if(animals_.begin(), animals_.end(), [&](const HerdAnimal& g) { return g.isAlive() && homes_.at(flat(g.position)) == here; });
    const bool crowded = here != 0 && neighbours > p_.crowded_home;
    const int count = crowded ? std::min(1, p_.max_children) : random_.integer(p_.min_children, p_.max_children);
    for (int i = 0; i < count; ++i) {
        HerdAnimal child = create(random_.integer(0, 1) ? Sex::Male : Sex::Female, randomPoint(flat(female.position), 1, 3));
        child.state = State::GrowingUp;
        child.growthLeft = p_.growth_time;
        child.mother = female.id;
        born_.push_back(std::move(child));
    }
    female.anchor = flat(female.position);
    settle(female);
    die(male, "Died after having " + std::to_string(count) + (count == 1 ? " child" : " children"));
}

// A child stays with its mother. Without her, it stays where she died.
void Herds::grow(HerdAnimal& child, float seconds) {
    child.growthLeft -= seconds;
    HerdAnimal* mother = find(child.mother);
    if (child.isAdult()) {
        child.growthLeft = 0;
        if (mother) (child.sex == Sex::Male ? mother->raisedSon : mother->raisedDaughter) = true;
        settle(child);
        return;
    }
    if (!mother || !mother->isAlive()) {
        roam(child, child.anchor, seconds);
        return;
    }
    child.anchor = flat(mother->position);
    child.waypoint.reset();
    // Not all at the same distance, so that brothers and sisters are not at the same place.
    const float distance = (2 + float(child.id % 3)) * nature_.size;
    const bool isBehind = length(child.position - mother->position) > distance + 2 * nature_.size;
    const bool isBetween = homes_.at(flat(child.position)) == 0;
    const float speed = isBetween ? p_.run_speed * (isBehind ? 1.15f : 1) : isBehind ? common_.hurry_speed : common_.walk_speed;
    walk(child, scale(child), child.anchor, distance, speed, seconds);
}

// Children born together become adults in the same step, as for the gorillas.
void Herds::endMothers() {
    for (HerdAnimal& g : animals_) {
        if (g.raisedSon && g.raisedDaughter && g.isAlive()) die(g, "Died after raising a son and a daughter");
        g.raisedSon = g.raisedDaughter = false;
    }
}

// ---- Fights between males

bool Herds::canFight(const HerdAnimal& g) const {
    return g.sex == Sex::Male && g.isAlive() && g.isAdult() && !g.flees && time_ >= g.nextFight &&
           (!isBusy(g) || g.state == State::GoingToPartner);
}

bool Herds::goToRival(HerdAnimal& g) {
    if (!canFight(g)) return false;
    HerdAnimal* found = nullptr;
    float nearest = p_.fight_distance;
    for (HerdAnimal& other : animals_) {
        const float distance = length(flat(other.position) - flat(g.position));
        if (&other == &g || distance >= nearest || !canFight(other) || !sees(g, scale(g), other.position + Vec3{0, 1.2f, 0})) continue;
        nearest = distance;
        found = &other;
    }
    if (!found) return false;
    g.rival = found->id;
    found->rival = g.id;
    enter(g, State::GoingToRival);
    enter(*found, State::GoingToRival);
    return true;
}

// They step back, then charge and strike each other, again and again.
void Herds::fight(HerdAnimal& g, HerdAnimal& rival, float seconds) {
    g.timer -= seconds;
    g.walking = true;
    g.walkPhase += 12 * seconds;
    g.yaw = std::atan2(g.fightDirection.x, g.fightDirection.z);
    const float apart = nature_.size * (1.35f + 1.3f * float(std::abs(std::sin(kPi * g.timer / kCharge))));
    const Vec2 position = flat(g.position), offset = g.fightCenter - g.fightDirection * apart - position;
    const float distance = length(offset);
    if (distance > 0.001f) {
        const Vec2 next = position + offset * (std::min(distance, p_.run_speed * seconds) / distance);
        if (world_.paths.isWalkable(next) && canEnter(next) && !obstacleAt(next, scale(g))) g.position = onGround(next, scale(g));
    }
    if (g.timer <= 0) endFight(g, rival);
}

void Herds::endFight(HerdAnimal& a, HerdAnimal& b) {
    // Brothers born together have the same chances.
    const bool sameAge = std::abs(a.age - b.age) < 1;
    const bool first = random_.uniform() < (sameAge ? 0.5f : a.age < b.age ? p_.younger_wins : 1 - p_.younger_wins);
    HerdAnimal& winner = first ? a : b;
    HerdAnimal& loser = first ? b : a;
    ++winner.victories;
    winner.nextFight = loser.nextFight = time_ + p_.fight_rest;
    settle(winner);
    if (random_.uniform() < p_.fight_death_chance) die(loser, "Killed by another male");
    else cross(loser, true);
}

// ---- Hunted by the humans

// Not the young ones, nor the one that already runs away: nobody could catch up with it.
bool Herds::canBeHunted(const HerdAnimal& g) const {
    return g.isAlive() && g.isAdult() && !g.flees && g.state != State::Caught && g.state != State::Fighting;
}
bool Herds::canFight(int id) const {
    const HerdAnimal* g = find(id);
    return g && canBeHunted(*g);
}
bool Herds::isAlive(int id) const {
    const HerdAnimal* g = find(id);
    return g && g->isAlive();
}
void Herds::startFighting(int id, int) { enter(*find(id), State::Caught); }
void Herds::stopFighting(int id) {
    if (HerdAnimal* g = find(id); g && g->isAlive()) cross(*g, true);
}
void Herds::kill(int id, const std::string& cause) {
    if (HerdAnimal* g = find(id); g && g->isAlive()) die(*g, cause);
}

// ---- For the player

int Herds::pick(Vec3 origin, Vec3 direction, float& distance) const {
    int found = -1;
    for (const HerdAnimal& g : animals_)
        if (isAimedAt(g.position, scale(g), origin, direction, distance)) found = g.id;
    return found;
}

std::optional<Vec3> Herds::positionOf(int id) const {
    const HerdAnimal* g = find(id);
    if (!g) return std::nullopt;
    return middle(*g, g->pose(drawPart()).position);
}

std::optional<Sight> Herds::sightOf(int id) const {
    const HerdAnimal* g = find(id);
    if (!g || !g->isAlive()) return std::nullopt;
    return sight(*g, scale(*g));
}

std::optional<Description> Herds::describe(int id) const {
    const HerdAnimal* g = find(id);
    if (!g) return std::nullopt;
    const bool male = g->sex == Sex::Male;
    Description d;
    d.title = std::string(g->isAdult() ? (male ? "Male" : "Female") : (male ? "Young male" : "Young female")) + " " + nature_.one + " " + std::to_string(g->id);
    switch (g->state) {
        case State::Searching: d.state = male ? "Looking for a female" : "Looking for a male"; break;
        case State::Mating: d.state = "With a partner"; break;
        case State::Crossing: d.state = g->flees ? "Running away" : "Going to another " + nature_.home; break;
        case State::GoingToPartner: d.state = "Going to a female"; break;
        case State::GoingToRival: d.state = "Charging another male"; break;
        case State::Fighting: d.state = "Fighting another male"; break;
        case State::Caught: d.state = "Caught by humans"; break;
        case State::Resting: d.state = "Looking after her children"; break;
        case State::GrowingUp: {
            const HerdAnimal* mother = find(g->mother);
            d.state = mother && mother->isAlive() ? "Following its mother" : "Growing up without its mother";
            break;
        }
        case State::Dead: d.state = g->causeOfDeath; return d;
    }
    if (!g->isAdult()) d.rows.push_back({"Adult in", clockText(g->growthLeft)});
    d.rows.push_back({"Age", clockText(g->age)});
    d.rows.push_back({"Life left", clockText(p_.life_time - g->age)});
    const int here = homes_.at(flat(g->position));
    std::string home = nature_.home;
    home[0] = char(std::toupper(home[0]));
    d.rows.push_back({"Place", here ? home + " " + std::to_string(here) : nature_.between});
    if (g->isAdult() && male) d.rows.push_back({"Fights won", std::to_string(g->victories)});
    return d;
}
