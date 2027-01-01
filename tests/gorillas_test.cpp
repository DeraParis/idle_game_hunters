// Runs the whole life of the gorillas and checks its rules at each step, without a window.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>

#include "backend/Simulation.hpp"

using State = GorillaState;

int main(int argc, char** argv) {
    if (argc < 2) return std::puts("usage: gorillas_test parameters.json [seed] [minutes]"), 2;
    Parameters p = loadParameters(argv[1]);
    if (argc > 2) p.terrain.seed = std::atoi(argv[2]);
    const int minutes = argc > 3 ? std::atoi(argv[3]) : 40;
    p.birds.flock_count = 0;
    const GorillaParameters& rules = p.gorillas;

    World world(p);
    Gorillas troop(p, world);
    CreatureGrid grid(p.terrain.size);
    Actions actions;

    std::map<std::string, int> events, violations;
    const auto check = [&](bool ok, const char* rule) { if (!ok) ++violations[rule]; };
    struct Before { Gorilla g; double bornAt; Vec2 progress; double progressAt; };
    std::map<int, Before> known;
    std::map<int, double> ignoredSince;  // a male that sees a free female and does nothing
    double time = 0, farFromMother = 0, childTime = 0;
    float slowest = 0;
    const float dt = 1 / p.creatures.updates_per_second;
    for (const Gorilla& g : troop.gorillas()) known[g.id] = {g, -1, flat(g.position), 0};
    check(int(troop.gorillas().size()) == rules.initial_males + rules.initial_females, "number at the start");

    while (time < minutes * 60) {
        int ripe = 0;
        for (const Tree& tree : world.forest.trees()) ripe += tree.ripeFruits();
        const auto start = std::chrono::steady_clock::now();
        troop.update(dt * 1.000001f, {world, grid, actions, {}});
        slowest = std::max(slowest, std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count());
        actions.apply(world);
        int left = 0, meals = 0, births = 0, fathers = 0;
        for (const Tree& tree : world.forest.trees()) left += tree.ripeFruits();
        world.forest.update(dt);
        time += dt;

        std::map<int, int> childrenBringing;  // to which mother, before this step
        for (const auto& [id, before] : known)
            if (before.g.state == State::BringingFruit) childrenBringing[id] = before.g.mother;
        std::map<int, const Gorilla*> present;
        std::map<int, std::pair<bool, bool>> raised;  // sons, daughters that become adults, by mother
        std::map<int, bool> motherDeaths;
        for (const Gorilla& g : troop.gorillas()) present[g.id] = &g;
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
            const Gorilla& b = before.g;
            // Movement: on the ground or wading, never too fast, never on a cliff for long.
            const float ground = world.terrain.height(g->position.x, g->position.z);
            check(g->position.y >= ground - 0.01f, "above the ground");
            check(g->position.y <= std::max(ground, world.terrain.surface(g->position.x, g->position.z)) + 0.01f, "not in the air");
            check(world.terrain.surface(g->position.x, g->position.z) > world.seaLevel, "not in the sea");
            check(length(flat(g->position) - flat(b.position)) <= p.creatures.hurry_speed * dt * 1.6f + 0.05f, "speed");
            if (g->isAlive())
                world.forest.visitNear(g->position.x, g->position.z, 2, [&](const Tree& tree) {
                    check(!tree.standing || length(flat(tree.position) - flat(g->position)) > tree.parts[0].scale.x * 0.9f, "not in a trunk");
                });
            if (length(flat(g->position) - before.progress) > 0.5f || !g->walking)
                before.progress = flat(g->position), before.progressAt = time;
            check(time - before.progressAt < 5, "not stuck while walking");

            // A male that sees a free female in the open, near him, does not go on with his life.
            if (g->isAlive() && g->isAdult() && g->sex == Sex::Male && g->hungerLeft > 70) {
                const bool roams = g->state == State::SearchingFood || g->state == State::GoingToFood || g->state == State::SearchingFemale;
                const Gorilla* mate = present.count(g->partner) ? present[g->partner] : nullptr;
                const bool together = mate && mate->follows == id;
                bool visible = false;
                if (roams && !together)
                    for (const auto& [otherId, o] : present) {
                        const bool free = o->sex == Sex::Female && o->isAdult() && !o->follows &&
                                          (o->state == State::SearchingMale || o->state == State::GoingToFood || o->state == State::Eating);
                        if (!free || g->ignored.count((int(Kind::Gorilla) + 1) * 10'000'000 + otherId)) continue;
                        const Vec3 eyes = g->position + Vec3{0, 1.7f, 0}, body = o->position + Vec3{0, 1.2f, 0};
                        const Vec2 way = flat(body - eyes);
                        visible = visible || (length(way) < p.creatures.view_distance - 1 &&
                                              dot(way * (1 / length(way)), directionOf(g->yaw)) > std::cos(radians(p.creatures.view_angle / 2 - 1)) &&
                                              !world.groundHides(eyes, body) && !world.forest.hides(eyes, body, -1));
                    }
                if (!visible) ignoredSince.erase(id);
                else if (!ignoredSince.count(id)) ignoredSince[id] = time, ++events["females seen by a male"];
                else check(time - ignoredSince[id] < 0.5, "a male goes to the female that he sees");
            }

            // Life.
            check(b.isAlive() || !g->isAlive(), "no return to life");
            if (b.isAlive() && !g->isAlive()) {
                ++events["death: " + g->causeOfDeath];
                if (g->causeOfDeath == "Died of hunger") check(b.isAdult() && b.hungerLeft <= dt * 1.5, "hunger only when it did not eat");
                else if (g->causeOfDeath.starts_with("Died after eating")) check(g->sex == Sex::Female && b.isAdult() && g->fruitsEaten == rules.female_max_fruits, "only females die after their last fruit");
                else if (g->sex == Sex::Male) ++fathers, check(b.state == State::Mating, "a father dies after mating");
            }
            if (g->isAdult() && !b.isAdult()) {
                ++events["grown up"];
                (g->sex == Sex::Male ? raised[b.mother].first : raised[b.mother].second) = true;
                check(std::abs(time - before.bornAt - rules.growth_time) < 0.3, "duration of the growth");
            }
            if (b.isAdult() && g->isAlive() && g->hungerLeft > b.hungerLeft) {
                ++events[g->sex == Sex::Male ? "meals of males" : "meals of females"];
                // The one who is fed may live its own step after the meal.
                const double full = g->sex == Sex::Male ? rules.male_hunger_delay : rules.female_hunger_delay;
                check(g->fruitsEaten == b.fruitsEaten + 1, "each meal is counted");
                check(g->hungerLeft <= full && g->hungerLeft > full - dt * 1.5, "a meal resets hunger");
            }
            if (b.isAlive() && g->isAdult() && g->sex == Sex::Female) motherDeaths[id] = g->causeOfDeath == "Died after raising a son and a daughter";
            if (g->isAlive() && g->isAdult() && g->sex == Sex::Female) check(g->fruitsEaten <= rules.female_max_fruits, "no fruit after the last one");
            // Not from a tree if her child has just brought her a fruit.
            const bool fedByChild = std::any_of(present.begin(), present.end(), [&](const auto& o) {
                const auto child = childrenBringing.find(o.first);
                return child != childrenBringing.end() && child->second == id && o.second->state == State::GrowingUp;
            });
            if (g->state == State::Eating && b.state == State::GoingToFood && !fedByChild) ++meals;
            if (g->state == State::PickingFruit && b.state != State::PickingFruit) ++meals;
            if (g->follows && !b.follows) ++events["females that follow a male without fruit"];
            if (g->state == State::Feeding && b.state != State::Feeding) {
                ++events["couples"];
                check(b.carriesFruit, "a male brings a fruit");
                check(present.count(g->partner) && present[g->partner]->state == State::BeingFed, "she eats while he feeds her");
            }
            if (g->state == State::BeingFed || (g->state == State::Mating && g->sex == Sex::Female))
                check(std::any_of(present.begin(), present.end(), [&](const auto& o) { return o.second->partner == id && o.second->isAlive(); }), "she is not left waiting");
            if (b.state == State::BringingFruit && g->state == State::GrowingUp && !b.isAdult() && !g->isAdult()) ++events["fruits brought to a mother"];
            if (g->isAlive() && !g->isAdult() && present.count(g->mother) && present[g->mother]->isAlive()) {
                childTime += dt;
                if (length(g->position - present[g->mother]->position) > rules.child_range * 2) farFromMother += dt;
            }
            before.g = *g;
        }
        for (const auto& [id, died] : motherDeaths) {
            const auto [son, daughter] = raised.count(id) ? raised[id] : std::pair{false, false};
            const bool otherCause = !died && !present[id]->isAlive();
            check(otherCause || died == (son && daughter), "a mother dies when her son and daughter are adults, and only then");
            if ((son || daughter) && present[id]->isAlive()) ++events["mothers that live on"];
        }
        check(ripe - left == meals, "each fruit taken is eaten or carried");
        check(births <= rules.max_children * fathers, "number of children");
        for (auto it = known.begin(); it != known.end();) {
            if (present.count(it->first)) { ++it; continue; }
            check(!it->second.g.isAlive(), "only the dead disappear");
            it = known.erase(it);
        }
    }

    std::printf("seed %d, %d minutes: %zu alive, slowest update %.1f ms, children far from their mother %.1f %% of the time\n",
                p.terrain.seed, minutes, troop.count(), slowest, childTime > 0 ? 100 * farFromMother / childTime : 0);
    for (const auto& [name, count] : events) std::printf("  %4d %s\n", count, name.c_str());
    for (const auto& [name, count] : violations) std::printf("  VIOLATION %s: %d\n", name.c_str(), count);
    const bool ok = violations.empty() && events["meals of males"] > 0;
    std::puts(ok ? "all checks passed" : "FAILED");
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
