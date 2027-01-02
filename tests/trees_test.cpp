// Checks the life of the fruits, clicking on trees and zooming, without a window.
#include <cstdio>
#include <cstdlib>

#include "frontend/Camera.hpp"

static int failures = 0;
#define CHECK(condition)                                               \
    do {                                                               \
        if (!(condition)) {                                            \
            std::printf("FAILED line %d: %s\n", __LINE__, #condition); \
            if (++failures > 20) return EXIT_FAILURE;                  \
        }                                                              \
    } while (0)

int main(int argc, char** argv) {
    if (argc < 2) return std::puts("usage: trees_test parameters.json"), 2;
    Parameters p = loadParameters(argv[1]);
    if (argc > 2) p.terrain.seed = std::atoi(argv[2]);
    World world(p);
    Forest& forest = world.forest;

    // The plain trees form woods, with open ground between them, and leave room to the fruit trees.
    {
        const auto plainNear = [&](Vec3 place, float reach) {
            int count = 0;
            forest.visitNear(place.x, place.z, reach, [&](const Tree& t) { count += !t.bearsFruit && length(flat(t.position) - flat(place)) < reach; });
            return count;
        };
        double aroundTrees = 0, aroundPlaces = 0;
        int plain = 0, places = 0, open = 0;
        for (const Tree& tree : forest.trees()) {
            if (tree.bearsFruit) CHECK(plainNear(tree.position, p.trees.fruit_tree_clearing * 0.999f) == 0);
            else aroundTrees += plainNear(tree.position, 20) - 1, ++plain;
        }
        Random random(1);
        while (places < 4000) {
            const float half = p.terrain.size / 2, x = random.range(-half, half), z = random.range(-half, half), y = world.terrain.height(x, z);
            if (y < p.trees.min_height_above_sea || y > p.trees.max_height_above_sea || world.terrain.slopeDegrees(x, z) > p.trees.max_slope_degrees || world.terrain.riverDistance(x, z) < p.trees.river_clearance) continue;
            const int count = plainNear({x, y, z}, 20);
            aroundPlaces += count, open += count == 0, ++places;
        }
        aroundTrees /= plain, aroundPlaces /= places;
        std::printf("plain trees within 20 m: %.1f around a plain tree, %.1f around any place; %d %% of the places have none\n", aroundTrees, aroundPlaces, open * 100 / places);
        CHECK(aroundTrees > 1.4 * aroundPlaces);
        CHECK(open * 100 > 10 * places && open * 100 < 70 * places);
    }

    // Each fruit lives and grows back in the given times; the capacity never changes.
    {
        const std::vector<Tree>& trees = forest.trees();
        constexpr double kStep = 0.5;
        struct Watch {
            bool ripe = true;
            double since = -1;  // time of the last change, once one was seen
        };
        std::vector<std::vector<Watch>> watches;
        for (const Tree& tree : trees) {
            watches.emplace_back(tree.fruits.size());
            CHECK(tree.ripeFruits() == int(tree.fruits.size()));
        }
        int falls = 0, births = 0, fewest = 1 << 30;
        for (double time = kStep; time < 1500; time += kStep) {
            forest.update(kStep);
            int ripe = 0;
            for (size_t t = 0; t < trees.size(); ++t) {
                const Tree& tree = trees[t];
                CHECK(tree.fruits.size() == watches[t].size());
                ripe += tree.ripeFruits();
                for (size_t f = 0; f < tree.fruits.size(); ++f) {
                    const Fruit& fruit = tree.fruits[f];
                    const double left = forest.timeLeft(fruit);
                    CHECK(left > 0 && left <= (fruit.ripe ? p.fruits.life_seconds : p.fruits.regrow_seconds));
                    Watch& watch = watches[t][f];
                    if (fruit.ripe == watch.ripe) continue;
                    watch.ripe = fruit.ripe;
                    (fruit.ripe ? births : falls)++;
                    const double lasted = time - watch.since;
                    if (watch.since >= 0)
                        CHECK(std::abs(lasted - (fruit.ripe ? p.fruits.regrow_seconds : p.fruits.life_seconds)) <= kStep);
                    else
                        CHECK(!fruit.ripe && time <= p.fruits.life_seconds + kStep);
                    watch.since = time;
                }
            }
            fewest = std::min(fewest, ripe);
        }
        std::printf("%d fruits fell, %d grew back, never fewer than %d on the island\n", falls, births, fewest);
        CHECK(falls > 0 && births > 0 && fewest > 0);
    }

    // A fruit that is taken grows back after the same time, whenever it had to fall.
    {
        const Tree& tree = *std::find_if(forest.trees().begin(), forest.trees().end(), [](const Tree& t) { return t.ripeFruits() >= 2; });
        const int before = tree.ripeFruits();
        const auto fruits = tree.fruits;
        CHECK(forest.takeFruit(tree.id));
        CHECK(tree.ripeFruits() == before - 1);
        size_t taken = 0;
        while (tree.fruits[taken].ripe == fruits[taken].ripe) ++taken;
        for (int i = 0; i < int(p.fruits.regrow_seconds) - 1; ++i) {
            forest.update(1);
            CHECK(!tree.fruits[taken].ripe);
        }
        forest.update(1.5);
        CHECK(tree.fruits[taken].ripe);
        for (int i = 0; i < 100; ++i) forest.takeFruit(tree.id);
        CHECK(tree.ripeFruits() == 0 && !forest.takeFruit(tree.id));
    }

    // Clicking on a tree that is in full view gives this tree.
    {
        int clicks = 0, others = 0;
        for (const Tree& tree : forest.trees()) {
            const TreePart& part = tree.parts.back();
            const Vec3 middle = part.position + Vec3{0, part.shape == PartShape::Blob ? 0 : part.scale.y * 0.3f, 0};
            const Vec3 eye = middle + Vec3{15, 25, 20}, direction = normalize(middle - eye);
            if (!world.isFree(eye, 0.5f)) continue;
            ++clicks;
            const int id = world.pickTree(eye, direction, 1000);
            CHECK(id >= 0 || world.rayToGround(eye, direction, 1000) < length(middle - eye));
            others += id != tree.id;  // another tree or a hill may stand in between
        }
        std::printf("%d clicks, something else in front %d times\n", clicks, others);
        CHECK(clicks > 1000 && others * 5 < clicks);

        const Tree& tree = forest.trees()[0];
        const Vec3 above = tree.position + Vec3{0, 60, 0};
        CHECK(world.pickTree(above, {0, -1, 0}, 1000) == tree.id);
        CHECK(world.pickTree(above, {0, 1, 0}, 1000) == -1);  // the sky
        const Vec3 below = tree.position - Vec3{0, 5, 0};
        CHECK(world.pickTree(below, {0, 1, 0}, 1000) == -1);  // hidden by the ground
        CHECK(std::abs(world.rayToGround(above, {0, -1, 0}, 1000) - 60) < 0.05f);
        forest.cut(tree.id);
        CHECK(world.pickTree(above, {0, -1, 0}, 1000) != tree.id);
    }

    // Zooming comes closer to the point under the mouse, and never enters anything.
    {
        Camera camera(p.camera, world);
        const float aspect = 16 / 9.0f, x = 0.4f, y = -0.5f, radius = p.camera.collision_radius;
        const Vec3 center = camera.viewDirection();
        const Vec3 middle = camera.ray(0, 0, aspect);
        CHECK(length(center - middle) < 1e-4f);
        CHECK(camera.ray(0.5f, 0, aspect).x > middle.x && camera.ray(0, 0.5f, aspect).y > middle.y);

        const Vec3 start = camera.position(), direction = camera.ray(x, y, aspect);
        const Vec3 target = start + direction * world.rayToGround(start, direction, 1000);
        const auto turnWheel = [&](float notches) {
            camera.zoom(notches, x, y, aspect, world);
            for (int i = 0; i < 60; ++i) {
                camera.update({}, 1 / 60.0f, world);
                if (!world.isFree(camera.position(), radius)) ++failures;
            }
        };
        turnWheel(1);
        const float first = length(target - camera.position());
        CHECK(first < length(target - start) * 0.9f);
        CHECK(length(cross(camera.position() - start, direction)) < 0.1f);  // in a straight line
        for (int i = 0; i < 40; ++i) turnWheel(1);
        // Down to the ground, unless a tree is in the way.
        Vec3 position = camera.position();
        const bool atTree = world.forest.pushOut(position, radius + 0.1f);
        std::printf("zoom: from %.0f m to %.1f m, stopped by %s\n", length(target - start),
                    length(target - position), atTree ? "a tree" : "the ground");
        CHECK(atTree || length(target - position) < 12);
        for (int i = 0; i < 40; ++i) turnWheel(-1);
        CHECK(length(target - camera.position()) > length(target - start));
        CHECK(camera.position().y <= p.camera.max_altitude + 0.01f);
    }

    std::puts(failures ? "FAILED" : "all checks passed");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
