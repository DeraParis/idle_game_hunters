#include "creatures/GroundMemory.hpp"

GroundMemory::GroundMemory(float worldSize) : side_(int(std::ceil(worldSize / kCell))), cells_(size_t(side_) * size_t(side_)) {}

int GroundMemory::index(Vec2 place) const {
    const int x = int(std::floor(place.x / kCell)) + side_ / 2, z = int(std::floor(place.z / kCell)) + side_ / 2;
    return x < 0 || z < 0 || x >= side_ || z >= side_ ? -1 : z * side_ + x;
}

void GroundMemory::see(Vec2 place, double time) {
    if (const int i = index(place); i >= 0) cells_[size_t(i)] = stamp(time);
}

void GroundMemory::giveUpAround(Vec2 place, float radius, double time) {
    for (float x = -radius; x <= radius; x += kCell)
        for (float z = -radius; z <= radius; z += kCell) {
            const int i = index(place + Vec2{x, z});
            if (i < 0 || x * x + z * z > radius * radius) continue;
            uint16_t& cell = cells_[size_t(i)];
            if (cell == 0 || (cell & kNotSeen)) cell = stamp(time) | kNotSeen;
        }
}

void GroundMemory::learn(const GroundMemory& other) {
    for (size_t i = 0; i < cells_.size(); ++i) {
        const uint16_t mine = cells_[i], theirs = other.cells_[i];
        const bool isSeen = (mine && !(mine & kNotSeen)) || (theirs && !(theirs & kNotSeen));
        const uint16_t time = std::max(mine & kTime, theirs & kTime);
        cells_[i] = time == 0 || isSeen ? time : uint16_t(time | kNotSeen);
    }
}

bool GroundMemory::hasSeen(Vec2 place) const {
    const int i = index(place);
    return i >= 0 && cells_[size_t(i)] != 0 && !(cells_[size_t(i)] & kNotSeen);
}

float GroundMemory::interest(Vec2 place, double time, float memoryTime) const {
    const int i = index(place);
    if (i < 0) return 0;
    const uint16_t cell = cells_[size_t(i)];
    if (cell == 0) return 1;
    const double age = time - double((cell & kTime) - 1) * kUnit;
    return 0.5f * std::clamp(float(age) / memoryTime, 0.0f, 1.0f);
}
