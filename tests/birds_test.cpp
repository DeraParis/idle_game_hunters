// Checks the behaviour of the birds, without a window.
#include <cstdio>
#include <cstdlib>
#include <set>

#include "creatures/Birds.hpp"

static int failures = 0;
#define CHECK(condition)                                               \
    do {                                                               \
        if (!(condition)) {                                            \
            std::printf("FAILED line %d: %s\n", __LINE__, #condition); \
            ++failures;                                                \
        }                                                              \
    } while (0)

// Runs the birds alone, with the given frightening creatures.
struct Runner {
    World& world;
    CreatureGrid grid{world.terrain.size()};
    Actions actions;
    void update(Birds& birds, float dt, const std::vector<Sighting>& threats = {}) {
        grid.clear();
        birds.addTo(grid);
        for (const Sighting& threat : threats) grid.add(threat);
        birds.update(dt, {world, grid, actions, {}});
    }
};

using State = Bird::State;
static constexpr float kStep = 1 / 30.0f;

static int count(const Flock& flock, State state) {
    int n = 0;
    for (const Bird& bird : flock.birds) n += bird.state == state;
    return n;
}

static Vec3 centerOf(const Flock& flock) {
    Vec3 sum;
    for (const Bird& bird : flock.birds) sum += bird.position;
    return sum * (1 / float(flock.birds.size()));
}

// Lets time pass until some flock is entirely perched; returns its index, or -1.
static int waitForRest(Birds& birds, Runner& runner) {
    for (int i = 0; i < 30 * 300; ++i) {
        runner.update(birds, kStep);
        for (size_t f = 0; f < birds.flocks().size(); ++f)
            if (count(birds.flocks()[f], State::Perched) == int(birds.flocks()[f].birds.size())) return int(f);
    }
    return -1;
}

int main(int argc, char** argv) {
    if (argc < 2) return std::puts("usage: birds_test parameters.json"), 2;
    Parameters p = loadParameters(argv[1]);
    p.birds.camera_is_threat = true;
    World world(p);
    Runner runner{world};

    // Flock sizes.
    {
        Parameters many = p;
        many.birds.flock_count = 300;
        const Birds birds(many, world);
        std::set<size_t> sizes;
        for (const Flock& flock : birds.flocks()) sizes.insert(flock.birds.size());
        CHECK(int(*sizes.begin()) == p.birds.min_per_flock);
        CHECK(int(*sizes.rbegin()) == p.birds.max_per_flock);
    }

    // Five undisturbed minutes.
    {
        Birds birds(p, world);
        std::vector<int> rests(birds.flocks().size()), departures(birds.flocks().size());
        std::vector<bool> resting(birds.flocks().size());
        double spread = 0, nearest = 0, order = 0;
        float highest = 0;
        int slow = 0, samples = 0, slowLandings = 0;
        for (int i = 0; i < 30 * 300; ++i) {
            runner.update(birds, kStep);
            for (size_t f = 0; f < birds.flocks().size(); ++f) {
                const Flock& flock = birds.flocks()[f];
                const int n = int(flock.birds.size());
                for (const Bird& b : flock.birds) {
                    CHECK(std::isfinite(b.position.x + b.position.y + b.position.z));
                    CHECK(b.position.y <= birds.ceiling() + 1e-3f);
                    highest = std::max(highest, b.position.y);
                    slow += b.state == State::Flying && b.stateTime > 2 && length(b.velocity) < p.birds.min_speed * 0.5f;
                    CHECK(b.position.y > world.terrain.height(b.position.x, b.position.z));
                    CHECK(std::hypot(b.position.x, b.position.z) < p.terrain.island_radius * 1.3f);
                    if (b.state == State::Flying && b.stateTime > 1)
                        CHECK(world.isFree(b.position, 0.25f));
                    if (b.state == State::Landing && b.stateTime > 25) ++slowLandings;
                    CHECK(b.state != State::Landing || b.stateTime < 35);
                    if (failures > 20) return EXIT_FAILURE;
                }
                if (!resting[f] && count(flock, State::Perched) == n) resting[f] = true, ++rests[f];
                if (resting[f] && count(flock, State::Flying) == n) resting[f] = false, ++departures[f];
                bool cruising = i % 30 == 0;
                for (const Bird& b : flock.birds) cruising = cruising && b.state == State::Flying && b.stateTime > 10;
                if (!cruising) continue;
                const Vec3 center = centerOf(flock);
                Vec3 heading;
                double r = 0, gap = 0;
                for (const Bird& b : flock.birds) {
                    r += length(b.position - center) / n;
                    heading += normalize(b.velocity) * (1 / float(n));
                    float closest = 1e9f;
                    for (const Bird& o : flock.birds)
                        if (&o != &b) closest = std::min(closest, length(o.position - b.position));
                    gap += closest / n;
                }
                spread += r, nearest += gap, order += length(heading), ++samples;
            }
        }
        spread /= samples, nearest /= samples, order /= samples;
        int totalRests = 0, totalDepartures = 0;
        for (const int n : rests) totalRests += n;
        for (const int n : departures) totalDepartures += n;
        std::printf("cruising: %.1f m from the center, %.1f m to the nearest bird, alignment %.2f\n", spread, nearest, order);
        std::printf("%d landings, %d spontaneous departures, %d frames of slow landing\n", totalRests, totalDepartures, slowLandings);
        std::printf("highest bird %.1f m, ceiling %.1f m, %d stalled bird frames\n", highest, birds.ceiling(), slow);
        CHECK(std::abs(birds.ceiling() - p.terrain.sea_level - p.mountains.height * 2 / 3) < 0.1f);
        CHECK(slow < 100);
        CHECK(spread < 12);
        CHECK(nearest > 0.8);
        CHECK(order > 0.8);
        CHECK(totalRests >= int(rests.size()));
        CHECK(totalDepartures > 0);
    }

    // Threats. Birds never get bored here, so that only the threat makes them leave.
    p.birds.takeoff_chance_per_second = 0;
    {
        Birds birds(p, world);
        const int f = waitForRest(birds, runner);
        CHECK(f >= 0);
        if (f < 0) return EXIT_FAILURE;
        const Flock& flock = birds.flocks()[size_t(f)];
        const int n = int(flock.birds.size());
        for (const Bird& b : flock.birds) {
            const Tree& tree = world.forest.trees()[size_t(b.tree)];
            CHECK(tree.standing && std::hypot(b.perch.x - tree.position.x, b.perch.z - tree.position.z) <= tree.boundingRadius);
        }
        const Vec3 center = centerOf(flock);
        const auto pass = [&](float seconds, const Sighting& threat) {
            for (int i = 0; i < int(seconds * 30); ++i) {
                runner.update(birds, kStep, {threat});
                for (const Bird& b : flock.birds) CHECK(b.position.y <= birds.ceiling() + 1e-3f);
            }
        };
        // In front of the outermost bird, inside the alarm distance but not in the panic one.
        Vec3 outermost = flock.birds[0].position;
        for (const Bird& b : flock.birds)
            if (b.position.x > outermost.x) outermost = b.position;
        const Vec3 close = outermost + Vec3{p.birds.threat_distance * 0.85f, 0, 0};
        pass(20, {Kind::Camera, close, {0, 0, 0}});
        CHECK(count(flock, State::Perched) == n);  // standing still nearby
        pass(5, {Kind::Camera, close, {5, 0, 0}});
        CHECK(count(flock, State::Perched) == n);  // walking away
        pass(3, {Kind::Camera, close, {-5, 0, 0}});
        CHECK(count(flock, State::Flying) == n);   // approaching: everybody leaves
        CHECK(length(centerOf(flock) - close) > length(center - close));
    }

    // Felling the tree of one bird makes the flock leave.
    {
        Birds birds(p, world);
        const int f = waitForRest(birds, runner);
        const Flock& flock = birds.flocks()[size_t(f)];
        CHECK(world.forest.cut(flock.birds[0].tree));
        for (int i = 0; i < 90; ++i) runner.update(birds, kStep);
        CHECK(count(flock, State::Flying) == int(flock.birds.size()));
    }

    std::puts(failures ? "FAILED" : "all checks passed");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
