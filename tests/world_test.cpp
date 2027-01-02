// Checks the generated world and the colliders, without a window.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <set>

#include "backend/ViewField.hpp"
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
    if (argc < 2) return std::puts("usage: world_test parameters.json"), 2;
    Parameters p = loadParameters(argv[1]);
    if (argc > 2) p.terrain.seed = std::atoi(argv[2]);
    World world(p);
    const float radius = p.camera.collision_radius;

    // A sphere never ends inside a collider, wherever it moves: near the ground, among the trees,
    // against houses on any slope, or in the open sky, which has a shortcut.
    {
        World built(p);
        Random random(11);
        const float half = built.terrain.size() / 2;
        const auto anywhere = [&](float up) {
            const float x = random.range(-half, half), z = random.range(-half, half);
            return Vec3{x, built.terrain.height(x, z) + up, z};
        };
        for (int i = 0; i < 300; ++i) built.houses.push_back({i + 1, anywhere(0), random.range(0, 6), HouseState::Built, 5});
        int moved = 0, clipped = 0;
        for (int i = 0; i < 400000; ++i) {
            Vec3 from = anywhere(random.range(0.3f, 14));
            if (i % 2) {  // around a house
                const Vec3 house = built.houses[size_t(i / 2) % built.houses.size()].position;
                from = house + Vec3{random.range(-6, 6), random.range(0, 7), random.range(-6, 6)};
            }
            if (!built.isFree(from, 0.3f)) continue;
            const Vec3 step{random.range(-0.9f, 0.9f), random.range(-0.9f, 0.9f), random.range(-0.9f, 0.9f)};
            ++moved;
            clipped += !built.isFree(built.moveSphere(from, step, 0.3f), 0.3f);
        }
        std::printf("%d moves of a small sphere, %d into a collider\n", moved, clipped);
        // A click finds the nearest house, from any side, and only those in front.
        built.houses = {{1, {0, 50, 0}, 0.4f, HouseState::Built, 5}, {2, {0, 50, -20}, 0, HouseState::BeingBuilt, 1}};
        const auto pick = [&](Vec3 from, Vec3 to, float distance = 1000) { return built.pickHouse(from, normalize(to - from), distance); };
        CHECK(pick({0, 52, 30}, {0, 51, 0}) == 1);
        CHECK(pick({0, 52, -50}, {0, 51, -20}) == 2);
        CHECK(pick({0, 90, 0}, {0, 50, 0}) == 1);
        CHECK(pick({30, 51, -20}, {0, 51, -20}) == 2);
        CHECK(pick({0, 53, 30}, {0, 53.5f, 0}) == 1);      // the roof
        CHECK(pick({30, 53, -20}, {0, 53, -20}) == -1);    // above the one that has no roof yet
        CHECK(pick({0, 52, 30}, {0, 52, 60}) == -1);       // behind
        CHECK(pick({0, 52, 30}, {0, 51, 0}, 10) == -1);    // something else is nearer
        CHECK(moved > 80000);
        CHECK(clipped == 0);
    }

    // A ray meets a tree exactly where a tiny sphere that follows it would touch the collider.
    {
        Random random(9);
        int met = 0, wrong = 0;
        for (int i = 0; i < 20000; ++i) {
            const Tree& tree = world.forest.trees()[random.next() % world.forest.trees().size()];
            const auto around = [&](float r) { return tree.position + Vec3{random.range(-r, r), random.range(0, tree.top - tree.position.y), random.range(-r, r)}; };
            const Vec3 from = around(8), direction = normalize(around(tree.boundingRadius) - from);
            const auto touches = [&](float d) { Vec3 q = from + direction * d; return world.forest.pushOut(q, 0.002f); };
            const float d = world.forest.distanceTo(tree, from, direction, 30);
            const int first = world.forest.pick(from, direction, 30);
            if (first != tree.id || d <= 0.1f) continue;  // fruits have no collider: they are skipped below
            const Vec3 q = from + direction * d;
            bool onFruit = false;
            for (const Fruit& f : tree.fruits) onFruit = onFruit || length(q - f.position) < p.fruits.radius + 0.01f;
            if (onFruit) continue;
            ++met;
            wrong += touches(d - 0.05f) && touches(d - 0.1f);  // it was already inside before
            wrong += !touches(d) && !touches(d + 0.001f);      // or there is nothing there
        }
        std::printf("%d rays that meet a tree, %d at the wrong place\n", met, wrong);
        CHECK(met > 5000);
        CHECK(wrong < met / 200);  // rays that only graze the surface
    }

    // The field of view that is drawn follows the rule of the creatures' eyes.
    {
        Random random(5);
        ViewField field;
        int points = 0, wrong = 0, hidden = 0, behindTrees = 0;
        double milliseconds = 0;
        constexpr int kFields = 300;
        for (int i = 0; i < kFields; ++i) {
            const Vec2 place = world.paths.mainLand()[random.next() % world.paths.mainLand().size()];
            const Sight sight{{place.x, world.terrain.height(place.x, place.z) + 1.7f, place.z}, random.range(-3, 3),
                              radians(p.creatures.view_angle), p.creatures.view_distance};
            const auto start = std::chrono::steady_clock::now();
            field.update(sight, world);
            milliseconds += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            for (size_t k = 0; k < field.points().size(); k += 7) {
                const auto& point = field.points()[k];
                const Vec3 q = point.position, body{q.x, std::max(world.terrain.height(q.x, q.z), q.y - 0.8f) + 1.2f, q.z};
                const Vec2 offset = flat(q) - place;
                CHECK(length(offset) < sight.distance + 0.1f);
                CHECK(dot(offset * (1 / length(offset)), directionOf(sight.yaw)) > std::cos(sight.angle / 2) - 0.001f);
                const bool byTree = world.forest.hides(sight.eyes, body, -1), seen = !byTree && !world.groundHides(sight.eyes, body);
                ++points;
                hidden += !seen;
                behindTrees += byTree;
                wrong += seen != (point.seen > 0.5f);
            }
        }
        std::printf("field of view: %d points, %.1f %% hidden, %.1f %% by trees, %.2f %% differ from the rule, %.2f ms each\n", points,
                    100.0 * hidden / points, 100.0 * behindTrees / points, 100.0 * wrong / points, milliseconds / kFields);
        CHECK(behindTrees > points / 50);
        CHECK(wrong < points / 50);
    }

    // Content of the island.
    int fruitTrees = 0, plainTrees = 0;
    std::set<size_t> fruitCounts;
    for (const Tree& tree : world.forest.trees()) {
        (tree.bearsFruit ? fruitTrees : plainTrees)++;
        if (tree.bearsFruit) {
            fruitCounts.insert(tree.fruits.size());
            CHECK(int(tree.fruits.size()) >= p.fruits.min_per_tree);
            CHECK(int(tree.fruits.size()) <= p.fruits.max_per_tree);
        } else {
            CHECK(tree.fruits.empty());
        }
    }
    const auto& heights = world.terrain.heights();
    const float highest = *std::max_element(heights.begin(), heights.end());
    std::printf("%d plain trees, %d fruit trees, %zu rivers, highest point %.1f\n", plainTrees, fruitTrees,
                world.terrain.rivers().size(), highest);
    CHECK(p.terrain.varied_shapes ? plainTrees > p.trees.plain_tree_count / 4 && plainTrees <= p.trees.plain_tree_count : plainTrees == p.trees.plain_tree_count);
    CHECK(fruitTrees == p.trees.fruit_tree_count);
    CHECK(int(fruitCounts.size()) == p.fruits.max_per_tree - p.fruits.min_per_tree + 1);
    if (p.terrain.varied_shapes) CHECK(!world.terrain.rivers().empty());
    else CHECK(int(world.terrain.rivers().size()) == p.rivers.count);

    // Rivers go down to the sea and their bed is under water.
    for (const River& river : world.terrain.rivers()) {
        for (size_t i = 1; i < river.size(); ++i) CHECK(river[i].waterLevel <= river[i - 1].waterLevel + 1e-3f);
        for (const RiverPoint& q : river) CHECK(world.terrain.height(q.x, q.z) < q.waterLevel);
        CHECK(river.back().waterLevel < world.seaLevel + 0.1f);
    }

    // Fly around at random for a long time: never inside anything.
    {
        Random random(1);
        CameraParameters cp = p.camera;
        cp.max_distance_from_center = p.terrain.island_radius;
        Camera camera(cp, world);
        CameraInput input;
        int contacts = 0;
        for (int frame = 0; frame < 120000; ++frame) {
            if (frame % 90 == 0)
                input = {random.range(-0.3f, 1), random.range(-1, 1), random.range(-1, 0.6f), random.range(-1, 1)};
            camera.update(input, frame % 500 == 0 ? 0.1f : 1 / 60.0f, world);
            if (!world.isFree(camera.position(), radius)) { CHECK(!"camera inside a collider"); break; }
            contacts += !world.isFree(camera.position(), radius + 0.05f);
        }
        std::printf("random flight: in contact during %d of 120000 frames\n", contacts);
        CHECK(contacts > 1000);
    }

    // Every tree blocks a sphere aimed at its middle, until it is cut.
    for (const Tree& tree : world.forest.trees()) {
        const Vec3 above{tree.position.x, tree.top + radius + 1, tree.position.z};
        if (!world.isFree(above, radius)) continue;
        const Vec3 inside{tree.position.x, tree.position.y + (tree.top - tree.position.y) * 0.6f, tree.position.z};
        CHECK(!world.isFree(inside, 0.05f));
        const Vec3 reached = world.moveSphere(above, inside - above, radius);
        CHECK(world.isFree(reached, radius));
    }
    const Tree tree = world.forest.trees()[0];
    const Vec3 inside{tree.position.x, tree.position.y + (tree.top - tree.position.y) * 0.6f, tree.position.z};
    CHECK(world.forest.cut(tree.id));
    CHECK(!world.forest.cut(tree.id));
    CHECK(world.isFree(inside, 0.05f));

    // Controls: directions of movement and rotation.
    {
        CameraParameters cp = p.camera;
        const Vec2 land = world.paths.mainLand()[world.paths.mainLand().size() / 2];  // over the sea, the camera chooses its start
        cp.start_position = {land.x, 150, land.z};
        cp.start_yaw_degrees = 0;
        const Vec3 start = cp.start_position;
        const auto run = [&](CameraInput input) {
            Camera camera(cp, world);
            for (int i = 0; i < 30; ++i) camera.update(input, 1 / 60.0f, world);
            return camera;
        };
        CHECK(run({1, 0, 0, 0}).position().z < start.z - 1);
        CHECK(run({-1, 0, 0, 0}).position().z > start.z + 1);
        CHECK(run({0, 1, 0, 0}).position().x > start.x + 1);
        CHECK(run({0, -1, 0, 0}).position().x < start.x - 1);
        CHECK(run({0, 0, 1, 0}).position().y > 151);
        CHECK(run({0, 0, -1, 0}).position().y < 149);
        const Camera turned = run({0, 0, 0, 1});
        CHECK(turned.yaw() > 0.1f && turned.viewDirection().x > 0);
        CHECK(length(turned.position() - cp.start_position) < 1e-3f);
    }

    std::puts(failures ? "FAILED" : "all checks passed");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
