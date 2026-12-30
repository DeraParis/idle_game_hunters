#include "backend/Territories.hpp"

namespace {
constexpr float kCell = Paths::kSpacing;
}

Territories::Territories(const World& world, const std::function<int(Vec2)>& kind, size_t smallest)
    : half_(world.terrain.size() / 2), side_(int(world.terrain.size() / kCell)), numbers_(size_t(side_) * size_t(side_)), places_(1) {
    std::vector<int> kinds(numbers_.size());  // of the cells without a number yet
    for (const Vec2 p : world.paths.mainLand()) kinds[size_t(cell(p))] = kind(p);
    for (int first = 0; first < int(numbers_.size()); ++first) {
        const int wanted = kinds[size_t(first)];
        if (wanted == 0) continue;
        const int number = int(places_.size());
        kinds[size_t(first)] = 0;
        std::vector<int> cells{first};
        for (size_t i = 0; i < cells.size(); ++i)
            for (const int next : {cells[i] - 1, cells[i] + 1, cells[i] - side_, cells[i] + side_})  // never at the edge of the map: it is the sea
                if (kinds[size_t(next)] == wanted) kinds[size_t(next)] = 0, cells.push_back(next);
        if (cells.size() < smallest) continue;
        std::vector<Vec2>& places = places_.emplace_back();
        for (const int c : cells) {
            numbers_[size_t(c)] = number;
            places.push_back({(float(c % side_) + 0.5f) * kCell - half_, (float(c / side_) + 0.5f) * kCell - half_});
        }
    }
}

int Territories::largest() const {
    int found = 0;
    for (int t = 1; t <= count(); ++t)
        if (found == 0 || places(t).size() > places(found).size()) found = t;
    return found;
}

int Territories::cell(Vec2 p) const {
    const int x = int(std::floor((p.x + half_) / kCell)), z = int(std::floor((p.z + half_) / kCell));
    return x >= 0 && z >= 0 && x < side_ && z < side_ ? z * side_ + x : -1;
}

bool Territories::isInside(Vec2 p, float margin) const {
    const int here = at(p);
    return here && at({p.x + margin, p.z}) == here && at({p.x - margin, p.z}) == here && at({p.x, p.z + margin}) == here &&
           at({p.x, p.z - margin}) == here;
}

int Territories::at(Vec2 p) const {
    const int c = cell(p);
    return c < 0 ? 0 : numbers_[size_t(c)];
}
