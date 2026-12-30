#include "herd_life.hpp"

int main(int argc, char** argv) {
    return checkHerd<Goats>(argc, argv, [](const Parameters& p) -> const HerdParameters& { return p.goats; }, false);
}
