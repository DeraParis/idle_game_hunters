#pragma once
#include <cstdint>
#include <vector>

#include "core/Math.hpp"

// The ground that a creature has seen with its own eyes, and when. It knows nothing about the
// rest of the island.
class GroundMemory {
public:
    explicit GroundMemory(float worldSize);

    void see(Vec2 place, double time);
    // Nothing more can be seen around this place from here: what is still unknown there, like
    // the other side of a cliff, does not attract the creature any more.
    void giveUpAround(Vec2 place, float radius, double time);
    void learn(const GroundMemory& other);  // what another creature tells

    bool hasSeen(Vec2 place) const;
    // 1 if never seen. Otherwise from 0, just seen, to 0.5, seen longer than 'memoryTime' ago:
    // creatures and fruits may have come since.
    float interest(Vec2 place, double time, float memoryTime) const;

private:
    static constexpr float kCell = 6;
    static constexpr double kUnit = 4;  // seconds
    static constexpr uint16_t kNotSeen = 0x8000, kTime = 0x7fff;

    int index(Vec2 place) const;  // -1 outside
    static uint16_t stamp(double time) { return uint16_t(std::min(double(kTime), 1 + time / kUnit)); }

    int side_;
    std::vector<uint16_t> cells_;  // 0: unknown; else time, with kNotSeen if it has given up
};
