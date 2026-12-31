#include "creatures/Fights.hpp"

Fights::Fights(const Parameters& p, Humans& humans, Gorillas& gorillas, Herds& goats, Herds& rabbits)
    : p_(p.humans), humans_(humans), species_{{Kind::Gorilla, &gorillas}, {Kind::Goat, &goats}, {Kind::Rabbit, &rabbits}},
      random_(uint64_t(p.terrain.seed) * 1000u + 8) {}

int Fights::killed(Kind kind) const {
    const auto found = killed_.find(kind);
    return found == killed_.end() ? 0 : found->second;
}

void Fights::update(float dt, const std::vector<Actions::Attack>& attacks) {
    for (const auto& [kind, id, human] : attacks) {
        // One of them may just have started another fight.
        Prey& prey = *species_.at(kind);
        if (!prey.canFight(id) || !humans_.canBeAttacked(human)) continue;
        prey.startFighting(id, human);
        fights_.push_back({kind, id, humans_.startFighting(human, kind, id), p_.fight_time});
    }
    for (Fight& fight : fights_) {
        std::erase_if(fight.humans, [&](int id) { return !humans_.isAlive(id); });  // no life left
        fight.timeLeft -= dt;
        Prey& prey = *species_.at(fight.kind);
        if (!prey.isAlive(fight.prey) || fight.humans.empty()) {
            prey.stopFighting(fight.prey);
            humans_.stopFighting(fight.humans);
            fight.timeLeft = 0;
        } else if (fight.timeLeft <= 0) {
            settle(fight);
        }
    }
    std::erase_if(fights_, [](const Fight& f) { return f.timeLeft <= 0; });
}

float Fights::chance(Kind kind, size_t humans) const {
    const float alone = kind == Kind::Goat ? p_.goat_alone_chance : kind == Kind::Rabbit ? p_.rabbit_alone_chance : p_.alone_chance;
    return alone + p_.fighter_chance * float(humans - 1);
}

void Fights::settle(Fight& fight) {
    Prey& prey = *species_.at(fight.kind);
    const size_t count = fight.humans.size();
    const bool won = random_.uniform() < chance(fight.kind, count);
    if (won) {
        ++killed_[fight.kind];
        prey.kill(fight.prey, count > 1 ? "Killed by " + std::to_string(count) + " humans" : "Killed by a human");
    } else {
        prey.stopFighting(fight.prey);
    }
    if (fight.kind != Kind::Gorilla) humans_.stopFighting(fight.humans);
    else if (won) humans_.win(fight.humans);
    else humans_.lose(fight.humans);
}
