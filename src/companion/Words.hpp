#pragma once
#include <map>
#include <string>
#include <vector>

// What the words of the player mean, in French or English, without the model.

bool isFrench(const std::string& message);
// Small letters without accents; only " . " is left of the punctuation. Starts and ends with a space.
std::string plainText(const std::string& message);
// Species named in the message: "gorillas", "humans", "goats", "rabbits".
std::vector<std::string> speciesIn(const std::string& message);
// For each species, 1 if the player clearly wants more of them, -1 for fewer. Nothing when in doubt.
std::map<std::string, int> wishesIn(const std::string& message);
// True if the message says nothing more than its wishes: no reason, no way to do it, no number.
bool isOnlyWishes(const std::string& message);
