#pragma once
#include <functional>
#include <vector>

#include "backend/World.hpp"

// Pieces of ground where creatures live, like the mountains: in each one, one can walk everywhere
// without leaving it. They have numbers from 1.
class Territories {
public:
    // kind: 0 for ground that belongs to no territory. Neighbouring places of the same kind are
    // together. smallest: number of places under which a piece is not worth living on.
    Territories(const World& world, const std::function<int(Vec2)>& kind, size_t smallest);

    int at(Vec2 p) const;  // 0 outside
    bool isInside(Vec2 p, float margin) const;  // not at the edge of a territory
    int count() const { return int(places_.size()) - 1; }
    int largest() const;  // 0 if there are none
    // Regularly spaced, all over the territory.
    const std::vector<Vec2>& places(int territory) const { return places_[size_t(territory)]; }

private:
    int cell(Vec2 p) const;  // -1 outside

    float half_;
    int side_;
    std::vector<int> numbers_;
    std::vector<std::vector<Vec2>> places_;
};
