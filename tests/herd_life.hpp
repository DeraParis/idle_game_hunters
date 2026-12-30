#pragma once
// Runs the whole life of the goats or of the rabbits and checks its rules at each step, without a window.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>

#include "backend/Simulation.hpp"

using State = HerdState;

// Species: Goats or Rabbits. isRabbit: never on high ground, and always runs from a home to another.
template <class Species>
int checkHerd(int argc, char** argv, const HerdParameters& (*rulesOf)(const Parameters&), bool isRabbit) {
    if (argc < 2) return std::puts("usage: TEST parameters.json [seed] [minutes]"), 2;
    Parameters p = loadParameters(argv[1]);
    if (argc > 2) p.terrain.seed = std::atoi(argv[2]);
    const int minutes = argc > 3 ? std::atoi(argv[3]) : 40;
    const HerdParameters& rules = rulesOf(p);
    const Kind kind = isRabbit ? Kind::Rabbit : Kind::Goat;
    const float limit = p.goats.mountain_height;

    World world(p);
    const auto begin = std::chrono::steady_clock::now();
    Species herd(p, world);
    const double built = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
    const Territories& homes = herd.homes();
    CreatureGrid grid(p.terrain.size);
    Actions actions;

    std::map<std::string, int> events, violations;
    const auto check = [&](bool ok, const char* rule) { if (!ok) ++violations[rule]; };
    struct Before { HerdAnimal g; double bornAt; Vec2 progress; double progressAt; double lastFight = -1e9; };
    std::map<int, Before> known;
    std::map<int, double> rivalsSince, partnersSince;
    double time = 0, adultTime = 0, highTime = 0, valleyTime = 0, runningTime = 0, slowest = 0, total = 0, crossingTime = 0;
    size_t most = 0;
    int steps = 0, slow = 0;
    const float dt = 1 / p.creatures.updates_per_second;

    for (int m = 1; m <= homes.count(); ++m)
        for (const Vec2 place : homes.places(m))
            check(homes.at(place) == m && (world.terrain.height(place.x, place.z) < limit) == isRabbit, "a home is on the right ground");
    check(homes.count() >= 5, "several homes");
    check(int(herd.animals().size()) == rules.initial_males + rules.initial_females, "number at the start");
    for (const HerdAnimal& g : herd.animals()) {
        known[g.id] = {g, -1, flat(g.position), 0};
        check(homes.at(flat(g.position)) != 0, "starts in a home");
    }

    while (time < minutes * 60) {
        const auto start = std::chrono::steady_clock::now();
        herd.update(dt * 1.000001f, {world, grid, actions, {}});
        const double spent = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        slowest = std::max(slowest, spent), total += spent, ++steps, slow += spent > 10;
        time += dt;
        most = std::max(most, herd.count());

        std::map<int, const HerdAnimal*> present;
        for (const HerdAnimal& g : herd.animals()) present[g.id] = &g;
        std::map<int, std::pair<bool, bool>> raised;
        std::map<int, bool> motherDeaths;
        int births = 0, fathers = 0;
        const auto inSight = [&](const HerdAnimal& g, const HerdAnimal& o, float reach) {
            const Vec3 eyes = g.position + Vec3{0, 1.7f * herd.scale(g), 0}, body = o.position + Vec3{0, 1.2f, 0};
            const Vec2 way = flat(body - eyes);
            return length(way) < reach && dot(way * (1 / length(way)), directionOf(g.yaw)) > std::cos(radians(p.creatures.view_angle / 2 - 1)) &&
                   !world.groundHides(eyes, body) && !world.forest.hides(eyes, body, -1);
        };
        for (const auto& [id, g] : present) {
            const auto found = known.find(id);
            if (found == known.end()) {
                ++births;
                ++events[g->sex == Sex::Male ? "births of males" : "births of females"];
                check(!g->isAdult() && present.count(g->mother), "a child has a mother");
                known[id] = {*g, time, flat(g->position), time};
                continue;
            }
            Before& before = found->second;
            const HerdAnimal& b = before.g;
            const Vec2 place = flat(g->position);
            const float ground = world.terrain.height(place.x, place.z), moved = length(place - flat(b.position));
            check(g->position.y >= ground - 0.01f && g->position.y <= std::max(ground, world.terrain.surface(place.x, place.z)) + 0.01f, "on the ground");
            if (isRabbit) check(ground < limit, "never on a mountain");
            check(world.terrain.surface(place.x, place.z) > world.seaLevel, "not in the sea");
            check(moved <= rules.run_speed * 1.15f * dt * 1.6f + 0.05f, "speed");
            if (moved > 0.5f * dt)
                world.forest.visitNear(place.x, place.z, 2, [&](const Tree& tree) {
                    check(!tree.standing || length(flat(tree.position) - place) > tree.parts[0].scale.x * 0.9f, "not in a trunk");
                });
            if (length(place - before.progress) > 0.5f || !g->walking || g->state == State::Fighting) before.progress = place, before.progressAt = time;
            check(time - before.progressAt < 5, "not stuck while walking");

            // At home, except to go to another one, to a partner or to a rival. It runs on its way.
            const bool high = homes.at(place) != 0;
            if (g->isAlive() && g->isAdult()) {
                adultTime += dt, highTime += high ? dt : 0, crossingTime += g->state == State::Crossing ? dt : 0;
                const bool stays = g->state == State::Searching || g->state == State::Resting;
                if (stays && !high) ++events["steps between two homes without a reason"];
                const bool runs = isRabbit ? g->state == State::Crossing && b.state == State::Crossing : !high && homes.at(flat(b.position)) == 0;
                if (runs && g->walking && b.walking && g->state != State::Fighting) {
                    const bool wades = world.terrain.surface(place.x, place.z) > ground + 0.2f;
                    if (!wades) valleyTime += dt, runningTime += moved > rules.run_speed * dt * 0.9f ? dt : 0;
                }
                if (g->state == State::Crossing && b.state != State::Crossing) ++events[g->flees ? "leaves after a lost fight" : "leaves to find another home"];
                if (b.state == State::Crossing && g->state == State::Searching) {
                    ++events["arrivals in a home"];
                    check(g->home != 0 && g->home != b.left, "it changes home");
                }
            }

            // Two males that see each other fight. A partner in sight comes before the rest.
            const auto canFight = [&](const HerdAnimal& o) {
                return o.sex == Sex::Male && o.isAdult() && o.isAlive() && !o.flees && time > o.nextFight + 0.1 &&
                       (o.state == State::Searching || o.state == State::Crossing || o.state == State::GoingToPartner);
            };
            bool rival = false, partner = false;
            if (canFight(*g))
                for (const auto& [otherId, o] : present) rival = rival || (otherId != id && canFight(*o) && inSight(*g, *o, rules.fight_distance - 1));
            if (!rival) rivalsSince.erase(id);
            else if (!rivalsSince.count(id)) rivalsSince[id] = time, ++events["males that see another one"];
            else check(time - rivalsSince[id] < 0.5, "two males that meet fight");
            const auto isFree = [&](const HerdAnimal& o) {
                return o.isAdult() && o.isAlive() && !o.flees &&
                       (o.state == State::Searching || o.state == State::Crossing) &&
                       std::none_of(present.begin(), present.end(), [&](const auto& c) { return c.second->mother == o.id && !c.second->isAdult(); });
            };
            if (g->sex == Sex::Male && isFree(*g) && time > g->standsStillUntil)
                for (const auto& [otherId, o] : present)
                    partner = partner || (o->sex == Sex::Female && isFree(*o) && g->mother != otherId && !g->ignored.count((int(kind) + 1) * 10'000'000 + otherId) &&
                                          inSight(*g, *o, p.creatures.view_distance - 1));
            if (!partner) partnersSince.erase(id);
            else if (!partnersSince.count(id)) partnersSince[id] = time, ++events["females seen by a male"];
            else check(time - partnersSince[id] < 0.5, "a male goes to the female that he sees");

            if (g->state == State::Fighting && b.state != State::Fighting) {
                ++events["males in a fight"];
                check(g->sex == Sex::Male && present.count(g->rival) && present[g->rival]->sex == Sex::Male, "only males fight");
            }
            if (b.state == State::Fighting && g->state != State::Fighting && present.count(g->rival)) {
                const HerdAnimal& o = *present[g->rival];
                const bool lost = !g->isAlive() || g->flees, otherLost = !o.isAlive() || o.flees;
                check(lost != otherLost || g->causeOfDeath == "Died of old age" || o.causeOfDeath == "Died of old age", "a fight has one loser");
                if (lost && !otherLost && std::abs(g->age - o.age) > 1) {
                    ++events[g->age < o.age ? "fights won by the older one" : "fights won by the younger one"];
                    if (!g->isAlive()) ++events[g->age < o.age ? "younger ones killed" : "older ones killed"];
                }
            }

            check(!g->isAlive() || g->age < rules.life_time + dt, "nobody is too old");
            check(b.isAlive() || !g->isAlive(), "no return to life");
            if (b.isAlive() && !g->isAlive()) {
                ++events["death: " + g->causeOfDeath];
                if (g->causeOfDeath == "Died of old age") check(std::abs(g->age - rules.life_time) < dt * 2, "duration of the life");
                else if (g->causeOfDeath.starts_with("Died after having")) ++fathers, check(b.state == State::Mating && g->sex == Sex::Male, "a father dies after mating");
            }
            if (b.isAlive() && b.isAdult() && g->sex == Sex::Female) motherDeaths[id] = g->causeOfDeath == "Died after raising a son and a daughter";
            if (g->isAdult() && !b.isAdult()) {
                ++events["grown up"];
                (g->sex == Sex::Male ? raised[b.mother].first : raised[b.mother].second) = true;
                check(std::abs(time - before.bornAt - rules.growth_time) < 0.3, "duration of the growth");
            }
            before.g = *g;
        }
        check(births <= rules.max_children * fathers, "number of children");
        for (const auto& [id, died] : motherDeaths) {
            const auto [son, daughter] = raised.count(id) ? raised[id] : std::pair{false, false};
            check(present[id]->causeOfDeath == "Died of old age" || died == (son && daughter), "a mother dies when her son and daughter are adults, and only then");
        }
        for (auto it = known.begin(); it != known.end();) {
            if (present.count(it->first)) { ++it; continue; }
            check(!it->second.g.isAlive(), "only the dead disappear");
            it = known.erase(it);
        }
    }

    check(highTime > 0.6 * adultTime, "they live mostly at home");
    check(runningTime > 0.95 * valleyTime, "they run from a home to another");
    std::printf("seed %d, %d minutes: %zu alive (at most %zu), %d homes (%.0f ms to prepare), update %.2f ms on average, %.1f ms at most, %d steps above 10 ms\n", p.terrain.seed, minutes,
                herd.count(), most, homes.count(), built, total / steps, slowest, slow);
    std::printf("at home %.0f %% of the time, crossing %.0f %%, running %.1f %% of the way\n", 100 * highTime / adultTime,
                100 * crossingTime / adultTime, valleyTime > 0 ? 100 * runningTime / valleyTime : 0);
    for (const auto& [name, count] : events) std::printf("  %4d %s\n", count, name.c_str());
    for (const auto& [name, count] : violations) std::printf("  VIOLATION %s: %d\n", name.c_str(), count);
    const bool ok = violations.empty() && events["arrivals in a home"] > 0;
    std::puts(ok ? "all checks passed" : "FAILED");
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
