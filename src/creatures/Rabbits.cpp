#include "creatures/Rabbits.hpp"

namespace {

// Low ground in one piece, so that any rabbit can meet any other one. Everything within a place
// must be low, not only its middle.
Territories lowGround(const World& world, float limit) {
    const auto isLow = [&](Vec2 place) {
        constexpr float kHalf = Paths::kSpacing / 2;
        for (float x = -kHalf; x <= kHalf; x += 0.5f)
            for (float z = -kHalf; z <= kHalf; z += 0.5f)
                if (world.terrain.height(place.x + x, place.z + z) >= limit) return false;
        return true;
    };
    const Territories all(world, isLow, 1);
    const int largest = all.largest();
    return Territories(world, [&](Vec2 place) { return largest != 0 && all.at(place) == largest; }, 1);
}

Habitat habitat(const Parameters& p, const World& world) {
    Territories low = lowGround(world, p.goats.mountain_height);
    const float size = p.rabbits.meadow_size, half = world.terrain.size() / 2;
    const int side = int(std::ceil(world.terrain.size() / size));
    const auto meadow = [&](Vec2 place) {
        return low.at(place) ? 1 + int((place.z + half) / size) * side + int((place.x + half) / size) : 0;
    };
    Territories meadows(world, meadow, 150);
    return {std::move(meadows), std::move(low)};
}

}  // namespace

Rabbits::Rabbits(const Parameters& p, const World& world)
    : Herds(p, world, p.rabbits, {Kind::Rabbit, "Rabbits", "rabbit", "meadow", "Between two meadows", 0.45f, true}, habitat(p, world),
            uint64_t(p.terrain.seed) * 1000u + 11) {}
