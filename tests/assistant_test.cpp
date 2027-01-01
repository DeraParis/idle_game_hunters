// Checks the files exchanged with the AI: chat, log of the game, settings changed while it runs.
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <thread>

#include <nlohmann/json.hpp>

#include "assistant/Chat.hpp"
#include "assistant/GameLog.hpp"
#include "assistant/LiveParameters.hpp"
#include "backend/Simulation.hpp"
#include "companion/Changes.hpp"
#include "companion/Story.hpp"
#include "companion/Words.hpp"

namespace fs = std::filesystem;
using nlohmann::json;

static std::map<std::string, int> violations;
static void check(bool ok, const std::string& rule) { if (!ok) ++violations[rule]; }

static void write(const fs::path& path, const std::string& text, bool add = false) {
    std::ofstream(path, add ? std::ios::app : std::ios::trunc) << text;
}
static std::string read(const fs::path& path) {
    std::ifstream file(path);
    return std::string(std::istreambuf_iterator<char>(file), {});
}
static std::vector<json> readLines(const fs::path& path) {
    std::ifstream file(path);
    std::vector<json> lines;
    for (std::string line; std::getline(file, line);) lines.push_back(json::parse(line));
    return lines;
}

static void testChat(const fs::path& folder) {
    Chat chat(folder);
    double now = 0;
    const auto look = [&] { return chat.update(now += 1); };
    check(!look() && chat.messages().empty() && chat.status().empty(), "an empty folder is an empty chat");
    check(chat.send("player", "Où sont les \"chèvres\" ?\n") && look() && chat.messages().size() == 1, "a message is read again");
    check(chat.messages().back().from == "player" && chat.messages().back().text == "Où sont les \"chèvres\" ?", "the text does not change");
    write(folder / "chat.jsonl", R"({"from":"ai","te)", true);
    check(!look() && chat.messages().size() == 1, "waits for the end of a line");
    write(folder / "chat.jsonl", "xt\":\"On the mountains.\"}\n", true);
    check(look() && chat.messages().size() == 2 && chat.messages().back().text == "On the mountains.", "a line written in two parts");
    write(folder / "chat.jsonl", "nonsense\n\n[1]\n{\"from\":1,\"text\":\"a\"}\n{\"from\":\"ai\"}\n{\"from\":\"ai\",\"text\":\"\"}\n{\"from\":\"ai\",\"text\":\"\xff\"}\n", true);
    check(!look() && chat.messages().size() == 2, "wrong lines are ignored");
    chat.send("ai", std::string(100000, 'x'));
    check(look() && chat.messages().back().text.size() < 2100, "a long text is cut");
    for (int i = 0; i < 300; ++i) chat.send("ai", std::to_string(i));
    check(look() && chat.messages().size() == 100 && chat.messages().back().text == "299", "keeps the last messages");
    check(Chat(folder).messages().empty(), "reads only when asked");
    write(folder / "chat.jsonl", "{\"from\":\"ai\",\"text\":\"new\"}\n");
    check(look() && chat.messages().size() == 1, "the file can be replaced");
    write(folder / "status.txt", "Thinking\n");
    look();
    check(chat.status() == "Thinking", "status of the AI");
    fs::last_write_time(folder / "status.txt", fs::file_time_type::clock::now() - std::chrono::seconds(60));
    look();
    check(chat.status().empty(), "an old status means that the AI has stopped");
}

