#pragma once
#include <set>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

// The settings that the AI knows and may change, always with the agreement of the player.
struct KnownSetting {
    const char *name, *meaning;
};
const std::vector<KnownSetting>& knownSettings();

struct Change {
    std::string setting;  // "goats.life_time"
    nlohmann::json value;
};

nlohmann::json valueOf(const nlohmann::json& parameters, const std::string& setting);  // null if it does not exist
// Empty if the change is possible, else the reason. parameters: content of the file.
std::string whyNot(const std::string& parameters, const Change& change);
// The same file with another value, and nothing else moved. Throws if the setting is not found.
std::string withChange(const std::string& parameters, const Change& change);

// For each species named in the message, in French or English: the settings that give more or fewer of
// them. Without this, a small model often goes the wrong way.
std::string howToChange(const std::string& message);

// 1 if the change gives more of this species, -1 if fewer, 0 if it is not known.
int effectOn(const std::string& species, const Change& change, const nlohmann::json& before);
// A moderate change that gives more (1) or fewer (-1) of a species. No setting if none is possible.
// refused: what the player did not want, as written by nameOf().
Change usualChange(const std::string& parameters, const std::string& species, int direction, const std::set<std::string>& refused = {});
std::string nameOf(const Change& change);

enum class Reply { Yes, No, Other };
Reply understand(const std::string& message);  // of the player, to a proposal
