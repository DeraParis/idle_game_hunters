#include "assistant/GameLog.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>

#include <nlohmann/json.hpp>

#include "backend/Simulation.hpp"

namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;  // keeps the order of the keys

// The log of the previous game takes the name of its date.
static void putAside(const fs::path& log, const fs::path& folder) {
    if (!fs::exists(log)) return;
    std::ifstream file(log);
    std::string line;
    std::getline(file, line);
    const auto first = Json::parse(line, nullptr, false);
    std::string name = first.is_object() && first.contains("date") && first["date"].is_string() ? first["date"].get<std::string>() : "unknown";
    std::replace_if(name.begin(), name.end(), [](char c) { return !std::isalnum(static_cast<unsigned char>(c)); }, '-');
    fs::create_directories(folder);
    fs::path target = folder / (name + ".jsonl");
    for (int i = 2; fs::exists(target); ++i) target = folder / (name + "_" + std::to_string(i) + ".jsonl");
    fs::rename(log, target);
}

GameLog::GameLog(const fs::path& folder, int seed, double seconds) : seconds_(seconds) {
    putAside(folder / "log.jsonl", folder / "logs");
    file_.open(folder / "log.jsonl");
    char date[32];
    const std::time_t now = std::time(nullptr);
    std::strftime(date, sizeof date, "%Y-%m-%dT%H:%M:%S", std::localtime(&now));
    file_ << Json{{"type", "start"}, {"date", date}, {"seed", seed}}.dump() << std::endl;
    if (!file_) throw std::runtime_error("cannot write " + (folder / "log.jsonl").string());
}

void GameLog::note(const Simulation& simulation, const std::string& type, const std::string& text) {
    file_ << Json{{"type", type}, {"time", std::round(simulation.census().time())}, {"text", text}}.dump(-1, ' ', false, Json::error_handler_t::replace) << std::endl;
}

// Counts the births and the deaths since the last look.
template <class Creatures>
void GameLog::follow(const std::string& name, const Creatures& creatures, double time, std::vector<std::string>& news) {
    std::set<int>& alive = alive_[name];
    std::set<int> now;
    std::map<std::string, Count> sexes = {{"male", {}}, {"female", {}}};
    std::map<std::string, std::string> causes;  // of the last death of an adult of each sex
    for (const auto& c : creatures) {
        const std::string sex = c.sex == Sex::Male ? "male" : "female";
        if (c.isAlive()) {
            now.insert(c.id);
            ++(c.isAdult() ? sexes[sex].adults : sexes[sex].young);
            if (started_ && !alive.count(c.id)) ++births_[name];
        } else if (alive.erase(c.id)) {
            ++deaths_[name][c.causeOfDeath];
            if (c.isAdult()) causes[sex] = c.causeOfDeath;
        }
    }
    for (const int id : alive)
        if (!now.count(id)) ++deaths_[name]["Unknown"];  // the body has already disappeared
    alive = std::move(now);

    for (const auto& [sex, count] : sexes) {
        if (count.adults > 0 || sexes_[name][sex].adults == 0) continue;
        const std::string one = name == "Humans" ? (sex == "male" ? "man" : "woman") : sex + " " + char(std::tolower(name[0])) + name.substr(1, name.size() - 2);
        const std::string cause = causes.count(sex) ? causes[sex] : "Unknown";
        const std::string text = "The last " + one + " died at " + clockText(time) + " (" + cause + "). " +
                                 (count.young > 0 ? "Young " + sex + "s that can still grow up: " + std::to_string(count.young) + "." : "There is no young " + sex + " left either: " + name + " will disappear.");
        file_ << Json{{"type", "last"}, {"time", std::round(time)}, {"species", name}, {"sex", sex}, {"cause", cause}, {"young", count.young}, {"text", text}}.dump() << std::endl;
        // Fathers die after a birth, so this happens often: the player is told once, and when no young one is left.
        if (told_.insert(name + sex).second || count.young == 0) news.push_back(text);
    }
    sexes_[name] = std::move(sexes);
}

std::vector<std::string> GameLog::update(const Simulation& simulation) {
    const double time = simulation.census().time();
    std::vector<std::string> news;
    if (time < nextLook_) return news;
    nextLook_ = time + 1;
    follow("Gorillas", simulation.gorillas().gorillas(), time, news);
    follow("Humans", simulation.humans().humans(), time, news);
    follow("Goats", simulation.goats().animals(), time, news);
    follow("Rabbits", simulation.rabbits().animals(), time, news);
    started_ = true;
    if (time < nextState_) return news;
    nextState_ += seconds_;
    writeState(simulation);
    return news;
}

void GameLog::writeState(const Simulation& simulation) {
    Json line = {{"type", "state"}, {"time", std::round(simulation.census().time())}};
    for (const auto& series : simulation.census().series()) line["alive"][series.name] = series.now;
    for (const auto& [species, sexes] : sexes_)
        for (const auto& [sex, count] : sexes) line["young"][species][sex] = count.young;
    int fruits = 0, places = 0, trees = 0, built = 0, ruins = 0;
    for (const Tree& tree : simulation.world().forest.trees()) {
        if (!tree.standing) continue;
        ++trees;
        fruits += tree.ripeFruits();
        places += int(tree.fruits.size());
    }
    for (const House& house : simulation.world().houses) built += house.isBuilt(), ruins += house.isRuin();
    line["trees"] = trees;
    line["fruits"] = fruits;
    line["fruit_places"] = places;
    line["houses"] = built;
    line["ruins"] = ruins;
    if (!births_.empty()) line["births"] = births_;
    if (!deaths_.empty()) line["deaths"] = deaths_;
    births_.clear();
    deaths_.clear();
    file_ << line.dump() << std::endl;
}
