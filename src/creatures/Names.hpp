#pragma once
#include <string>

#include "core/Math.hpp"

// Invents names by joining syllables: a consonant and a vowel, once or more, then an ending. The
// ending of a first name depends on the sex. It has its own random numbers, so that the names
// change nothing else in the game.
class Names {
public:
    explicit Names(uint64_t seed) : random_(seed) {}
    std::string first(bool male);
    std::string family();

private:
    std::string syllables(int count);
    Random random_;
};
