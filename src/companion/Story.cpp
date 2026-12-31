#include "companion/Story.hpp"

#include <algorithm>
#include <fstream>
#include <map>
#include <regex>
#include <vector>

#include <nlohmann/json.hpp>

#include "companion/Words.hpp"

using nlohmann::json;

namespace {
constexpr double kPast = 600;  // seconds: births and deaths since then

struct Group {
    const char *species, *one, *males, *females, *children;  // names in the log
};
constexpr Group kGroups[] = {{"Gorillas", "gorilla", "Male gorillas", "Female gorillas", "Gorilla children"},
                             {"Humans", "human", "Men", "Women", "Human children"},
                             {"Goats", "goat", "Male goats", "Female goats", "Goat children"},
                             {"Rabbits", "rabbit", "Male rabbits", "Female rabbits", "Rabbit children"}};

// The number of children is not a different cause.
std::string shortCause(const std::string& cause) { return cause.starts_with("Died after having") ? "Died after having children (normal for a father)" :
                                                          cause.starts_with("Died after raising") ? "Died after raising children (normal for a mother)" : cause; }

int alive(const json& state, const char* name) { return state["alive"].value(name, 0); }
int total(const json& state, const Group& g) { return alive(state, g.males) + alive(state, g.females) + alive(state, g.children); }
std::string minutes(double seconds) { return std::to_string(int(seconds / 60 + 0.5)) + " min"; }

struct Log {
    std::vector<json> states, settings;
};
Log readLog(const std::filesystem::path& path) {
    std::ifstream file(path);
    Log log;
    for (std::string line; std::getline(file, line);) {
        json j = json::parse(line, nullptr, false);
        if (!j.is_object()) continue;  // still being written
        const std::string type = j.value("type", "");
        if (type == "state" && j.contains("alive")) log.states.push_back(std::move(j));
        else if (type == "settings") log.settings.push_back(std::move(j));
    }
    return log;
}

struct Cause {
    const char *start, *english, *french, *asked;  // start of the text in the log, words of the question
};
constexpr Cause kCauses[] = {{"Died after having", "fathers, after a birth", "p\u00e8res, apr\u00e8s une naissance", "father|pere"},
                             {"Died after raising", "mothers, after raising a son and a daughter", "m\u00e8res, apr\u00e8s avoir \u00e9lev\u00e9 un fils et une fille", "mother|mere"},
                             {"Died of old age", "of old age", "de vieillesse", "old age|vieil"},
                             {"Died of hunger", "of hunger", "de faim", "hunger|starv|faim"},
                             {"Died because of a lack of fruits", "of hunger", "de faim", "hunger|starv|faim"},
                             {"Killed by another male", "in a fight between males", "dans un combat entre m\u00e2les", "fight|combat"},
                             {"Killed by a gorilla", "killed by a gorilla", "tu\u00e9s par un gorille", "kill|tues? |tuees? "},
                             {"Killed by", "killed by humans", "tu\u00e9s par des humains", "kill|hunt|chass|tues? |tuees? "}};
}  // namespace

