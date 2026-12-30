#pragma once
#include "creatures/Herds.hpp"

// Herd animals that live in the meadows: pieces of the low ground. They never leave it, even to
// cross a mountain, and run from one meadow to another.
class Rabbits : public Herds {
public:
    Rabbits(const Parameters& parameters, const World& world);
};
