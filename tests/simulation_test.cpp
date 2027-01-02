// Checks the common base of the creatures and the jumps of the camera, without a window.
#include <cstdio>
#include <cstdlib>
#include <set>

#include "backend/Simulation.hpp"
#include "frontend/Camera.hpp"

static int failures = 0;
#define CHECK(condition)                                               \
    do {                                                               \
        if (!(condition)) {                                            \
            std::printf("FAILED line %d: %s\n", __LINE__, #condition); \
            ++failures;                                                \
        }                                                              \
    } while (0)

int main(int argc, char** argv) {
    if (argc < 2) return std::puts("usage: simulation_test parameters.json"), 2;
    Parameters p = loadParameters(argv[1]);
    if (argc > 2) p.terrain.seed = std::atoi(argv[2]);

    // The grid finds exactly the same creatures as a search through all of them.
    {
        Random random(1);
        CreatureGrid grid(1000);
        std::vector<Vec3> all;
        for (int i = 0; i < 500; ++i) {  // some are outside of the grid
            all.push_back({random.range(-600, 600), 0, random.range(-600, 600)});
            grid.add({Kind::Bird, all.back(), {float(i % 7), 0, 0}});
        }
        CHECK(grid.fastest() == 6);
        for (int i = 0; i < 300; ++i) {
            const Vec3 center{random.range(-600, 600), 0, random.range(-600, 600)};
            const float radius = random.range(1, 150);
            int expected = 0, found = 0;
            for (const Vec3 v : all) expected += (v.x - center.x) * (v.x - center.x) + (v.z - center.z) * (v.z - center.z) <= radius * radius;
            grid.visitNear(center, radius, [&](const Sighting&) { ++found; });
            CHECK(found == expected);
        }
        grid.clear();
        grid.visitNear({}, 1000, [&](const Sighting&) { CHECK(!"the grid was cleared"); });
    }

    // Decisions keep their pace at any frame rate, and account for all the time spent.
    for (const float dt : {1 / 200.0f, 1 / 60.0f, 1 / 30.0f}) {
        Random random(2);
        DecisionClock clock(8, random);
        int decisions = 0;
        float counted = 0;
        for (int i = 0; i < int(20 / dt); ++i)
            if (const float elapsed = clock.due(dt)) ++decisions, counted += elapsed;
        CHECK(std::abs(decisions - 160) <= 2);
        CHECK(std::abs(counted - 20) < 0.3f);
    }

    // Requested changes happen when applied, not before.
    {
        World world(p);
        Actions actions;
        CHECK(actions.cutTree(world.forest, 3));
        CHECK(!actions.cutTree(world.forest, 3));  // somebody else was faster
        CHECK(world.forest.trees()[3].standing);
        actions.apply(world);
        CHECK(!world.forest.trees()[3].standing);
    }

    // The census remembers the last minutes without growing, at the right moments.
    {
        struct Clock : Species {
            int seconds = 0;
            std::string name() const override { return "Clock"; }
            size_t count() const override { return size_t(seconds); }
            void update(float, const Frame&) override {}
            void addTo(CreatureGrid&) const override {}
            size_t groupCount() const override { return 0; }
            Vec3 groupPosition(size_t) const override { return {}; }
        } clock;
        Census census(2, 100);
        for (int i = 0; i < 1000 * 8; ++i) {
            clock.seconds = i / 8;
            census.update(i == 0 ? 0 : 0.125, {&clock});
            CHECK(census.series().size() == 1 && census.series()[0].counts.size() <= 52);
            CHECK(census.firstTime() <= census.start() && census.start() < census.firstTime() + census.interval());
            const auto& one = census.series()[0];
            if (i == 50 * 8) CHECK(census.start() == 0 && one.counts.size() == 26 && census.at(one, 0) == 0);  // not full yet
        }
        const auto& series = census.series()[0];
        for (size_t i = 0; i < series.counts.size(); ++i)
            CHECK(std::abs(series.counts[i] - census.firstTime() - double(i) * census.interval()) <= 1);
        CHECK(std::abs(census.start() - 899.875) < 0.01);
        CHECK(census.at(series, census.time()) >= 998);
        CHECK(std::abs(census.at(series, 950) - 950) <= 1);
        CHECK(std::abs(census.at(series, census.start()) - 899) <= 1);
    }

    // Turning around gorillas: a full turn, the creature always in view, never inside anything.
    {
        Parameters q = p;
        q.birds.flock_count = 0;
        q.humans.initial_males = q.humans.initial_females = 0;  // no fights
        Simulation simulation(q);
        const World& world = simulation.world();
        const Gorillas& gorillas = simulation.gorillas();
        Camera camera(q.camera, world);
        const float dt = 1 / 60.0f;
        int id = -1, frames = 0, outOfView = 0, behindHill = 0, jumps = 0;
        float closest = 1000, farthest = 0;
        std::set<int> visited;
        for (int turn = 0; turn < 40; ++turn) {
            id = Simulation::next(gorillas, id).id;
            CHECK(id > 0);
            visited.insert(id);
            Vec3 target = *gorillas.positionOf(id);
            camera.lookAt(target, world);
            const float direction = turn % 2 ? 1 : -1;
            float turned = 0, yaw = camera.yaw();
            for (int frame = 0; frame < 60 * 12 && std::abs(turned) < 2 * kPi; ++frame) {
                const Vec3 eye = camera.position();
                camera.update({0, 0, 0, direction}, dt, world, true);
                CHECK(camera.yaw() == yaw);
                simulation.update(dt, camera.position(), camera.velocity());
                const auto place = gorillas.positionOf(id);
                if (!place) break;
                camera.follow(*place - target, *place, world);
                target = *place;
                turned += std::remainder(camera.yaw() - yaw, 2 * kPi);
                yaw = camera.yaw();
                ++frames;
                CHECK(world.isFree(camera.position(), q.camera.collision_radius));
                const Vec3 to = target - camera.position();
                outOfView += dot(normalize(to), camera.viewDirection()) < 0.99f;
                behindHill += world.groundHides(camera.position(), target);
                closest = std::min(closest, length(to));
                farthest = std::max(farthest, length(to));
                jumps += length(camera.position() - eye) > 2;
            }
            CHECK(std::abs(turned) > 6 || !gorillas.positionOf(id));
        }
        std::printf("40 turns around gorillas: out of view %d and behind a hill %d of %d frames, from %.1f to %.1f m, %d jumps\n", outOfView, behindHill, frames, closest, farthest, jumps);
        CHECK(int(visited.size()) >= q.gorillas.initial_males + q.gorillas.initial_females);  // and births
        CHECK(outOfView * 100 <= frames && farthest < q.camera.jump_distance * 2 && jumps <= 40);
        // The view stays locked whatever the other keys and the wheel do.
        for (const CameraInput input : {CameraInput{0, 0, 1, 0}, CameraInput{0, 0, -1, 0}, CameraInput{0, 1, 0, 0}, CameraInput{0, -1, 1, 1}, CameraInput{}}) {
            id = Simulation::next(gorillas, id).id;
            Vec3 target = *gorillas.positionOf(id);
            camera.lookAt(target, world);
            const Vec3 from = camera.position();
            float offCenter = 0;
            for (int frame = 0; frame < 180; ++frame) {
                if (!input.moves() && frame % 10 == 0) camera.zoomTo(target, frame < 90 ? -1 : 3);
                camera.update(input, dt, world, true);
                simulation.update(dt, camera.position(), camera.velocity());
                const Vec3 place = gorillas.positionOf(id).value_or(target);
                camera.follow(place - target, place, world);
                target = place;
                offCenter = std::max(offCenter, 1 - dot(normalize(target - camera.position()), camera.viewDirection()));
                CHECK(world.isFree(camera.position(), q.camera.collision_radius));
            }
            CHECK(offCenter < 0.001f);
            if (input.up > 0) CHECK(camera.position().y > from.y + 20);
            if (!input.moves()) CHECK(length(target - camera.position()) < 14);
        }
        // Selected at the edge of the view: turns to it smoothly.
        {
            camera.update({}, dt, world);
            const Vec3 target = camera.position() + Vec3{std::sin(camera.yaw() + 0.4f), -0.1f, -std::cos(camera.yaw() + 0.4f)} * 60;
            float yaw = camera.yaw(), largest = 0;
            for (int i = 0; i < 90; ++i) {
                camera.update({}, dt, world, true);
                camera.follow({}, target, world);
                largest = std::max(largest, std::abs(std::remainder(camera.yaw() - yaw, 2 * kPi)));
                yaw = camera.yaw();
            }
            CHECK(largest < 0.1f && dot(normalize(target - camera.position()), camera.viewDirection()) > 0.999f);
        }
        // Freed, it looks ahead again, and turns on itself.
        for (int i = 0; i < 120; ++i) camera.update({}, dt, world);
        CHECK(std::abs(camera.viewDirection().y - std::sin(radians(q.camera.pitch_degrees))) < 0.01f);
        const Vec3 eye = camera.position();
        const float before = camera.yaw();
        for (int i = 0; i < 30; ++i) camera.update({0, 0, 0, 1}, dt, world);
        CHECK(length(camera.position() - eye) < 0.01f && std::abs(camera.yaw() - before) > 0.1f);
    }

    // Jumping to every flock, at various moments: never inside anything, always in view.
    {
        Simulation simulation(p);
        Camera camera(p.camera, simulation.world());
        std::set<float> places;
        const int groups = p.birds.flock_count + p.gorillas.initial_males + p.gorillas.initial_females + p.humans.initial_males + p.humans.initial_females + p.goats.initial_males + p.goats.initial_females + p.rabbits.initial_males + p.rabbits.initial_females;
        int jumps = 0, hidden = 0;
        for (int frame = 0; frame < 60 * 60; ++frame) {
            camera.update({}, 1 / 60.0f, simulation.world());
            simulation.update(1 / 60.0f, camera.position(), camera.velocity());
            if (frame % 20 != 0) continue;
            const auto target = simulation.nextCreature();
            CHECK(target.has_value());
            if (!target) break;
            if (jumps < groups) places.insert(target->position.x);
            camera.lookAt(target->position, simulation.world());
            ++jumps;
            CHECK(simulation.world().isFree(camera.position(), p.camera.collision_radius));
            CHECK(length(camera.velocity()) == 0);  // a jump is not a fast approach
            const Vec3 to = target->position - camera.position();
            hidden += dot(normalize(to), camera.viewDirection()) < 0.9f;
        }
        std::printf("%d jumps, creature out of the middle of the view after %d\n", jumps, hidden);
        CHECK(int(places.size()) * 10 >= groups * 9);  // births during the tour move the others in the list
        CHECK(hidden * 20 <= jumps);
        const auto& series = simulation.census().series();
        CHECK(series.size() == 13 && series[3].species == "Birds");
        CHECK(series[0].counts[0] == p.gorillas.initial_males && series[1].counts[0] == p.gorillas.initial_females);
        CHECK(size_t(series[0].now + series[1].now + series[2].now) == simulation.gorillas().count());
        CHECK(std::abs(simulation.census().time() - 60) < 0.1);
        const auto timings = simulation.takeTimings();
        CHECK(timings.size() == 5 && timings[1].count >= size_t(p.birds.flock_count * p.birds.min_per_flock));
        for (const auto& t : timings) std::printf("%s: %zu, %.3f ms per frame\n", t.name.c_str(), t.count, t.milliseconds);
    }

    std::puts(failures ? "FAILED" : "all checks passed");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
