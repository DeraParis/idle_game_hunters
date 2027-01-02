#pragma once
#include "creatures/Walkers.hpp"
#include "frontend/Sculpture.hpp"

// The shape of each creature that walks, for a size of 1. fine: see Sculpture.
Sculpture gorillaBody(Sex sex, bool fine = false);  // on its knuckles
Sculpture humanBody(Sex sex, bool fine = false);    // with a spear
Sculpture goatBody(Sex sex, bool fine = false);     // long curved horns and a beard for the male
Sculpture rabbitBody(Sex sex, bool fine = false);
