#include "creatures/Goats.hpp"

Goats::Goats(const Parameters& p, const World& world)
    : Herds(p, world, p.goats, {Kind::Goat, "Goats", "goat", "mountain", "Valley", 1, false},
            {Territories(world, [&](Vec2 place) { return world.terrain.height(place.x, place.z) >= p.goats.mountain_height; }, 150)},
            uint64_t(p.terrain.seed) * 1000u + 10) {}
