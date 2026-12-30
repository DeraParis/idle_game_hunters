#pragma once
#include "creatures/Gorillas.hpp"
#include "creatures/Humans.hpp"

// Fights between a gorilla and one or several humans. They change both species: they are settled
// once every species has moved.
class Fights {
public:
    Fights(const Parameters& parameters, Gorillas& gorillas, Humans& humans);

    void update(float dt, const std::vector<Actions::Attack>& attacks);
    int gorillasKilled() const { return gorillasKilled_; }

private:
    struct Fight {
        int gorilla;
        std::vector<int> humans;
        float timeLeft;
    };
    void settle(Fight& fight);

    HumanParameters p_;
    Gorillas& gorillas_;
    Humans& humans_;
    Random random_;
    std::vector<Fight> fights_;
    int gorillasKilled_ = 0;
};
