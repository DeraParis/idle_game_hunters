// Checks the islands that the seeds give: always the same for one seed, different for others, and good to live on.
#include <chrono>
#include <cstdio>
#include <vector>

#include "backend/World.hpp"

static int failures = 0;
#define CHECK(condition)                                               \
    do {                                                               \
        if (!(condition)) {                                            \
            std::printf("FAILED line %d: %s\n", __LINE__, #condition); \
            ++failures;                                                \
        }                                                              \
    } while (0)

static std::vector<bool> landOf(const Terrain& terrain, float seaLevel) {
    std::vector<bool> land;
    for (float z = -terrain.size() / 2; z < terrain.size() / 2; z += 10)
        for (float x = -terrain.size() / 2; x < terrain.size() / 2; x += 10) land.push_back(terrain.height(x, z) > seaLevel);
    return land;
}

// Part of the land of two islands that only one of them has.
static double difference(const std::vector<bool>& a, const std::vector<bool>& b) {
    int one = 0, any = 0;
    for (size_t i = 0; i < a.size(); ++i) one += a[i] != b[i], any += a[i] || b[i];
    return double(one) / any;
}

int main(int argc, char** argv) {
    if (argc < 2) return std::puts("usage: island_test parameters.json"), 2;
    Parameters p = loadParameters(argv[1]);
    p.terrain.varied_shapes = true;

    CHECK(seedOf("random") == 0 && seedOf("42") == 42);
    CHECK(seedOf("gorilla") > 0 && seedOf("gorilla") == seedOf("gorilla") && seedOf("gorilla") != seedOf("Gorilla"));
    for (const char* wrong : {"", "12345678901"}) {
        bool refused = false;
        try { seedOf(wrong); } catch (const std::exception&) { refused = true; }
        CHECK(refused);
    }

    p.terrain.seed = 12345;
    CHECK(Terrain(p).heights() == Terrain(p).heights());

    // The plans alone are quick: many of them.
    int poor = 0;
    constexpr int kPlans = 60;
    for (int seed = 1; seed <= kPlans; ++seed) {
        p.terrain.seed = seed * 7919;
        const float quality = IslandPlan(p).quality();
        poor += quality < 1;
        if (quality < 0.8f) std::printf("seed %d: quality %.2f\n", p.terrain.seed, quality), ++failures;
    }
    std::printf("%d plans, %d a little under the wanted quality\n", kPlans, poor);
    CHECK(poor <= kPlans / 10);

    std::vector<std::vector<bool>> lands;
    for (const int seed : {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 999999, 999999999}) {
        p.terrain.seed = seed;
        const auto start = std::chrono::steady_clock::now();
        const World world(p);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        const auto& heights = world.terrain.heights();
        const float highest = *std::max_element(heights.begin(), heights.end());
        const int n = world.terrain.verticesPerSide();
        bool edge = false;
        for (int i = 0; i < n; ++i)
            for (const Vec3 v : {world.terrain.vertex(i, 0), world.terrain.vertex(i, n - 1), world.terrain.vertex(0, i), world.terrain.vertex(n - 1, i)}) edge = edge || v.y > world.seaLevel;
        int fruitTrees = 0;
        for (const Tree& tree : world.forest.trees()) fruitTrees += tree.bearsFruit;
        const int plainTrees = int(world.forest.trees().size()) - fruitTrees;
        int land = 0;
        for (const float h : heights) land += h > world.seaLevel;
        const double onFoot = double(world.paths.mainLand().size()) * 9 / (double(land) * p.terrain.size * p.terrain.size / (double(n - 1) * (n - 1)));
        std::printf("seed %d: highest %.0f m, %zu rivers, %.0f %% of the land in one piece, %d + %d trees, %.0f ms\n", seed, highest,
                    world.terrain.rivers().size(), 100 * onFoot, plainTrees, fruitTrees, ms);
        // One island: every piece of land is connected to the others, by the land or by a river.
        const auto isLand = [&](size_t k) { const Vec3 v = world.terrain.vertex(int(k) % n, int(k) / n); return world.terrain.surface(v.x, v.z) > world.seaLevel; };
        const std::vector<bool> island = largestPiece(n, isLand);
        int isolated = 0;
        for (size_t k = 0; k < island.size(); ++k) isolated += isLand(k) && !island[k];
        if (isolated) std::printf("  %d m2 of isolated land\n", isolated);
        CHECK(isolated == 0);
        CHECK(!edge);
        CHECK(highest > p.colors.snow_height && highest < p.mountains.height + 15);
        CHECK(!world.terrain.rivers().empty());
        CHECK(onFoot > 0.5);
        CHECK(plainTrees > p.trees.plain_tree_count / 4 && plainTrees <= p.trees.plain_tree_count && fruitTrees == p.trees.fruit_tree_count);
        lands.push_back(landOf(world.terrain, world.seaLevel));
    }
    double least = 1, sum = 0;
    int pairs = 0;
    for (size_t a = 0; a < lands.size(); ++a)
        for (size_t b = 0; b < a; ++b, ++pairs) {
            const double d = difference(lands[a], lands[b]);
            least = std::min(least, d);
            sum += d;
        }
    std::printf("two islands differ by %.0f %% of their land on average, %.0f %% at least\n", 100 * sum / pairs, 100 * least);
    CHECK(least > 0.15);
    std::puts(failures ? "FAILED" : "all checks passed");
    return failures ? 1 : 0;
}
