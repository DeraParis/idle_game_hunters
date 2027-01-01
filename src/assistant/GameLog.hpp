#pragma once
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

class Simulation;

// Writes the evolution of the game in log.jsonl, one JSON object per line: see IA/README.md.
// The log of the previous game goes to the folder logs.
class GameLog {
public:
    // Throws if the file cannot be written. seconds: between two lines about the populations.
    // hours: of the game that are kept; the older lines are removed once per minute.
    // oldLogs: earlier games that are kept in the folder logs, the most recent ones.
    GameLog(const std::filesystem::path& folder, int seed, double seconds, double hours, int oldLogs);

    // Once per frame. Gives what the player should know: the death of the last male or female of a species.
    std::vector<std::string> update(const Simulation& simulation);
    void note(const Simulation& simulation, const std::string& type, const std::string& text);

private:
    template <class Creatures>
    void follow(const std::string& name, const Creatures& creatures, double time, std::vector<std::string>& news);
    void writeState(const Simulation& simulation);
    void removeBefore(double time);

    std::filesystem::path path_;
    std::ofstream file_;
    double seconds_, kept_, nextLook_ = 0, nextState_ = 0, nextCleaning_ = 0;
    bool started_ = false;
    std::map<std::string, std::set<int>> alive_;  // by species
    struct Count {
        int adults = 0, young = 0;
    };
    std::map<std::string, std::map<std::string, Count>> sexes_;  // by species, then "male" or "female"
    std::set<std::string> told_;  // species and sex whose last adult has already died once
    // Since the last line.
    std::map<std::string, int> births_;
    std::map<std::string, std::map<std::string, int>> deaths_;  // by species, then by cause
};
