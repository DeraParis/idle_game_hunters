#include "herd_life.hpp"

int main(int argc, char** argv) {
    return checkHerd<Rabbits>(argc, argv, [](const Parameters& p) -> const HerdParameters& { return p.rabbits; }, true);
}
