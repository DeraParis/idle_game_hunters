// Runs the life of the humans among the gorillas and checks its rules at each step.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>

#include "backend/Simulation.hpp"

using State = HumanState;
static std::map<std::string, int> events, violations;
static void check(bool ok, const char* rule) { if (!ok) ++violations[rule]; }

// Many fights between a gorilla and a human alone.
static void testChances(Parameters p) {
    p.humans.initial_males = p.gorillas.initial_females = 0;
    p.humans.initial_females = p.gorillas.initial_males = 1;
    const World world(p);
    constexpr int kFights = 1500;
    int wins = 0;
    for (int i = 0; i < kFights; ++i) {
        p.terrain.seed = i;  // for the random numbers; the world stays the same
        Gorillas gorillas(p, world);
        Humans humans(p, world);
        Fights fights(p, gorillas, humans);
        fights.update(0.05f, {{1, 1}, {1, 1}});  // the second one is ignored: they already fight
        check(gorillas.gorillas()[0].state == GorillaState::Fighting && humans.humans()[0].state == State::Fighting, "a fight starts");
        for (int step = 0; step < 100; ++step) fights.update(0.05f, {});
        const bool won = fights.gorillasKilled() == 1;
        check(gorillas.isAlive(1) != won && humans.isAlive(1) == won, "one side dies");
        wins += won;
    }
    std::printf("alone against a gorilla: %.1f %% of victories, %.0f %% expected\n", 100.0 * wins / kFights, 100 * p.humans.alone_chance);
    check(std::abs(float(wins) / kFights - p.humans.alone_chance) < 0.04f, "chance of a human alone");
}

