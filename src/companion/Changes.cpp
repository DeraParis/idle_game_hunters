#include "companion/Changes.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <regex>
#include <set>
#include <stdexcept>

#include "assistant/LiveParameters.hpp"
#include "companion/Words.hpp"

using nlohmann::json;

const std::vector<KnownSetting>& knownSettings() {
    static const std::vector<KnownSetting> settings = {
        {"fruits.life_seconds", "time that a ripe fruit stays on its tree; more = more food"},
        {"fruits.regrow_seconds", "time to grow a new fruit; less = more food"},
        {"creatures.view_distance", "how far all creatures see, in meters; more = they find food and partners sooner"},
        {"creatures.walk_speed", "speed of all creatures that walk"},
        {"gorillas.min_children", "fewest children at a birth"},
        {"gorillas.max_children", "most children at a birth; more = more gorillas"},
        {"gorillas.female_hunger_delay", "seconds that a female lives without eating; more = fewer die of hunger"},
        {"gorillas.male_hunger_delay", "the same for a male"},
        {"gorillas.female_max_fruits", "fruits that an adult female eats before she dies; more = more gorillas"},
        {"gorillas.growth_time", "seconds before a child is adult"},
        {"humans.min_children", "fewest children at a birth"},
        {"humans.max_children", "most children at a birth; more = more humans"},
        {"humans.life_per_fruit", "seconds of life that a human gets from a fruit; more = more humans survive"},
        {"humans.female_max_fruits", "fruits that a woman eats before she dies; more = more humans"},
        {"humans.initial_life", "seconds of life of a new adult"},
        {"humans.growth_time", "seconds before a child is adult"},
        {"humans.few_humans", "under this number of humans, a brother and a sister can be a couple; more = more couples"},
        {"humans.hunt_gorillas", "true: groups of humans attack gorillas"},
        {"humans.hunt_goats", "true: groups of humans hunt goats"},
        {"humans.hunt_rabbits", "true: groups of humans hunt rabbits"},
        {"humans.alone_chance", "chance, 0 to 1, that one human kills a gorilla"},
        {"humans.goat_alone_chance", "chance that one human kills a goat"},
        {"humans.rabbit_alone_chance", "chance that one human kills a rabbit"},
        {"humans.fighter_chance", "chance added by each other human of the group"},
        {"humans.trees_per_house", "trees cut to build a house"},
        {"humans.ruin_delay", "seconds before an empty house is a ruin"},
        {"humans.run_speed", "speed of a human that hunts or runs away"},
        {"goats.min_children", "fewest children at a birth"},
        {"goats.max_children", "most children at a birth; more = more goats"},
        {"goats.life_time", "seconds that a goat lives; more = more goats"},
        {"goats.growth_time", "seconds before a child is adult"},
        {"goats.crowded_home", "above this number on a mountain, only one child at a birth; more = more goats"},
        {"goats.fight_death_chance", "chance that the male that loses a fight dies"},
        {"goats.change_home_after", "seconds before a goat without partner leaves its mountain"},
        {"rabbits.min_children", "fewest children at a birth"},
        {"rabbits.max_children", "most children at a birth; more = more rabbits"},
        {"rabbits.life_time", "seconds that a rabbit lives; more = more rabbits"},
        {"rabbits.growth_time", "seconds before a child is adult"},
        {"rabbits.crowded_home", "above this number in a meadow, only one child at a birth; more = more rabbits"},
        {"rabbits.fight_death_chance", "chance that the male that loses a fight dies"},
        {"rabbits.change_home_after", "seconds before a rabbit without partner leaves its meadow"},
        {"birds.max_speed", "speed of the birds"},
        {"birds.threat_distance", "distance at which birds flee"},
    };
    return settings;
}

json valueOf(const json& parameters, const std::string& setting) {
    const size_t dot = setting.find('.');
    if (dot == std::string::npos) return nullptr;
    const std::string section = setting.substr(0, dot), key = setting.substr(dot + 1);
    return parameters.contains(section) && parameters[section].contains(key) ? parameters[section][key] : json(nullptr);
}

std::string withChange(const std::string& text, const Change& change) {
    const size_t dot = change.setting.find('.');
    const std::string section = change.setting.substr(0, dot), key = change.setting.substr(dot + 1);
    // The sections that can change have no other section inside.
    const size_t start = text.find("\"" + section + "\": {"), end = text.find('}', start);
    const size_t name = start == std::string::npos ? start : text.find("\"" + key + "\": ", start);
    if (name == std::string::npos || name > end) throw std::runtime_error("setting not found: " + change.setting);
    const size_t value = name + key.size() + 4, after = text.find_first_of(",\n}", value);
    std::string result = text.substr(0, value) + change.value.dump() + text.substr(after);
    json expected = json::parse(text);
    expected[section][key] = change.value;
    if (json::parse(result) != expected) throw std::runtime_error("cannot change " + change.setting);
    return result;
}

std::string whyNot(const std::string& text, const Change& change) {
    const auto& known = knownSettings();
    if (std::none_of(known.begin(), known.end(), [&](const KnownSetting& k) { return k.name == change.setting; }) || !LiveParameters::isLive(change.setting))
        return change.setting + " cannot be changed by the AI";
    try {
        const json before = valueOf(json::parse(text), change.setting);
        if (before.is_boolean() != change.value.is_boolean() || (!before.is_boolean() && !change.value.is_number())) return change.setting + " has another type of value";
        if (before == change.value) return change.setting + " is already " + before.dump();
        if (before.is_number()) {
            const double old = before.get<double>(), wanted = change.value.get<double>();
            if (before.is_number_integer() && wanted != std::floor(wanted)) return change.setting + " must be a whole number";
            // A small model may be very wrong. Step by step, the player can still go further.
            const double least = before.is_number_integer() ? std::min(old / 4, old - 2) : old / 4, most = before.is_number_integer() ? std::max(old * 4, old + 2) : old * 4;
            if (old > 0 && (wanted < least || wanted > most)) return change.setting + " can only go from " + json(std::max(0.0, least)).dump() + " to " + json(most).dump() + " in one time";
        }
        parseParameters(withChange(text, change));
    } catch (const std::exception& e) {
        return e.what();
    }
    return "";
}