static void testLive(const fs::path& folder, const std::string& original) {
    const fs::path path = folder / "parameters.json";
    write(path, original);
    LiveParameters live(path);
    double now = 0;
    const auto change = [&](const std::string& text) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));  // another date for the file
        write(path, text);
        std::optional<LiveParameters::Update> found;
        for (int i = 0; i < 4 && !found; ++i) found = live.update(now += 1);
        return found;
    };
    check(!live.update(now += 1) && !change(original), "the same file changes nothing");
    json p = json::parse(original);
    check(!change(p.dump()), "another presentation changes nothing");
    p["humans"]["growth_time"] = 100;
    p["terrain"]["seed"] = 5;
    const auto good = change(p.dump());
    check(good && good->parameters && good->parameters->humans.growth_time == 100, "a setting is read during the game");
    check(good && good->text.find("Changed now: humans.growth_time") == 0 && good->text.find("At the next start: terrain.seed") != std::string::npos, "says what has changed");
    const auto refused = [&](json changed, const char* rule) {
        const auto update = change(changed.dump());
        check(update && !update->parameters && update->text.find("refused") != std::string::npos, rule);
    };
    json bad = p;
    bad["humans"]["speed"] = 3;
    refused(bad, "an unknown setting is refused");
    bad = p, bad["humans"].erase("run_speed");
    refused(bad, "a missing setting is refused");
    bad = p, bad["humans"]["run_speed"] = -1;
    refused(bad, "a negative setting is refused");
    bad = p, bad["rabbits"]["max_children"] = 1000;
    refused(bad, "too many children are refused");
    bad = p, bad["hud"]["font"] = "/etc/passwd";
    refused(bad, "a font outside the game is refused");
    const auto broken = change("{ \"humans\": ");
    check(broken && !broken->parameters, "half a file is refused");
    p["humans"]["growth_time"] = 200;
    const auto again = change(p.dump());
    check(again && again->parameters && again->text == "Changed now: humans.growth_time 100 -> 200.", "goes on after an error");
}

// Each setting that can change during the game, at 0 and ten times larger: the game must go on.
// Only the last minutes are kept, and the log goes on after each cleaning.
static void testCleaning(const fs::path& folder, const Parameters& p) {
    Simulation simulation(p);
    GameLog log(folder, 5, 10, 120 / 3600.0, 5);
    log.note(simulation, "player", "old message");
    for (int i = 0; i < 20 * 300; ++i) simulation.update(0.05f, {0, 1000, 0}, {}), log.update(simulation);
    log.note(simulation, "player", "new message");
    const auto lines = readLines(folder / "log.jsonl");
    check(lines.size() > 12 && lines[0]["type"] == "start" && lines[0]["seed"] == 5, "the first line is kept");
    const double oldest = lines[1]["time"], newest = lines.back()["time"];
    check(newest >= 298 && newest - oldest >= 110 && newest - oldest <= 190, "only the last minutes are kept");
    check(lines.back()["text"] == "new message" && !fs::exists(folder / "log.jsonl.new"), "the log goes on after the cleaning");
    double before = oldest;
    int states = 0;
    for (size_t i = 1; i < lines.size(); ++i) {
        if (lines[i]["type"] != "state") continue;
        check(states++ == 0 || lines[i]["time"].get<double>() - before <= 11, "no line is lost");
        before = lines[i]["time"];
    }
    const std::string answer = answerNumbers(folder / "log.jsonl", "How are the goats?");
    check(answer.find("since the start") == std::string::npos && answer.find("Since the start") == std::string::npos && answer.find("in the last") != std::string::npos, "a log that was cleaned does not tell the whole game: " + answer);
}

// The most recent logs of earlier games are kept, and nothing else is removed.
static void testOldLogs(const fs::path& parent) {
    const fs::path folder = parent / "old", logs = folder / "logs";
    fs::create_directories(logs);
    write(logs / "notes.txt", "mine");
    for (int i = 0; i < 7; ++i) {
        const fs::path log = logs / ("game" + std::to_string(i) + ".jsonl");
        write(log, "{}\n");
        fs::last_write_time(log, fs::file_time_type::clock::now() - std::chrono::hours(i + 1));  // 0 is the most recent
    }
    write(folder / "log.jsonl", "{\"type\":\"start\",\"date\":\"2027-01-01T10:00:00\",\"seed\":1}\n");
    { GameLog log(folder, 1, 10, 3, 5); }
    check(fs::exists(logs / "2027-01-01T10-00-00.jsonl") && fs::exists(logs / "game3.jsonl") && !fs::exists(logs / "game4.jsonl") && !fs::exists(logs / "game6.jsonl"), "the 5 most recent logs are kept");
    check(fs::exists(logs / "notes.txt") && std::distance(fs::directory_iterator(logs), {}) == 6, "other files are not removed");
}

