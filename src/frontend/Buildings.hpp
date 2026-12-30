#pragma once
#include "backend/House.hpp"
#include "frontend/Sculpture.hpp"

// The shape of a house in each state, the door towards +z. Without 'fine', about twenty times fewer
// triangles: for the houses far away and for the shadows.
WalkerMesh houseModel(HouseState state, bool fine);