std::string howToChange(const std::string& message) {
    static const std::map<std::string, std::string> raise = {{"gorillas", "gorillas.max_children, gorillas.female_hunger_delay"},
                                                             {"humans", "humans.max_children, humans.life_per_fruit, humans.initial_life"},
                                                             {"goats", "goats.max_children, goats.life_time, goats.crowded_home"},
                                                             {"rabbits", "rabbits.max_children, rabbits.life_time, rabbits.crowded_home"}};
    std::string text;
    for (const std::string& name : speciesIn(message)) {
        const std::string hunt = name == "humans" ? "" : ", or put humans.hunt_" + name + " to ";
        text += "For more " + name + ": raise " + raise.at(name) + (hunt.empty() ? "" : hunt + "false") + ". For fewer " + name + ": lower them" + (hunt.empty() ? "" : hunt + "true") + ".\n";
    }
    return text;
}

int effectOn(const std::string& species, const Change& change, const json& before) {
    // Settings that give more of the species when they go up, then those that give fewer. The others,
    // such as the speeds or the time to grow, have no sure effect.
    static const std::map<std::string, std::pair<std::set<std::string>, std::set<std::string>>> known = {
        {"gorillas", {{"gorillas.min_children", "gorillas.max_children", "gorillas.female_hunger_delay", "gorillas.male_hunger_delay", "gorillas.female_max_fruits", "fruits.life_seconds"},
                      {"fruits.regrow_seconds", "humans.hunt_gorillas", "humans.alone_chance"}}},
        {"humans", {{"humans.min_children", "humans.max_children", "humans.life_per_fruit", "humans.female_max_fruits", "humans.initial_life", "humans.few_humans", "fruits.life_seconds"}, {"fruits.regrow_seconds"}}},
        {"goats", {{"goats.min_children", "goats.max_children", "goats.life_time", "goats.crowded_home"}, {"goats.fight_death_chance", "humans.hunt_goats", "humans.goat_alone_chance"}}},
        {"rabbits", {{"rabbits.min_children", "rabbits.max_children", "rabbits.life_time", "rabbits.crowded_home"}, {"rabbits.fight_death_chance", "humans.hunt_rabbits", "humans.rabbit_alone_chance"}}}};
    const auto found = known.find(species);
    if (found == known.end() || before == change.value) return 0;
    const int up = change.value.is_boolean() ? (change.value.get<bool>() ? 1 : -1) : change.value > before ? 1 : -1;
    return found->second.first.count(change.setting) ? up : found->second.second.count(change.setting) ? -up : 0;
}

std::string nameOf(const Change& change) { return change.setting + " " + change.value.dump(); }

Change usualChange(const std::string& parameters, const std::string& species, int direction, const std::set<std::string>& refused) {
    static const std::map<std::string, std::string> life = {{"gorillas", "gorillas.female_hunger_delay"}, {"humans", "humans.life_per_fruit"}, {"goats", "goats.life_time"}, {"rabbits", "rabbits.life_time"}};
    const json now = json::parse(parameters);
    Change children{species + ".max_children", nullptr}, longer{life.at(species), nullptr};
    children.value = valueOf(now, children.setting).get<int>() + direction;
    longer.value = std::round(valueOf(now, longer.setting).get<double>() * (direction > 0 ? 1.5 : 1 / 1.5));
    for (const Change& change : {children, longer})
        if (!refused.count(nameOf(change)) && whyNot(parameters, change).empty()) return change;
    return {};
}

Reply understand(const std::string& message) {
    std::string text;
    for (const char c : message) text += std::isalnum(static_cast<unsigned char>(c)) || (c & 0x80) ? char(std::tolower(static_cast<unsigned char>(c))) : ' ';
    std::vector<std::string> words;
    static const std::regex space(" +");
    for (std::sregex_token_iterator i(text.begin(), text.end(), space, -1), end; i != end; ++i)
        if (i->length()) words.push_back(*i);
    static const std::set<std::string> yes = {"yes", "yep", "yeah", "y", "ok", "okay", "oui", "ouais", "o"}, no = {"no", "nope", "n", "non"};
    static const std::set<std::string> polite = {"please", "thanks", "thank", "you", "merci", "sure", "do", "it", "vas", "stp", "svp", "bien", "go", "ahead", "apply", "applique"};
    static const std::set<std::string> whole = {"d accord", "do it", "vas y", "go", "go ahead", "sure", "apply", "apply it", "applique", "bien sûr"};
    std::string joined;
    for (const auto& w : words) joined += (joined.empty() ? "" : " ") + w;
    if (whole.count(joined)) return Reply::Yes;
    if (words.empty() || (!yes.count(words[0]) && !no.count(words[0]))) return Reply::Other;
    // "Yes, but ..." is another request: it goes to the AI.
    const bool onlyPolite = std::all_of(words.begin() + 1, words.end(), [&](const std::string& w) { return polite.count(w) || yes.count(w) || w == "thanks"; });
    if (no.count(words[0])) return words.size() <= 3 ? Reply::No : Reply::Other;
    return onlyPolite ? Reply::Yes : Reply::Other;
}
