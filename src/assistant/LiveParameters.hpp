#pragma once
#include <filesystem>
#include <optional>
#include <string>

#include "core/Parameters.hpp"

// Follows the file of the parameters while the game runs, whoever changes it. A file with an
// error changes nothing.
class LiveParameters {
public:
    explicit LiveParameters(std::filesystem::path file);

    struct Update {
        std::optional<Parameters> parameters;  // for Simulation::apply()
        std::string text;                      // what has changed, or the error
    };
    // Looks at the file twice per second. Nothing if it is the same.
    std::optional<Update> update(double now);

    // False for what is only read at the start of the game. name: "humans.run_speed".
    static bool isLive(const std::string& name);

private:
    std::filesystem::path file_;
    std::string accepted_, seen_;  // contents
    std::filesystem::file_time_type written_{};
    bool pending_ = false;
    double nextLook_ = 0;
};
