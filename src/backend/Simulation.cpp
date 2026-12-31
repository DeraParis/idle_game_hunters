#include "backend/Simulation.hpp"

#include <chrono>

Simulation::Simulation(const Parameters& p)
    : world_(p), grid_(p.terrain.size), gorillas_(p, world_), birds_(p, world_),
      humans_(p, world_), goats_(p, world_), rabbits_(p, world_), fights_(p, humans_, gorillas_, goats_, rabbits_),
      species_{&gorillas_, &birds_, &humans_, &goats_, &rabbits_},
      census_(p.graph.sample_seconds, 60 * p.graph.window_minutes),
      seconds_(species_.size()) {}

void Simulation::apply(const Parameters& p) {
    world_.forest.setFruitTimes(p.fruits.life_seconds, p.fruits.regrow_seconds);
    gorillas_.apply(p);
    birds_.apply(p);
    humans_.apply(p);
    goats_.apply(p, p.goats);
    rabbits_.apply(p, p.rabbits);
    fights_.apply(p);
}

void Simulation::update(float dt, Vec3 cameraPosition, Vec3 cameraVelocity) {
    grid_.clear();
    grid_.add({Kind::Camera, cameraPosition, cameraVelocity});
    for (const Species* species : species_) species->addTo(grid_);

    const Frame frame{world_, grid_, actions_, cameraPosition};
    for (size_t i = 0; i < species_.size(); ++i) {
        const auto start = std::chrono::steady_clock::now();
        species_[i]->update(dt, frame);
        seconds_[i] += std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    }
    fights_.update(dt, actions_.takeAttacks());
    actions_.apply(world_);
    world_.forest.update(dt);
    census_.update(dt, species_);
    ++frames_;
}

Simulation::Selection Simulation::pick(Vec3 origin, Vec3 direction, float& distance) const {
    Selection found;
    for (const Species* species : species_) {
        const int id = species->pick(origin, direction, distance);
        if (id >= 0) found = {species, id};
    }
    return found;
}

std::optional<Simulation::Visit> Simulation::nextCreature() {
    size_t total = 0;
    for (const Species* species : species_) total += species->groupCount();
    if (total == 0) return std::nullopt;
    size_t group = visited_++ % total;
    for (const Species* species : species_) {
        if (group < species->groupCount())
            return Visit{species->groupPosition(group), {species, species->groupId(group)}};
        group -= species->groupCount();
    }
    return std::nullopt;
}

Simulation::Selection Simulation::next(const Species& species, int id) {
    int first = -1, after = -1;
    for (size_t i = 0; i < species.groupCount(); ++i) {
        const int other = species.groupId(i);
        if (first < 0 || other < first) first = other;
        if (other > id && (after < 0 || other < after)) after = other;
    }
    return {&species, after >= 0 ? after : first};
}

std::vector<Simulation::Timing> Simulation::takeTimings() {
    std::vector<Timing> timings;
    for (size_t i = 0; i < species_.size(); ++i) {
        timings.push_back({species_[i]->name(), species_[i]->count(), float(seconds_[i] * 1000 / std::max(1, frames_))});
        seconds_[i] = 0;
    }
    frames_ = 0;
    return timings;
}
