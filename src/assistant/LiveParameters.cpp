#include "assistant/LiveParameters.hpp"

#include <fstream>
#include <functional>
#include <set>
#include <stdexcept>

#include <nlohmann/json.hpp>

namespace fs = std::filesystem;
using nlohmann::json;

static std::string readFile(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file), {});
}

// Calls visit(name, before, after) for each value that is different. Throws for a name that does not exist.
static void compare(const std::string& name, const json& before, const json& after,
                    const std::function<void(const std::string&, const json&, const json&)>& visit) {
    if (!before.is_object() || !after.is_object()) {
        if (before != after) visit(name, before, after);
        return;
    }
    for (const auto& [key, value] : after.items()) {
        const std::string full = name.empty() ? key : name + "." + key;
        if (!before.contains(key)) throw std::runtime_error("unknown setting " + full);
        compare(full, before[key], value, visit);
    }
}

bool LiveParameters::isLive(const std::string& name) {
    static const std::set<std::string> sections = {"fruits", "creatures", "gorillas", "humans", "goats", "rabbits", "birds"};
    static const std::set<std::string> atTheStart = {
        "fruits.min_per_tree", "fruits.max_per_tree", "fruits.radius", "fruits.colors", "creatures.updates_per_second", "creatures.max_slope",
        "goats.mountain_height", "rabbits.meadow_size", "birds.flock_count", "birds.min_per_flock", "birds.max_per_flock",
        "birds.wingspan", "birds.colors", "birds.ceiling_mountain_ratio"};
    return sections.count(name.substr(0, name.find('.'))) && !atTheStart.count(name) && !name.ends_with(".initial_males") && !name.ends_with(".initial_females");
}

LiveParameters::LiveParameters(fs::path file) : file_(std::move(file)), accepted_(readFile(file_)), seen_(accepted_) {
    std::error_code error;
    written_ = fs::last_write_time(file_, error);
}

std::optional<LiveParameters::Update> LiveParameters::update(double now) {
    if (now < nextLook_) return std::nullopt;
    nextLook_ = now + 0.5;
    std::error_code error;
    const auto written = fs::last_write_time(file_, error);
    if (error) return std::nullopt;  // being replaced
    if (written != written_) {  // waits until nobody writes it any more
        written_ = written;
        pending_ = true;
        return std::nullopt;
    }
    if (!pending_) return std::nullopt;
    pending_ = false;
    const std::string text = readFile(file_);
    if (text == seen_) return std::nullopt;
    seen_ = text;
    try {
        const Parameters parameters = parseParameters(text);
        std::string live, later;
        compare("", json::parse(accepted_), json::parse(text), [&](const std::string& name, const json& before, const json& after) {
            std::string& list = isLive(name) ? live : later;
            list += (list.empty() ? "" : ", ") + name + " " + before.dump() + " -> " + after.dump();
        });
        accepted_ = text;
        if (live.empty() && later.empty()) return std::nullopt;  // only its presentation
        std::string message;
        if (!live.empty()) message = "Changed now: " + live + ".";
        if (!later.empty()) message += (message.empty() ? "" : "\n") + ("At the next start: " + later + ".");
        return Update{parameters, message};
    } catch (const std::exception& e) {
        return Update{std::nullopt, "Settings refused, nothing has changed: " + std::string(e.what())};
    }
}
