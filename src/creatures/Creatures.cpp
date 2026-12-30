#include "creatures/Creatures.hpp"

std::string clockText(double seconds) {
    const int s = std::max(0, int(std::ceil(seconds)));
    return std::to_string(s / 60) + (s % 60 < 10 ? ":0" : ":") + std::to_string(s % 60);
}
CreatureGrid::CreatureGrid(float worldSize)
    : side_(int(std::ceil(worldSize / kCellSize)) + 2), first_(size_t(side_) * size_t(side_), -1) {}

void CreatureGrid::clear() {
    std::fill(first_.begin(), first_.end(), -1);
    creatures_.clear();
    fastest_ = 0;
}

void CreatureGrid::add(const Sighting& creature) {
    int& first = first_[size_t(cell(creature.position.z) * side_ + cell(creature.position.x))];
    creatures_.push_back({creature, first});
    first = int(creatures_.size()) - 1;
    fastest_ = std::max(fastest_, length(creature.velocity));
}

bool Actions::takeFruit(const Forest& forest, int tree) {
    const Tree& t = forest.trees()[size_t(tree)];
    if (!t.standing || t.ripeFruits() <= std::count(takenFruits_.begin(), takenFruits_.end(), tree)) return false;
    takenFruits_.push_back(tree);
    return true;
}

bool Actions::cutTree(const Forest& forest, int id) {
    if (!forest.trees()[size_t(id)].standing || std::count(cutTrees_.begin(), cutTrees_.end(), id)) return false;
    cutTrees_.push_back(id);
    return true;
}

void Actions::apply(World& world) {
    for (const int tree : takenFruits_) world.forest.takeFruit(tree);
    takenFruits_.clear();
    for (const int id : cutTrees_) world.forest.cut(id);
    cutTrees_.clear();
    if (houses_) {
        world.houses = std::move(*houses_);
        ++world.housesRevision;
        houses_.reset();
    }
}
