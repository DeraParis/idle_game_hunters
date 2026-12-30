#pragma once
#include "core/Math.hpp"

constexpr float kHouseHeight = 4;       // finished, the highest
constexpr float kHouseRadius = 2.9f;     // no creature walks nearer to the middle
constexpr float kHouseHalfWidth = 2.6f;  // of the solid box, with the edge of the roof

enum class HouseState { BeingBuilt, Built, Ruin };

// A house as everybody sees it. The humans build and use it, see Humans.
struct House {
    int id = 0;  // from 1
    Vec3 position;  // middle, on the ground
    float yaw = 0;  // the door looks towards directionOf(yaw)
    HouseState state = HouseState::BeingBuilt;
    int trees = 0;  // already brought, or that remain in a ruin

    bool isBuilt() const { return state == HouseState::Built; }
    bool isRuin() const { return state == HouseState::Ruin; }
    float height() const { return isBuilt() ? kHouseHeight : isRuin() ? 2.3f : 2.4f; }
};