static void testExtremes(const json& original) {
    Parameters start = parseParameters(original.dump());
    start.humans.hunt_gorillas = start.humans.hunt_goats = start.humans.hunt_rabbits = true;
    Simulation simulation(start);
    const auto run = [&](int steps) { for (int i = 0; i < steps; ++i) simulation.update(0.05f, {0, 60, 0}, {}); };
    run(200);
    int accepted = 0, refused = 0;
    for (const auto& [section, settings] : original.items())
        for (const auto& [key, value] : settings.items()) {
            if (!LiveParameters::isLive(section + "." + key) || !value.is_number()) continue;
            for (const double factor : {0.0, 10.0}) {
                json p = original;
                if (value.is_number_integer()) p[section][key] = int(value.get<double>() * factor);
                else p[section][key] = value.get<double>() * factor;
                try {
                    simulation.apply(parseParameters(p.dump()));
                    ++accepted;
                } catch (const std::exception&) {
                    ++refused;
                    continue;
                }
                run(20);
                for (const auto& h : simulation.humans().humans()) check(std::isfinite(h.position.x + h.position.y + h.position.z), "positions stay real: " + key);
                for (const auto& g : simulation.gorillas().gorillas()) check(std::isfinite(g.position.x + g.position.y + g.position.z), "positions stay real: " + key);
                for (const auto& g : simulation.goats().animals()) check(std::isfinite(g.position.x + g.position.y + g.position.z), "positions stay real: " + key);
                for (const auto& flock : simulation.birds().flocks())
                    for (const auto& b : flock.birds) check(std::isfinite(b.position.x + b.position.y + b.position.z), "positions stay real: " + key);
            }
        }
    std::printf("settings at 0 and x10: %d accepted, %d refused; left: %zu gorillas, %zu humans, %zu goats, %zu rabbits\n", accepted, refused,
                simulation.gorillas().count(), simulation.humans().count(), simulation.goats().count(), simulation.rabbits().count());
}

static void testLog(const fs::path& folder, const Parameters& p) {
    {
        GameLog first(folder, 1, 10, 3, 5);
    }
    Simulation simulation(p);
    GameLog log(folder, p.terrain.seed, p.assistant.log_seconds, 1, 5);
    check(std::distance(fs::directory_iterator(folder / "logs"), {}) == 1, "the previous log is kept");
    Parameters fast = p;
    fast.goats.growth_time = fast.rabbits.growth_time = 60;
    fast.goats.life_time = fast.rabbits.life_time = 620;
    simulation.apply(fast);
    log.note(simulation, "settings", "faster");
    for (int i = 0; i < 20 * 300; ++i) simulation.update(0.05f, {0, 1000, 0}, {}), log.update(simulation);

    fast.goats.life_time = 1;  // no goat is left
    simulation.apply(fast);
    std::string news;
    for (int i = 0; i < 20 * 3; ++i) {
        simulation.update(0.05f, {0, 1000, 0}, {});
        for (const auto& text : log.update(simulation)) news += text + "\n";
    }
    check(news.find("The last male goat died at 5:0") != std::string::npos && news.find("The last female goat died at 5:0") != std::string::npos &&
          news.find("(Died of old age). There is no young female left either: Goats will disappear.") != std::string::npos, "the death of the last ones is told: " + news);
    check(answerNumbers(folder / "log.jsonl", "When did the last female goat die?").find("Female goats: the last one died at 5:0") == 0, "the log gives the time of the last death");

    const auto lines = readLines(folder / "log.jsonl");
    check(std::count_if(lines.begin(), lines.end(), [](const json& l) { return l["type"] == "last" && l["species"] == "Goats" && l["sex"] == "female"; }) == 1, "one line for the last female");
    check(lines[0]["type"] == "start" && lines[1]["type"] == "settings", "first lines");
    std::map<std::string, int> expected;
    int states = 0, births = 0;
    const auto total = [](const json& line, const std::string& what) {
        int sum = 0;
        for (const auto& [name, count] : line["alive"].items())
            if (name.find(what) != std::string::npos) sum += count.get<int>();
        return sum;
    };
    for (const json& line : lines) {
        if (line["type"] != "state") continue;
        for (const auto& [species, word] : {std::pair{"Goats", "oat"}, {"Rabbits", "abbit"}, {"Gorillas", "orilla"}}) {
            if (states == 0) expected[species] = total(line, word);
            if (line.contains("births") && line["births"].contains(species)) expected[species] += line["births"][species].get<int>(), ++births;
            if (line.contains("deaths") && line["deaths"].contains(species))
                for (const auto& [cause, count] : line["deaths"][species].items()) expected[species] -= count.get<int>(), check(cause != "Unknown" && !cause.empty(), "the causes are known");
            check(std::abs(expected[species] - total(line, word)) <= 3, "births and deaths explain the numbers");  // not counted at the same moment
        }
        for (const auto& [species, children] : {std::pair{"Goats", "Goat children"}, {"Rabbits", "Rabbit children"}, {"Gorillas", "Gorilla children"}, {"Humans", "Human children"}})
            check(std::abs(line["young"][species]["male"].get<int>() + line["young"][species]["female"].get<int>() - line["alive"][children].get<int>()) <= 3, "young males and females");
        ++states;
    }
    check(states == int(300 / p.assistant.log_seconds) || states == int(300 / p.assistant.log_seconds) + 1, "one line per period");
    check(births > 0, "births are counted");
    std::printf("log of 5 minutes: %zu lines, %zu bytes\n", lines.size(), read(folder / "log.jsonl").size());
}