std::string tellStory(const std::filesystem::path& log) {
    const auto [states, settings] = readLog(log);
    if (states.empty()) return "The game has just started: nothing is known yet.\n";
    const json& now = states.back();
    const double time = now["time"].get<double>();
    const auto start = std::find_if(states.begin(), states.end(), [&](const json& s) { return s["time"].get<double>() >= time - kPast; });
    const json& before = *start;
    const std::string since = "in the last " + minutes(time - before["time"].get<double>());

    std::string text = "Game time: " + minutes(time) + ".\n", warnings;
    for (const Group& g : kGroups) {
        const int males = alive(now, g.males), females = alive(now, g.females), children = alive(now, g.children);
        text += std::string(g.species) + ": " + std::to_string(total(now, g)) + " now (" + std::to_string(males) + " males, " + std::to_string(females) +
                " females, " + std::to_string(children) + " children), " + std::to_string(total(before, g)) + " before.";
        int births = 0;
        std::map<std::string, int> causes;
        for (auto s = start + 1; s < states.end(); ++s) {  // each line counts what came since the one before
            if (s->contains("births")) births += (*s)["births"].value(g.species, 0);
            if (s->contains("deaths") && (*s)["deaths"].contains(g.species))
                for (const auto& [cause, count] : (*s)["deaths"][g.species].items()) causes[shortCause(cause)] += count.get<int>();
        }
        text += " Births " + since + ": " + std::to_string(births) + ". Deaths: ";
        std::vector<std::pair<int, std::string>> sorted;
        for (const auto& [cause, count] : causes) sorted.push_back({-count, cause});
        std::sort(sorted.begin(), sorted.end());
        if (sorted.empty()) text += "0";
        for (size_t i = 0; i < sorted.size(); ++i) text += (i ? ", " : "") + std::to_string(-sorted[i].first) + " " + sorted[i].second;
        text += ".";
        if (males <= 2 && children > 0) text += " Few males are adult because fathers die after a birth; the next males are among the children.";
        text += "\n";

        const std::string name = g.species;
        if (males + females + children == 0) warnings += name + " have disappeared: no setting can bring them back during this game. ";
        else if (males + children == 0) warnings += name + " will disappear: no male is left. ";
        else if (females + children == 0) warnings += name + " will disappear: no female is left. ";
        else if (males + females + children <= 5) warnings += name + " are close to disappearing. ";
        else if (total(now, g) * 2 <= total(before, g)) warnings += name + " are falling fast. ";
        else if (total(before, g) >= 5 && total(now, g) >= total(before, g) * 2 && total(now, g) >= 100) warnings += name + " are growing very fast. ";
    }
    text += "Birds: " + std::to_string(alive(now, "Birds")) + " now, their number never changes.\n";
    text += "Ripe fruits: " + std::to_string(now.value("fruits", 0)) + " (" + std::to_string(before.value("fruits", 0)) + " before) for " +
            std::to_string(now.value("fruit_places", 0)) + " places. Trees: " + std::to_string(now.value("trees", 0)) + ". Houses: " +
            std::to_string(now.value("houses", 0)) + ", ruins: " + std::to_string(now.value("ruins", 0)) + ".\n";
    text += "Warnings: " + (warnings.empty() ? std::string("none, the island is healthy.") : warnings) + "\n";
    for (size_t i = settings.size() > 3 ? settings.size() - 3 : 0; i < settings.size(); ++i)
        text += minutes(time - settings[i].value("time", 0.0)) + " ago, settings: " + settings[i].value("text", "").substr(0, 200) + "\n";
    return text;
}