int main(int argc, char** argv) {
    if (argc < 2) return std::puts("usage: humans_test parameters.json [seed] [minutes]"), 2;
    Parameters p = loadParameters(argv[1]);
    if (argc > 2) p.terrain.seed = std::atoi(argv[2]);
    const int minutes = argc > 3 ? std::atoi(argv[3]) : 40;
    if (argc <= 2) testChances(p);
    p.birds.flock_count = 0;
    p.goats.initial_males = p.goats.initial_females = p.rabbits.initial_males = p.rabbits.initial_females = 0;  // they ignore the others
    const HumanParameters& rules = p.humans;

    Simulation simulation(p);
    const World& world = simulation.world();
    const Humans& tribe = simulation.humans();
    struct Before { Human h; double bornAt; Vec2 progress; double progressAt; };
    std::map<int, Before> known;
    std::map<int, GorillaState> gorillas;
    std::map<int, double> ignoredSince;
    std::map<int, int> hunters;  // gorilla that each human was going to attack, one step before
    struct HouseBefore { House h; double empty; };
    std::map<int, HouseBefore> houses;
    double time = 0, slowest = 0, total = 0;
    int killed = 0, mostHumans = 0;
    size_t aliveBefore = tribe.count();
    const float dt = 1 / p.creatures.updates_per_second;
    for (const Human& h : tribe.humans()) known[h.id] = {h, 0, flat(h.position), 0};

    while (time < minutes * 60) {
        int standing = 0, stillStanding = 0;
        for (const Tree& t : world.forest.trees()) standing += t.standing;
        const auto start = std::chrono::steady_clock::now();
        simulation.update(dt * 1.000001f, {0, 1000, 0}, {});
        const double spent = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        slowest = std::max(slowest, spent);
        total += spent;
        for (const Tree& t : world.forest.trees()) stillStanding += t.standing;
        time += dt;
        const bool victory = simulation.fights().gorillasKilled() > killed;
        killed = simulation.fights().gorillasKilled();
        if (victory) ++events["gorillas killed"];

        std::map<int, const Human*> present;
        for (const Human& h : tribe.humans()) present[h.id] = &h;
        mostHumans = std::max(mostHumans, int(present.size()));
        int woodCut = 0;
        size_t fathersDead = 0;
        std::map<int, int> births;
        std::map<int, std::pair<bool, bool>> raised;  // sons, daughters that become adults, by mother
        std::map<int, bool> motherDeaths;
        for (const auto& [id, h] : present) {
            const auto found = known.find(id);
            if (found == known.end()) {
                ++births[h->mother];
                known[id] = {*h, time, flat(h->position), time};
                check(!h->isAdult(), "born as a child");
                check(present.count(h->mother) && h->familyName == present[h->mother]->familyName, "a child has the family name of its mother");
                check(std::count_if(present.begin(), present.end(), [&](const auto& o) { return o.second->firstName == h->firstName; }) == 1, "first names are different");
                continue;
            }
            Before& before = found->second;
            const Human& b = before.h;
            if (!h->isAlive() && b.isAlive()) ++events["death: " + h->causeOfDeath + (b.isAdult() ? "" : " (child)")];
            if (!h->isAlive() && b.isAlive() && h->causeOfDeath.starts_with("Died after having")) {
                ++fathersDead;
                check(h->sex == Sex::Male && b.isInHouse(), "only a man in a house dies after having children");
            }
            check(b.isAlive() || !h->isAlive(), "no return to life");
            check(!h->firstName.empty() && h->firstName == b.firstName && h->familyName == b.familyName, "a name never changes");
            check(b.state != State::Resting || h->state != State::Fighting, "attacked in a house");
            // A man alone that sees a free woman goes to her, whatever he was looking for.
            const bool roams = h->state == State::SearchingFemale || h->state == State::SearchingFood ||
                               h->state == State::GoingToFood || h->state == State::GoingToHouse;
            bool visible = false;
            if (roams && h->isAdult() && h->sex == Sex::Male && !h->partner && h->lifeLeft > rules.starving + 1 && time > h->standsStillUntil + 0.5)
                for (const auto& [otherId, o] : present) {
                    const bool free = o->sex == Sex::Female && o->isAdult() && !o->partner && o->canBeAttacked() &&
                                      std::none_of(present.begin(), present.end(), [&](const auto& c) { return c.second->mother == otherId && !c.second->isAdult(); });
                    const bool family = h->mother == otherId || o->mother == id ||
                                        (h->mother && h->mother == o->mother && int(aliveBefore) >= rules.few_humans);
                    if (!free || family || h->ignored.count((int(Kind::Human) + 1) * 10'000'000 + otherId)) continue;
                    const Vec3 eyes = h->position + Vec3{0, 1.7f, 0}, body = o->position + Vec3{0, 1.2f, 0};
                    const Vec2 way = flat(body - eyes);
                    visible = visible || (length(way) < p.creatures.view_distance - 1 &&
                                          dot(way * (1 / length(way)), directionOf(h->yaw + h->gaze)) > std::cos(radians(p.creatures.view_angle / 2 - 1)) &&
                                          !world.groundHides(eyes, body) && !world.forest.hides(eyes, body, -1));
                }
            if (!visible) ignoredSince.erase(id);
            else if (!ignoredSince.count(id)) ignoredSince[id] = time, ++events["women seen by a man"];
            else check(time - ignoredSince[id] < 0.5, "a man goes to the woman that he sees");
            if (h->state == State::AvoidingGorilla && b.state != h->state) {
                ++events["gorillas avoided"];
                const bool hasChildren = std::any_of(present.begin(), present.end(), [&](const auto& o) {
                    const Human& c = *o.second;
                    return known.count(c.id) && c.mother == id && !c.isAdult() && c.canFight() && length(c.position - h->position) < rules.help_distance - 1.5f;
                });
                check(!h->partner && (!hasChildren || h->lifeLeft < rules.starving), "a group attacks, it does not run away");
            }
            check(h->partner || (h->state != State::GoingToTree && h->state != State::CuttingTree && h->state != State::CarryingWood), "only couples build");
            check(!victory || b.state != State::Fighting || h->state == State::Fighting || !h->isAlive() || h->isAdult(), "the children that win are adults");
            if (h->state == State::GoingToGorilla && b.state != h->state) ++events[h->partner ? "attacks by a couple" : "attacks by a mother and children"];
            if (h->state == State::CarryingWood && b.state == State::CuttingTree) ++woodCut;
            if (b.isAlive() && b.isAdult() && h->sex == Sex::Female) motherDeaths[id] = h->causeOfDeath == "Died after raising a son and a daughter";
            if (h->isAdult() && !b.isAdult()) {
                (h->sex == Sex::Male ? raised[h->mother].first : raised[h->mother].second) = true;
                ++events[victory ? "grown up by a victory" : "grown up"];
                check(victory || std::abs(time - before.bornAt - rules.growth_time) < 0.3, "duration of the growth");
            } else if (h->isAlive() && h->isAdult()) {
                const double change = h->lifeLeft - b.lifeLeft + dt;
                check(std::abs(change) < 1e-3 || std::abs(change - rules.life_per_fruit) < 1e-3, "life left");
            }
            if (h->partner) {
                const auto partner = present.find(h->partner);
                const bool there = partner != present.end() && partner->second->isAlive();
                check(there && partner->second->partner == id && partner->second->sex != h->sex, "wrong couple");
                if (there) check(length(h->position - partner->second->position) < 25, "couple not together");
                check(h->mother != h->partner && !(there && partner->second->mother == id), "a mother and her son are never a couple");
                if (there && !b.partner && h->mother && h->mother == partner->second->mother) {
                    check(int(aliveBefore) < rules.few_humans, "brother and sister are a couple only when few humans are left");
                    if (h->sex == Sex::Male) ++events["couples of a brother and a sister"];
                }
                if (h->sex == Sex::Male && !b.partner) ++events[h->mother ? "couples of children of the island" : "couples"];
            }
            for (const auto& [other, when] : h->lastTalks)
                if (id < other && when > time - dt * 1.5) ++events["exchanges between men"];

            // On the ground, outside the trunks and the walls, not stuck.
            const Vec2 place = flat(h->position);
            const float ground = world.terrain.height(place.x, place.z);
            check(h->position.y >= ground - 0.01f && h->position.y <= std::max(ground, world.terrain.surface(place.x, place.z)) + 0.01f, "on the ground");
            check(world.terrain.surface(place.x, place.z) > world.seaLevel, "not in the sea");
            if (h->isAlive() && h->state != State::Fighting && b.state != State::Fighting && time - before.bornAt > 1)
                for (const House& house : world.houses)
                    if (houses.count(house.id) && length(flat(house.position) - place) < kHouseRadius - 0.3f) ++events["steps inside walls"];
            if (length(place - before.progress) > 0.5f || !h->walking || h->state == State::CuttingTree || h->state == State::Fighting)
                before.progress = place, before.progressAt = time;
            check(time - before.progressAt < 5, "not stuck while walking");
            before.h = *h;
        }
        aliveBefore = tribe.count();
        check(standing - stillStanding == woodCut, "each tree is cut by one human");
        for (const auto& [mother, count] : births) {
            ++events["births of " + std::to_string(count)];
            check(count >= rules.min_children && count <= rules.max_children, "number of children");
            const Human* m = present.count(mother) ? present[mother] : nullptr;
            check(m && std::any_of(world.houses.begin(), world.houses.end(), [&](const House& o) { return o.isBuilt() && length(o.position - m->position) < 7; }), "born in a house");
        }
        for (const auto& [id, died] : motherDeaths) {
            const auto [son, daughter] = raised.count(id) ? raised[id] : std::pair{false, false};
            const bool otherCause = !died && !present[id]->isAlive();
            check(otherCause || died == (son && daughter), "a mother dies when her son and daughter are adults, and only then");
            if ((son || daughter) && present[id]->isAlive()) ++events["mothers that live on"];
        }
        size_t vanished = 0;
        for (auto it = known.begin(); it != known.end();) {
            if (present.count(it->first)) { ++it; continue; }
            vanished += it->second.h.isAlive();
            it = known.erase(it);
        }
        check(vanished == 0, "nobody disappears without dying");
        check(fathersDead == births.size() || rules.min_children == 0, "the father dies when his children are born");

        bool someoneFights = false;
        for (const auto& [id, h] : present) someoneFights = someoneFights || h->state == State::Fighting;
        for (const Gorilla& g : simulation.gorillas().gorillas()) {
            const auto before = gorillas.find(g.id);
            if (g.state == GorillaState::Attacking && before != gorillas.end() && before->second != g.state)
                check(hunters.count(g.prey) && hunters[g.prey] == g.id, "a gorilla never attacks first");
            if (g.state == GorillaState::Fighting) {
                check(someoneFights, "a gorilla does not fight alone");
                if (before != gorillas.end() && before->second != g.state)
                    ++events[before->second == GorillaState::Attacking ? "fights: a gorilla fights back" : "fights: humans attack"];
            }
            gorillas[g.id] = g.state;
        }
        hunters.clear();
        for (const auto& [id, h] : present)
            if (h->state == State::GoingToGorilla) hunters[id] = h->prey;
        for (const House& house : world.houses) {
            const bool isUsed = std::any_of(present.begin(), present.end(), [&](const auto& o) { return o.second->isInHouse() && o.second->house == house.id; });
            check(!isUsed || house.isBuilt(), "rest in a house that is built");
            check(house.trees <= rules.trees_per_house, "trees of a house");
            const auto found = houses.find(house.id);
            if (found == houses.end()) {
                ++events["houses started"];
                for (const Tree& t : world.forest.trees()) check(!t.standing || length(t.position - house.position) > kHouseRadius, "no tree in a house");
                houses[house.id] = {house, 0};
                continue;
            }
            HouseBefore& b = found->second;
            const double empty = isUsed || !b.h.isBuilt() ? 0 : b.empty + dt;
            if (b.h.isBuilt() && house.isRuin()) {
                ++events["houses ruined"];
                check(std::abs(empty - rules.ruin_delay) < 0.4 && house.trees == rules.trees_per_house - rules.trees_per_repair, "becomes a ruin");
            } else {
                check(!house.isBuilt() || empty < rules.ruin_delay + 0.4, "an empty house becomes a ruin");
                check(house.trees - b.h.trees >= 0 && house.trees - b.h.trees <= 2, "one tree at a time");
            }
            if (!b.h.isBuilt() && house.isBuilt()) ++events[b.h.isRuin() ? "ruins repaired" : "houses built"];
            b = {house, empty};
        }
    }

    std::printf("seed %d, %d minutes: %zu humans alive (at most %d), %zu gorillas, update %.2f ms on average, %.1f ms at most\n",
                p.terrain.seed, minutes, tribe.count(), mostHumans, simulation.gorillas().count(), total / (time / dt), slowest);
    for (const auto& [name, count] : events) std::printf("  %4d %s\n", count, name.c_str());
    for (const auto& [name, count] : violations) std::printf("  VIOLATION %s: %d\n", name.c_str(), count);
    std::puts(violations.empty() ? "all checks passed" : "FAILED");
    return violations.empty() ? EXIT_SUCCESS : EXIT_FAILURE;
}