static void testChanges(const std::string& original) {
    const json p = json::parse(original);
    for (const KnownSetting& s : knownSettings()) {
        const json value = valueOf(p, s.name);
        check(!value.is_null() && LiveParameters::isLive(s.name), std::string("a known setting exists and is live: ") + s.name);
        json other = value;
        if (value.is_boolean()) other = !value.get<bool>();
        else if (value.is_number_integer()) other = value.get<int>() + 1;
        else other = value.get<double>() * 0.9;
        check(whyNot(original, {s.name, other}).empty(), std::string("a small change is possible: ") + s.name + " " + whyNot(original, {s.name, other}));
        const std::string changed = withChange(original, {s.name, other});
        check(json::parse(changed) != p && json::parse(withChange(changed, {s.name, value})) == p, "a change can be undone");
        check(std::count(changed.begin(), changed.end(), '\n') == std::count(original.begin(), original.end(), '\n'), "the file keeps its lines");
    }
    const auto refused = [&](const Change& c) { check(!whyNot(original, c).empty(), "refused: " + c.setting + " " + c.value.dump()); };
    refused({"goats.life_time", 1.0});
    refused({"goats.life_time", 90000.0});
    refused({"goats.life_time", true});
    refused({"goats.life_time", valueOf(p, "goats.life_time")});
    refused({"goats.max_children", 2.5});
    refused({"goats.max_children", 0});
    refused({"humans.alone_chance", 1.5});
    refused({"humans.hunt_goats", 1});
    refused({"terrain.seed", 8});
    refused({"hud.font", "x"});
    refused({"goats.color", 1});
    refused({"nothing", 1});

    check(howToChange("Je veux plus de lapins").find("For more rabbits: raise rabbits.max_children") == 0, "how to have more rabbits");
    check(howToChange("Trop de Ch\u00e8vres et d'humains").find("For more humans") == 0 && howToChange("les ch\u00e8vres").find("goats.life_time") != std::string::npos, "how to change two species");
    check(howToChange("hello").empty(), "no species");
    for (const char* yes : {"yes", "Yes!", "oui", "Oui, merci", "OK", "ok vas y", "d'accord", "yes please", "do it", "Go ahead."}) check(understand(yes) == Reply::Yes, std::string("means yes: ") + yes);
    for (const char* no : {"no", "Non", "non merci", "No thanks!"}) check(understand(no) == Reply::No, std::string("means no: ") + no);
    for (const char* other : {"yes but only the goats", "why?", "", "yesterday", "oui mais 1000", "not now", "yes, no", "ok why", "what about the gorillas", "yes 1000"})
        check(understand(other) == Reply::Other, std::string("is another message: ") + other);
}