std::string answerNumbers(const std::filesystem::path& log, const std::string& message) {
    const std::string text = plainText(message);
    const auto has = [&](const std::string& words) { return std::regex_search(text, std::regex(words)); };
    const bool health = has("^ (how are|how is|comment vont|comment va|comment se portent) (the |les |la |le )?[a-z]+ (doing |going |now |today |maintenant )?(\\. )?$");
    if (!health && !has(" (how many|combien|number of|nombre d|nombre de) ")) return "";
    // Rules of the game, future, places and wishes: the log does not tell them.
    if (!health && (!wishesIn(message).empty() ||
                    has(" (how many|combien de) (seconds?|secondes?|minutes?|time|times|temps|fois) | (can|could|may|will|would|should|if|si|need|needs|needed|want|peut|peuvent|pourrai[a-z]*|faut|veux|voudrai[a-z]*|"
                        "vont|sera|seront|max|maximum|minimum|chances?|per|each|par (femelle|mere|naissance|maison|seconde|minute)|chaque|eat|eats|mange[a-z]*|why|pourquoi|"
                        "change|set|put|increase|raise|reduce|decrease|lower|mets|mettre|augmente[a-z]*|reduis|reduire|diminue[a-z]*|baisse[a-z]*) ")))
        return "";
    const bool french = isFrench(message);
    const auto say = [&](const char* english, const char* inFrench) { return std::string(french ? inFrench : english); };
    const bool deaths = health || has(" (die|dies|died|dying|dead|deaths?|kill[a-z]*|hunted|starved|mort[a-z]*|meur[a-z]*|tues?|tuees?|chasse[a-z]*|deces) ");
    const bool births = health || has(" (born|births?|naissances?|naitre|naissent|(sont|ete) nee?s?) ");
    const auto named = speciesIn(message);
    const bool birds = has(" (birds?|oiseaux?) "), trees = has(" (trees?|arbres?) "), fruits = has(" fruits? "), houses = has(" (houses?|maisons?|ruins?|ruines?) ");
    const bool objects = birds || trees || fruits || houses;
    const bool all = has(" (animals?|creatures?|animaux|animal|especes?|species) ") || (named.empty() && !objects && (deaths || births) && !health);
    if (named.empty() && !objects && !all) return "";

    const auto states = readLog(log).states;
    if (states.empty()) return say("The game has just started: nothing is counted yet.", "La partie vient de commencer : rien n'est encore compt\u00e9.");
    const json& now = states.back();
    double past = kPast;
    std::smatch asked;
    if (std::regex_search(text, asked, std::regex(" ([0-9]{1,3}) (min|mins|minutes?) ")) && std::stoi(asked[1]) > 0) past = std::stoi(asked[1]) * 60;
    const double time = now["time"].get<double>();
    const size_t start = std::find_if(states.begin(), states.end(), [&](const json& s) { return s["time"].get<double>() >= time - past; }) - states.begin();
    const std::string length = minutes(time - states[start]["time"].get<double>());
    const auto number = [](int n) { return std::to_string(n); };
    const auto some = [&](int n, const std::string& what) { return number(n) + what + (n > 1 || (n == 0 && !french) ? "s" : ""); };
    const auto before = [&](int n) { return ", " + number(n) + (french ? " il y a " + length : " " + length + " ago"); };
    // English names of the log, and French ones.
    static const std::map<std::string, std::string> names = {{"Gorillas", "Gorilles"}, {"Humans", "Humains"}, {"Goats", "Ch\u00e8vres"}, {"Rabbits", "Lapins"}};
    const std::string colon = french ? " : " : ": ";

    std::vector<std::string> lines;
    for (const Group& g : kGroups) {
        const std::string name = g.species, title = french ? names.at(name) : name;
        if (!all && std::none_of(named.begin(), named.end(), [&](const std::string& n) { return n.substr(1) == name.substr(1); })) continue;
        lines.push_back(title + colon + number(total(now, g)) + say(" now (", " maintenant (") + some(alive(now, g.males), say(" male", " m\u00e2le")) + ", " + some(alive(now, g.females), say(" female", " femelle")) +
                        ", " + number(alive(now, g.children)) + say(" children)", " petits)") + before(total(states[start], g)) + ".");
        int born = 0, bornLately = 0, dead = 0, deadLately = 0;
        std::map<std::string, int> causes;
        for (const Cause& c : kCauses)
            if (has(std::string(" (") + c.asked + ")") && !has(" (birth|naissance)")) causes[french ? c.french : c.english] = 0;  // asked: "0 of hunger" is an answer
        for (size_t i = 0; i < states.size(); ++i) {
            const json& s = states[i];
            const int b = s.contains("births") ? s["births"].value(name, 0) : 0;
            born += b, bornLately += i > start ? b : 0;
            if (!s.contains("deaths") || !s["deaths"].contains(name)) continue;
            for (const auto& [cause, count] : s["deaths"][name].items()) {
                const int n = count.get<int>();
                dead += n, deadLately += i > start ? n : 0;
                const auto known = std::find_if(std::begin(kCauses), std::end(kCauses), [&](const Cause& c) { return cause.starts_with(c.start); });
                causes[known == std::end(kCauses) ? cause : french ? known->french : known->english] += n;
            }
        }
        const std::string since = say(" since the start, ", " depuis le d\u00e9but, "), lately = french ? " dans les " + length.substr(0, length.find(' ')) + " derni\u00e8res min." : " in the last " + length + ".";
        if (births) lines.push_back(say("Births: ", "Naissances : ") + number(born) + since + number(bornLately) + lately);
        if (deaths) {
            std::string line = say("Deaths: ", "Morts : ") + number(dead) + since + number(deadLately) + lately, list;
            for (const auto& [cause, n] : causes) list += (list.empty() ? "" : "; ") + number(n) + " " + cause;
            lines.push_back(line + (list.empty() ? "" : say(" Since the start: ", " Depuis le d\u00e9but : ") + list + "."));
        }
    }
    const auto count = [&](const char* key, const std::string& title, const std::string& end = "") {
        lines.push_back(title + colon + number(now.value(key, 0)) + say(" now", " maintenant") + before(states[start].value(key, 0)) + end + ".");
    };
    if (birds) lines.push_back(say("Birds: ", "Oiseaux : ") + number(alive(now, "Birds")) + say(". Their number never changes.", ". Leur nombre ne change jamais."));
    if (trees) count("trees", say("Trees", "Arbres"), ", " + number(states.front().value("trees", 0)) + say(" at the start", " au d\u00e9but"));
    if (fruits) count("fruits", say("Ripe fruits", "Fruits m\u00fbrs"));
    if (houses) count("houses", say("Houses", "Maisons")), count("ruins", say("Ruins", "Ruines"));
    std::string result;
    for (const std::string& line : lines) result += (result.empty() ? "" : "\n") + line;
    return result;
}
