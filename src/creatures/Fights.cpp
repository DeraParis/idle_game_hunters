#include "creatures/Fights.hpp"

Fights::Fights(const Parameters& p, Gorillas& gorillas, Humans& humans)
    : p_(p.humans), gorillas_(gorillas), humans_(humans), random_(uint64_t(p.terrain.seed) * 1000u + 8) {}

void Fights::update(float dt, const std::vector<Actions::Attack>& attacks) {
    for (const auto& [gorilla, human] : attacks) {
        // One of them may just have started another fight.
        if (!gorillas_.canFight(gorilla) || !humans_.canBeAttacked(human)) continue;
        gorillas_.startFighting(gorilla, human);
        fights_.push_back({gorilla, humans_.startFighting(human, gorilla), p_.fight_time});
    }
    for (Fight& fight : fights_) {
        std::erase_if(fight.humans, [&](int id) { return !humans_.isAlive(id); });  // no life left
        fight.timeLeft -= dt;
        if (!gorillas_.isAlive(fight.gorilla) || fight.humans.empty()) {
            gorillas_.stopFighting(fight.gorilla);
            humans_.stopFighting(fight.humans);
            fight.timeLeft = 0;
        } else if (fight.timeLeft <= 0) {
            settle(fight);
        }
    }
    std::erase_if(fights_, [](const Fight& f) { return f.timeLeft <= 0; });
}

void Fights::settle(Fight& fight) {
    const size_t count = fight.humans.size();
    if (random_.uniform() < p_.alone_chance + p_.fighter_chance * float(count - 1)) {
        ++gorillasKilled_;
        gorillas_.kill(fight.gorilla, count > 1 ? "Killed by " + std::to_string(count) + " humans" : "Killed by a human");
        humans_.win(fight.humans);
    } else {
        humans_.lose(fight.humans);
        gorillas_.stopFighting(fight.gorilla);
    }
}