static void testStory(const fs::path& folder) {
    const fs::path log = folder / "story.jsonl";
    check(tellStory(log).find("nothing is known") != std::string::npos, "a story without log");
    write(log, R"({"type":"start","date":"x","seed":7}
{"type":"state","time":0,"alive":{"Men":5,"Women":5,"Human children":0,"Male goats":15,"Female goats":15,"Goat children":0,"Male gorillas":5,"Female gorillas":5},"births":{"Goats":100}}
{"type":"state","time":300,"alive":{"Men":2,"Women":1,"Human children":0,"Male goats":15,"Female goats":15,"Goat children":3},"births":{"Goats":3},"deaths":{"Humans":{"Died after having 1 child":2,"Died because of a lack of fruits":5}}}
{"type":"settings","time":310,"text":"Changed now: goats.life_time 900.0 -> 1000.0."}
{"type":"state","time":600,"alive":{"Men":0,"Women":2,"Human children":0,"Male goats":15,"Female goats":15,"Goat children":5},"births":{"Goats":2},"deaths":{"Humans":{"Died after having 3 children":1}},"fruits":10,"fruit_places":20,"trees":5,"houses":1,"ruins":0}
{"type":"sta)");
    const std::string story = tellStory(log);
    const auto has = [&](const char* text) { check(story.find(text) != std::string::npos, std::string("the story says: ") + text); };
    has("Goats: 35 now (15 males, 15 females, 5 children), 30 before. Births in the last 10 min: 5. Deaths: 0.");
    has("Deaths: 5 Died because of a lack of fruits, 3 Died after having children");
    has("Humans will disappear: no male is left.");
    has("Gorillas have disappeared");
    has("5 min ago, settings: Changed now: goats.life_time");
    check(story.size() < 2000, "the story is short");
}

static void testWords(const std::string& original) {
    const auto wish = [](const char* message, const std::map<std::string, int>& expected) { check(wishesIn(message) == expected, std::string("wish: ") + message); };
    check(plainText("O\u00f9 sont les CH\u00c8VRES, d\u2019ici ?") == " ou sont les chevres . d ici . ", "text without accents");
    for (const char* m : {"Trop de gorilles !", "There are too many gorillas", "fewer gorillas please", "Je veux moins de gorilles", "R\u00e9duis le nombre de gorilles", "Les gorilles sont trop nombreux"}) wish(m, {{"gorillas", -1}});
    for (const char* m : {"plus de lapins", "I want more rabbits", "Il n'y a pas assez de lapins", "There aren't enough rabbits", "Trop de lapins meurent", "Rabbits die too much", "Too many rabbits are dying", "Il y a trop peu de lapins", "Les lapins meurent trop vite", "fewer rabbit deaths"}) wish(m, {{"rabbits", 1}});
    wish("More goats and fewer humans", {{"goats", 1}, {"humans", -1}});
    wish("Plus de ch\u00e8vres, moins d'hommes", {{"goats", 1}, {"humans", -1}});
    for (const char* m : {"Pourquoi plus de lapins ?", "Why are there fewer goats?", "Je ne veux plus de lapins", "I don't want more goats", "more goats than rabbits", "more goat fights", "Combien de lapins ?",
                          "more goats, no, fewer goats", "Goats run too fast", "more fruits for the gorillas", "Humans kill too many goats", "hello", ""}) wish(m, {});

    for (const char* m : {"find a way to reduce rabbits", "Reduce the rabbit population", "Diminue les lapins un peu"}) wish(m, {{"rabbits", -1}});
    wish("reduce the rabbits speed", {});
    for (const char* m : {"Trop de lapins !", "find a way to reduce rabbits", "I want more goats please", "Il n'y a pas assez de gorilles", "More goats and fewer humans", "How can I get more gorillas?", "R\u00e9duis le nombre de ch\u00e8vres"})
        check(isOnlyWishes(m), std::string("only a wish: ") + m);
    for (const char* m : {"more goats in the valleys", "fewer rabbits, hunt them", "more goats but slower", "Trop de lapins meurent", "fewer female rabbits", "Plus de lapins sans changer les naissances", "more goats, set life to 2000", "hello", "Why do goats die?"})
        check(!isOnlyWishes(m), std::string("more than a wish: ") + m);

    const json p = json::parse(original);
    const auto effect = [&](const char* species, const char* setting, json value) { return effectOn(species, {setting, value}, valueOf(p, setting)); };
    check(effect("gorillas", "gorillas.max_children", 100) == 1 && effect("gorillas", "gorillas.max_children", 0) == -1, "effect of the children");
    check(effect("goats", "humans.hunt_goats", !p["humans"]["hunt_goats"].get<bool>()) == (p["humans"]["hunt_goats"].get<bool>() ? 1 : -1), "effect of the hunt");
    check(effect("goats", "rabbits.life_time", 1) == 0 && effect("humans", "humans.run_speed", 1) == 0 && effect("goats", "goats.life_time", p["goats"]["life_time"]) == 0, "no effect");
    for (const std::string species : {"gorillas", "humans", "goats", "rabbits"})
        for (const int direction : {1, -1}) {
            const Change c = usualChange(original, species, direction);
            const Change other = usualChange(original, species, direction, {nameOf(c)});
            check(!other.setting.empty() && other.setting != c.setting && effectOn(species, other, valueOf(p, other.setting)) == direction, "another change after a refusal, " + species);
            check(usualChange(original, species, direction, {nameOf(c), nameOf(other)}).setting.empty(), "nothing usual is left");
            check(!c.setting.empty() && whyNot(original, c).empty() && effectOn(species, c, valueOf(p, c.setting)) == direction, "usual change of " + species);
        }
}

static void testNumbers(const fs::path& folder) {
    const fs::path log = folder / "numbers.jsonl";
    check(answerNumbers(log, "How many goats?").find("just started") != std::string::npos, "numbers without log");
    write(log, R"({"type":"state","time":0,"alive":{"Male goats":5,"Female goats":5,"Birds":70},"trees":100,"fruits":50}
{"type":"state","time":600,"alive":{"Male goats":4,"Female goats":6,"Goat children":3,"Birds":70},"trees":98,"fruits":40,"births":{"Goats":4},"deaths":{"Goats":{"Died of old age":1}}}
{"type":"state","time":1200,"alive":{"Male goats":1,"Female goats":22,"Goat children":7,"Birds":70},"trees":90,"fruits":30,"houses":2,"births":{"Goats":9},"deaths":{"Goats":{"Died after having 2 children":3,"Died after having 1 child":1,"Killed by 3 humans":1}}}
)");
    const auto gives = [&](const char* message, const std::string& expected) {
        const std::string answer = answerNumbers(log, message);
        check(answer == expected, std::string("numbers: ") + message + " -> " + answer);
    };
    const std::string goats = "Goats: 30 now (1 male, 22 females, 7 children), 13 10 min ago.";
    gives("How many goats are there?", goats);
    gives("Combien de ch\u00e8vres ?", "Ch\u00e8vres : 30 maintenant (1 m\u00e2le, 22 femelles, 7 petits), 13 il y a 10 min.");
    gives("How are the goats?", goats + "\nBirths: 13 since the start, 9 in the last 10 min.\nDeaths: 6 since the start, 5 in the last 10 min. Since the start: 4 fathers, after a birth; 1 killed by humans; 1 of old age.");
    check(answerNumbers(log, "Combien de ch\u00e8vres sont mortes de faim ?").find("0 de faim") != std::string::npos, "a cause without deaths");
    check(answerNumbers(log, "How many goats died in the last 20 minutes?").find("6 in the last 20 min") != std::string::npos, "the asked time");
    write(log, R"({"type":"last","time":754,"species":"Humans","sex":"male","cause":"Died of hunger","young":2,"text":"x"})" "\n", true);
    gives("When did the last man die?", "Men: the last one died at 12:34 (Died of hunger). Adults now: 0.");
    gives("Quand est mort le dernier homme ?", "Hommes : mort du dernier \u00e0 12:34 (de faim). Adultes maintenant : 0.");
    gives("When did the last woman die?", "Women: there has always been at least one adult.");
    const std::string why = goats + "\nIn the last 10 min, their number has gone up: 9 births and 5 deaths.\nCauses of these deaths: 4 fathers, after a birth; 1 killed by humans.";
    gives("Why do goats die?", why);
    gives("Why are there fewer goats?", why);
    gives("Why did goats die in the last 10 minutes?", why);
    gives("Pourquoi y a-t-il moins de ch\u00e8vres ?", "Ch\u00e8vres : 30 maintenant (1 m\u00e2le, 22 femelles, 7 petits), 13 il y a 10 min.\nDans les 10 derni\u00e8res min, leur nombre a augment\u00e9 : 9 naissances et 5 morts.\n"
          "Causes de ces morts : 4 p\u00e8res, apr\u00e8s une naissance; 1 tu\u00e9s par des humains.");
    gives("Why did the last man die?", "Men: the last one died at 12:34 (Died of hunger). Adults now: 0.");
    check(isLost(log, "gorillas") && !isLost(log, "goats") && !isLost(folder / "none.jsonl", "goats"), "species that cannot be saved");
    const std::string one = tellStory(log, "Why do goats die?"), two = tellStory(log, "Les humains et les ch\u00e8vres ?");
    check(one.find("Goats: 30") != std::string::npos && one.find("Rabbits") == std::string::npos && one.find("fruits") == std::string::npos && one.size() * 2 < tellStory(log).size(), "a short story about one species");
    check(two.find("Goats: 30") != std::string::npos && two.find("Humans:") != std::string::npos && two.find("Gorillas") == std::string::npos && two.find("fruits") != std::string::npos, "a story about two species");
    check(tellStory(log, "What happens?") == tellStory(log), "the whole story without a species");
    write(folder / "lost.jsonl", R"({"type":"state","time":9,"alive":{"Men":3,"Human children":2},"young":{"Humans":{"male":2,"female":0}}})" "\n");
    check(isLost(folder / "lost.jsonl", "humans"), "the young are all males");
    gives("How many trees?", "Trees: 90 now, 98 10 min ago, 100 at the start.");
    gives("Combien d'oiseaux ?", "Oiseaux : 70. Leur nombre ne change jamais.");
    check(answerNumbers(log, "How many animals are dead?").find("Rabbits") != std::string::npos, "all the species");
    for (const char* m : {"Trop de ch\u00e8vres !", "How many children can goats have?", "Combien de temps vivent les ch\u00e8vres ?", "How many stars?", "Combien ?", "Augmente le nombre de ch\u00e8vres",
                          "How are you?", "hello", "Why do goats fight?", "Why do humans kill goats?", "Why do goats die, and can you change it?", "Why are goats faster?", "Pourquoi les humains chassent moins de ch\u00e8vres ?", "Why is the sky blue?", "more goats"}) gives(m, "");
}

int main(int argc, char** argv) {
    if (argc < 2) return std::puts("usage: assistant_test parameters.json"), 2;
    const std::string original = read(argv[1]);
    const fs::path folder = fs::temp_directory_path() / ("sdl_idle_game_test_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(folder);
    testChat(folder);
    testLive(folder, original);
    testChanges(original);
    testStory(folder);
    testWords(original);
    testNumbers(folder);
    testLog(folder, parseParameters(original));
    testCleaning(folder, parseParameters(original));
    testOldLogs(folder);
    testExtremes(json::parse(original));
    fs::remove_all(folder);
    for (const auto& [name, count] : violations) std::printf("  VIOLATION %s: %d\n", name.c_str(), count);
    std::puts(violations.empty() ? "all checks passed" : "FAILED");
    return violations.empty() ? EXIT_SUCCESS : EXIT_FAILURE;
}
