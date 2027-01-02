// Checks the rivers: fast and narrow on the slopes, wide and slow on flat ground, never deep, and creatures cross them.
#include <cstdio>
#include <map>
#include <set>

#include "backend/Simulation.hpp"

static int failures = 0;
#define CHECK(condition)                                               \
    do {                                                               \
        if (!(condition)) {                                            \
            std::printf("FAILED line %d: %s\n", __LINE__, #condition); \
            ++failures;                                                \
        }                                                              \
    } while (0)

int main(int argc, char** argv) {
    if (argc < 2) return std::puts("usage: rivers_test parameters.json"), 2;
    Parameters p = loadParameters(argv[1]);

    struct Kind { int points = 0; double width = 0, speed = 0; } flat, gentle, steep;
    int places = 0, closed = 0, farFromCrossing = 0, samples = 0, deep = 0;
    for (int seed = 1; seed <= 8; ++seed) {
        p.terrain.seed = seed;
        const World world(p);
        for (const River& river : world.terrain.rivers()) {
            for (size_t i = 12; i + 5 < river.size(); ++i) {
                const RiverPoint &q = river[i], &a = river[i - 4], &b = river[i + 4];
                CHECK(q.depth <= p.rivers.max_depth && q.halfWidth <= p.rivers.max_half_width && q.speed > 0);
                const float slope = (a.waterLevel - b.waterLevel) / std::hypot(b.x - a.x, b.z - a.z);
                Kind& kind = slope < 0.005f ? flat : slope < 0.05f ? gentle : steep;
                ++kind.points, kind.width += 2 * q.halfWidth, kind.speed += q.speed;
            }
            // A creature that comes to the water can go to the other side, there or a little further.
            std::vector<bool> open;
            for (size_t i = 6; i + 6 < river.size() && river[i].waterLevel > world.seaLevel + 0.6f; i += 2) {
                const RiverPoint& q = river[i];
                const Vec2 middle{q.x, q.z}, flow = normalize(Vec2{river[i + 5].x - river[i - 5].x, river[i + 5].z - river[i - 5].z}), side{-flow.z, flow.x};
                bool can = false;
                for (const float angle : {0.0f, 0.5f, -0.5f, 0.9f, -0.9f}) {
                    const Vec2 way = (side * std::cos(angle) + flow * std::sin(angle)) * ((q.halfWidth + 4) / std::cos(angle));
                    can = can || world.paths.isLineWalkable(middle + way, middle - way);
                }
                open.push_back(can);
                for (float t = -1; t <= 1; t += 0.25f) {
                    const Vec2 at = middle + side * (t * q.halfWidth);
                    ++samples, deep += world.terrain.surface(at.x, at.z) - world.terrain.height(at.x, at.z) > 0.7f;
                }
            }
            for (int i = 0; i < int(open.size()); ++i) {
                bool near = false;
                for (int k = std::max(0, i - 7); k <= std::min(int(open.size()) - 1, i + 7); ++k) near = near || open[size_t(k)];
                ++places, closed += !open[size_t(i)], farFromCrossing += !near;
            }
        }
    }
    for (Kind* kind : {&flat, &gentle, &steep}) kind->width /= std::max(1, kind->points), kind->speed /= std::max(1, kind->points);
    std::printf("width and speed: flat %.1f m, %.2f m/s; gentle %.1f m, %.2f m/s; steep %.1f m, %.2f m/s\n", flat.width, flat.speed, gentle.width, gentle.speed, steep.width, steep.speed);
    std::printf("%d places: %.1f %% cannot be crossed, %.1f %% are more than 15 m away from a crossing; %.2f %% deeper than 0.7 m (falls)\n", places,
                100.0 * closed / places, 100.0 * farFromCrossing / places, 100.0 * deep / samples);
    CHECK(flat.points > 500 && steep.points > 500);
    CHECK(flat.speed * 1.5 < gentle.speed && gentle.speed * 1.5 < steep.speed);
    CHECK(flat.width > gentle.width * 1.2 && gentle.width > steep.width * 1.5);
    CHECK(closed * 100 < 4 * places && farFromCrossing * 100 < places && deep * 200 < samples);

    // They really do it.
    {
        p.terrain.seed = 2;
        Simulation simulation(p);
        const World& world = simulation.world();
        std::map<std::string, std::set<int>> waded;
        for (int step = 0; step < 20 * 60 * 5; ++step) {
            simulation.update(0.05f, {0, 500, 0}, {});
            if (step % 4) continue;
            const auto look = [&](const char* name, const Species& species) {
                for (size_t i = 0; i < species.groupCount(); ++i) {
                    const Vec3 at = species.groupPosition(i);
                    if (world.terrain.riverDistance(at.x, at.z) < -0.5f) waded[name].insert(species.groupId(i));
                }
            };
            look("gorillas", simulation.gorillas()), look("humans", simulation.humans()), look("goats", simulation.goats()), look("rabbits", simulation.rabbits());
        }
        for (const auto& [name, who] : waded) std::printf("%s in a river within 5 minutes: %zu\n", name.c_str(), who.size());
        CHECK(waded["gorillas"].size() >= 3 && waded["humans"].size() >= 3);
    }
    std::puts(failures ? "FAILED" : "all checks passed");
    return failures ? 1 : 0;
}
