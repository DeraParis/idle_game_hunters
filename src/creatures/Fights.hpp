#pragma once
#include <map>

#include "creatures/Gorillas.hpp"
#include "creatures/Herds.hpp"
#include "creatures/Humans.hpp"

// Fights between one or several humans and a gorilla, a goat or a rabbit. They change several
// species: they are settled once every species has moved. Against a gorilla, one side dies. The
// goats and the rabbits die or escape, without any danger for the humans.
class Fights {
public:
    Fights(const Parameters& parameters, Humans& humans, Gorillas& gorillas, Herds& goats, Herds& rabbits);

    void apply(const Parameters& parameters) { p_ = parameters.humans; }
    void update(float dt, const std::vector<Actions::Attack>& attacks);
    int killed(Kind kind) const;  // by the humans, since the start

private:
    struct Fight {
        Kind kind;  // of the prey
        int prey;
        std::vector<int> humans;
        float timeLeft;
    };
    void settle(Fight& fight);
    float chance(Kind kind, size_t humans) const;  // to kill the prey

    HumanParameters p_;
    Humans& humans_;
    std::map<Kind, Prey*> species_;
    Random random_;
    std::vector<Fight> fights_;
    std::map<Kind, int> killed_;
};
