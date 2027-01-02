#pragma once
#include <vector>

#include "core/Math.hpp"

// Trees of the high quality, piece by piece: each mesh fills the space of a TreePart of size 1, so
// the trees keep the shape that the creatures and the birds know.

struct PlantVertex {
    Vec3 position, normal;
    float shade;  // 1 in full light, less inside the tree
    float sway;   // how much the wind moves it
    Vec2 leaf{};  // on a leaf: -1 to 1 from one side to the other, 0 to 1 along it. On an orange: x is 1 for its green part
};
using PlantMesh = std::vector<PlantVertex>;

PlantMesh barkMesh(int sides, int rings);                     // PartShape::Trunk
PlantMesh needleMesh(int tiers, int branches, int twigs);     // PartShape::Cone
// PartShape::Blob. Leaves of 'size' on thin twigs that stick out of the crown. curved: real shape of a leaf, 12 triangles
// instead of 2.
PlantMesh leafMesh(int twigs, int leaves, float size, bool curved);
PlantMesh orangeMesh(int subdivisions);  // radius 1, its stem is up
