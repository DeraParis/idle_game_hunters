#pragma once
#include "creatures/Herds.hpp"

// Herd animals that live on the mountains. They run in the valleys.
class Goats : public Herds {
public:
    Goats(const Parameters& parameters, const World& world);
};
