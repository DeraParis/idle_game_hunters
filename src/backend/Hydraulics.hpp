#pragma once
#include <vector>

#include "core/Parameters.hpp"

struct RiverPoint {
    float x, z;
    float waterLevel;
    float halfWidth;
    float depth;  // in the middle
    float speed;  // meters per second
};
using River = std::vector<RiverPoint>;  // ordered from source to mouth

// Lets the water run until it has made its bed: sets the level, the width, the depth and the speed
// along the river. 'flow' is the water that passes at each point, in cubic meters per second;
// 'ground' the height before any erosion.
void runRiver(River& river, const std::vector<float>& flow, const std::vector<float>& ground, const RiverParameters& parameters,
              float seaLevel, uint32_t seed);
