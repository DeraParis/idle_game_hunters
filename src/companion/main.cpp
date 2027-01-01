// The AI of the game. The game starts it, locked in the folder IA: see frontend/AiProcess. It reads
// the messages of the player in chat.jsonl and answers there. It proposes changes of the settings, and
// this program, not the model, writes them once the player has said yes.
#include <sched.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <thread>

#include "assistant/Chat.hpp"
#include "companion/Brain.hpp"
#include "companion/Changes.hpp"
#include "companion/Story.hpp"
#include "companion/Words.hpp"
#include "core/Parameters.hpp"

namespace fs = std::filesystem;
using nlohmann::json;

namespace {

std::string readFile(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file), {});
}

// Under another name first, so that the game never reads half a file.
void replaceFile(const fs::path& path, const std::string& text) {
    const fs::path next = path.string() + ".new";
    std::ofstream file(next, std::ios::binary);
    file << text;
    file.close();
    if (!file) throw std::runtime_error("cannot write " + path.string());
    fs::rename(next, path);
}

// Tells the game what the AI does, again and again: the model may think for a minute.
class Status {
public:
    explicit Status(fs::path file) : file_(std::move(file)), thread_([this] {
        for (int i = 0; !stop_; ++i) {
            if (i % 50 == 0) write();
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }) {}
    ~Status() {
        stop_ = true;
        thread_.join();
        std::error_code error;
        fs::remove(file_, error);
    }
    void set(const std::string& text) {
        {
            const std::lock_guard lock(mutex_);
            text_ = text;
        }
        write();
    }

private:
    void write() {
        const std::lock_guard lock(mutex_);
        std::ofstream(file_) << text_ << "\n";
    }
    fs::path file_;
    std::mutex mutex_;
    std::string text_ = "Starting";
    std::atomic<bool> stop_ = false;
    std::thread thread_;
};

std::string instructions(const json& values) {
    std::string text =
        "You are the assistant of an idle game. The player watches an island where gorillas, humans, goats, rabbits and birds live alone. "
        "You read facts about the island and help the player to understand them, or to change the settings of the game.\n"
        "Life on the island: there are mountains, meadows, rivers and the sea around. Gorillas and humans eat the fruits of the trees. Goats live on the mountains, rabbits in the meadows, and both eat nothing. "
        "A male dies after having children: this is normal. A mother dies when she has raised a son and a daughter: this is normal too. A female gorilla or human also dies after eating a fixed number of fruits (female_max_fruits). "
        "Humans cut trees to build houses, and cut trees never grow again.\n"
        "Rules for your answer:\n"
        "- Write in the language of the player's message, in one to three short sentences.\n"
        "- Use only the facts given with the question. Never invent a number. If the facts do not tell, say it.\n"
        "- \"changes\" is empty when the player only asks a question. When the player wants something to change, put one or two changes of settings there.\n"
        "- When the player wants more or fewer animals, or finds that they die too much, always propose a change: the list says which settings give more of them.\n"
        "- Only for what is not about the creatures or the fruits, such as the sea, the weather, colors or files, say that you cannot change it.\n"
        "- Say what the change does, as the list explains it.\n"
        "- Choose moderate values: between half and twice the current one.\n"
        "- You only propose. The player will answer yes or no, so never say that a change is done.\n"
        "Settings, with their value now:\n";
    for (const KnownSetting& s : knownSettings()) text += std::string(s.name) + " = " + values[s.name].dump() + ": " + s.meaning + "\n";
    const double life = values["goats.life_time"].get<double>();
    text += "Examples:\n"
            "Message: How are the goats?\n"
            "{\"answer\": \"There are 40 goats, 28 before. Most deaths are fathers, which is normal.\", \"changes\": []}\n"
            "Message: Pourquoi des lapins meurent ?\n"
            "{\"answer\": \"La plupart sont des pères, qui meurent après avoir eu des petits : c'est normal. Les autres sont morts de vieillesse.\", \"changes\": []}\n"
            "Message: Can you make it rain?\n"
            "{\"answer\": \"I cannot do that: I can only change the settings of the creatures and of the fruits.\", \"changes\": []}\n"
            "Message: Je veux que les humains chassent les gorilles\n"
            "{\"answer\": \"Je propose que les groupes d'humains attaquent les gorilles. Il y aura donc moins de gorilles.\", \"changes\": [{\"setting\": \"humans.hunt_gorillas\", \"value\": true}]}\n"
            "Message: Il n'y a pas assez de gorilles\n"
            "{\"answer\": \"Je propose que les gorilles aient plus de petits et que les femelles résistent plus longtemps à la faim.\", \"changes\": [{\"setting\": \"gorillas.max_children\", \"value\": " +
            std::to_string(values["gorillas.max_children"].get<int>() + 1) + "}, {\"setting\": \"gorillas.female_hunger_delay\", \"value\": " +
            std::to_string(int(values["gorillas.female_hunger_delay"].get<double>() * 1.5)) + "}]}\n"
            "Message: There are too many goats\n"
            "{\"answer\": \"I propose that goats have fewer children at each birth.\", \"changes\": [{\"setting\": \"goats.max_children\", \"value\": " +
            std::to_string(std::max(1, values["goats.max_children"].get<int>() - 1)) + "}, {\"setting\": \"goats.crowded_home\", \"value\": " +
            std::to_string(std::max(1, values["goats.crowded_home"].get<int>() / 2)) + "}]}\n"
            "Message: I want more goats\n"
            "{\"answer\": \"I propose that goats live longer, so that they have more children.\", \"changes\": [{\"setting\": \"goats.life_time\", \"value\": " +
            std::to_string(int(life * 1.5)) + "}]}\n";
    return text;
}

// Forces the answer into the JSON of the instructions, with settings that exist.
std::string grammar(const json& values) {
    std::string numbers, wholes, switches;
    for (const KnownSetting& s : knownSettings()) {
        std::string& list = values[s.name].is_boolean() ? switches : values[s.name].is_number_integer() ? wholes : numbers;
        list += (list.empty() ? "\"" : " | \"") + std::string(s.name) + "\"";
    }
    return "root ::= \"{\\\"answer\\\": \\\"\" char{1,600} \"\\\", \\\"changes\\\": [\" (change (\", \" change)?)? \"]}\"\n"
           "change ::= \"{\\\"setting\\\": \\\"\" (numbers middle number | wholes middle whole | switches middle switch) \"}\"\n"
           "middle ::= \"\\\", \\\"value\\\": \"\n"
           "char ::= [^\"\\\\\\x7F\\x00-\\x1F] | \"\\\\\\\"\"\n"
           "number ::= [0-9]{1,6} (\".\" [0-9]{1,3})?\n"
           "whole ::= [0-9]{1,6}\n"
           "switch ::= \"true\" | \"false\"\n"
           "numbers ::= " + numbers + "\nwholes ::= " + wholes + "\nswitches ::= " + switches + "\n";
}

// For the player, who can then judge the change without trusting the words of the model.
std::string meaningOf(const std::string& setting) {
    for (const KnownSetting& s : knownSettings())
        if (setting == s.name) return s.meaning;
    return "";
}

class Companion {
public:
    explicit Companion(fs::path folder) : folder_(std::move(folder)), status_(folder_ / "status.txt"), chat_(folder_) {
        chat_.update(0);
        answered_ = chat_.received();  // the older messages are from another game
        status_.set("Loading");
        brain_ = std::make_unique<Brain>(folder_ / "engine/model.gguf", loadParameters((folder_ / "parameters.json").string()).assistant.ai_threads);
        learn();
        status_.set("Ready");
    }

    void run() {
        for (double now = 1;; now += 0.3) {
            chat_.update(now);
            std::string message = newMessage();
            if (!message.empty()) {
                try {
                    answer(message);
                } catch (const std::exception& e) {
                    say(std::string("I cannot answer: ") + e.what());
                }
                status_.set("Ready");
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
        }
    }

private:
    void say(const std::string& text) { chat_.send("ai", text); }

    // The values are part of the instructions, which are slow to read: they stay the same as long
    // as only a few settings have changed since. The question tells the changes.
    void learn() {
        status_.set("Learning the rules");
        fs::create_directories(folder_ / "cache");
        const json now = currentValues();
        values_ = json::parse(readFile(folder_ / "cache/values.json"), nullptr, false);
        bool same = values_.is_object() && values_.size() == now.size();
        for (const KnownSetting& s : knownSettings()) same = same && values_.contains(s.name) && values_[s.name].type() == now[s.name].type();
        if (!same || differences(now).size() > 8) values_ = now;
        replaceFile(folder_ / "cache/values.json", values_.dump());
        brain_->learn(instructions(values_), folder_ / "cache/instructions.bin");
        grammar_ = grammar(values_);
    }

    json currentValues() const {
        const json parameters = json::parse(readFile(folder_ / "parameters.json"));
        json values = json::object();
        for (const KnownSetting& s : knownSettings()) values[s.name] = valueOf(parameters, s.name);
        return values;
    }
    std::vector<std::string> differences(const json& now) const {
        std::vector<std::string> list;
        for (const auto& [name, value] : now.items())
            if (value != values_[name]) list.push_back(name + " = " + value.dump());
        return list;
    }

    std::string newMessage() {
        const auto& messages = chat_.messages();
        const size_t added = std::min(chat_.received() - answered_, messages.size());
        answered_ = chat_.received();
        std::string text;
        for (size_t i = messages.size() - added; i < messages.size(); ++i)
            if (messages[i].from == "player") text += (text.empty() ? "" : "\n") + messages[i].text;
        return text;
    }

    void answer(const std::string& message) {
        if (!proposed_.empty()) {
            const std::vector<Change> changes = std::exchange(proposed_, {});
            const Reply reply = understand(message);
            if (reply == Reply::Yes) return apply(changes);
            if (reply == Reply::No) {
                for (const Change& change : changes) refused_.insert(nameOf(change));
                return say("OK, nothing changes.");
            }
            say("I drop my last proposal, and I look at your new message.");
        }
        if (const std::string numbers = answerNumbers(folder_ / "log.jsonl", message); !numbers.empty()) {
            remember(message, numbers);
            return say(numbers);  // the model often mixes up numbers
        }
        const std::string parameters = readFile(folder_ / "parameters.json");
        const std::map<std::string, int> wishes = wishesIn(message);
        if (wishes.size() == 1 && wishes.begin()->second > 0 && isOnlyWishes(message) && isLost(folder_ / "log.jsonl", wishes.begin()->first)) {
            const std::string text = isFrench(message) ? "Aucun r\u00e9glage ne peut plus les sauver dans cette partie : il ne reste aucun m\u00e2le, ou aucune femelle, m\u00eame parmi les petits."
                                                       : "No setting can save them any more in this game: no male, or no female, is left, even among the young.";
            remember(message, text);
            return say(text);
        }
        const bool simple = isSimple(message, wishes, parameters);
        json reply = {{"answer", ""}, {"changes", json::array()}};
        if (!simple) {
            status_.set("Thinking");
            reply = json::parse(brain_->ask(question(message), grammar_), nullptr, false);
        }
        if (!reply.is_object()) throw std::runtime_error("the model did not finish its answer. Please ask in another way.");

        std::string text = reply["answer"].get<std::string>(), list, refused;
        const json before = json::parse(parameters);
        std::string next = parameters;
        const auto propose = [&](const Change& change) {
            next = withChange(next, change);
            list += "\n" + change.setting + ": " + valueOf(before, change.setting).dump() + " -> " + change.value.dump() + " (" + meaningOf(change.setting) + ")";
            proposed_.push_back(change);
        };
        std::map<std::string, int> corrected;  // wishes that the program answers itself
        if (simple) corrected = wishes;
        for (const json& c : reply["changes"]) {
            Change change{c["setting"].get<std::string>(), c["value"]};
            if (valueOf(before, change.setting).is_number_float()) change.value = change.value.get<double>();
            const auto against = std::find_if(wishes.begin(), wishes.end(), [&](const auto& w) { return effectOn(w.first, change, valueOf(before, change.setting)) == -w.second; });
            if (against != wishes.end()) {
                corrected.insert(*against);
                continue;
            }
            if (valueOf(before, change.setting) == change.value) continue;
            if (const std::string reason = whyNot(next, change); !reason.empty()) {
                refused += "\n(Not possible: " + reason + ".)";
                continue;
            }
            propose(change);
        }
        if (!corrected.empty()) {
            // Keeps what already goes the right way.
            const auto isServed = [&](const std::string& species, int direction) {
                return std::any_of(proposed_.begin(), proposed_.end(), [&](const Change& c) { return effectOn(species, c, valueOf(before, c.setting)) == direction; });
            };
            text = usualAnswer(corrected, propose, next, isServed, isFrench(message));
        }
        remember(message, text);
        if (!list.empty()) text += "\n\nProposal:" + list + "\nApply it? Answer yes (oui) or no (non).";
        say(text + refused);
    }

    // A clear request needs no model, which is slow. But the model takes over if the player has already
    // refused the usual changes.
    bool isSimple(const std::string& message, const std::map<std::string, int>& wishes, const std::string& parameters) const {
        return isOnlyWishes(message) && std::all_of(wishes.begin(), wishes.end(), [&](const auto& wish) { return !usualChange(parameters, wish.first, wish.second, refused_).setting.empty(); });
    }

    // For a clear request, or if the model went the wrong way: its words are then wrong too. A usual
    // change replaces its own, unless another one already does what the player wants.
    std::string usualAnswer(const std::map<std::string, int>& wishes, const std::function<void(const Change&)>& propose, const std::string& parameters,
                            const std::function<bool(const std::string&, int)>& isServed, bool french) const {
        static const std::map<std::string, std::string> names = {{"gorillas", "gorilles"}, {"humans", "humains"}, {"goats", "ch\u00e8vres"}, {"rabbits", "lapins"}};
        std::string wanted;
        bool found = false;
        for (const auto& [species, direction] : wishes) {
            wanted += (wanted.empty() ? "" : ", ") + std::string(french ? (direction > 0 ? "plus de " : "moins de ") + names.at(species) : (direction > 0 ? "more " : "fewer ") + species);
            if (isServed(species, direction)) found = true;
            else if (const Change change = usualChange(parameters, species, direction, refused_); !change.setting.empty()) propose(change), found = true;
        }
        if (!found) return french ? "Je n'ai pas trouv\u00e9 de r\u00e9glage pour avoir " + wanted + "." : "I found no setting to get " + wanted + ".";
        return french ? "Pour avoir " + wanted + ", voici ma proposition." : "To get " + wanted + ", here is my proposal.";
    }

    void remember(const std::string& message, const std::string& answer) {
        lastMessage_ = message.substr(0, 250);
        lastAnswer_ = answer.substr(0, 250);
    }

    void apply(const std::vector<Change>& changes) {
        std::string text = readFile(folder_ / "parameters.json");
        for (const Change& change : changes) {
            if (const std::string reason = whyNot(text, change); !reason.empty()) return say("I cannot do it any more: " + reason + ".");
            text = withChange(text, change);
        }
        replaceFile(folder_ / "parameters.json", text);  // the game then says what has changed
    }

    std::string question(const std::string& message) const {
        std::string text;
        if (!lastMessage_.empty()) text += "Before, the player wrote: " + lastMessage_ + "\nand you answered: " + lastAnswer_ + "\n\n";
        text += "Facts now, already calculated:\n" + tellStory(folder_ / "log.jsonl", message);
        const auto changed = differences(currentValues());
        if (!changed.empty()) text += "Settings that have another value now:";
        for (const std::string& one : changed) text += " " + one + ";";
        if (!changed.empty()) text += "\n";
        text += howToChange(message);
        return text + "\nAnswer this new message of the player" + (isFrench(message) ? " in French" : " in English") + ":\n" + message;
    }

    fs::path folder_;
    Status status_;
    Chat chat_;
    size_t answered_ = 0;
    std::unique_ptr<Brain> brain_;
    json values_;  // that the model has read
    std::string grammar_;
    std::vector<Change> proposed_;
    std::set<std::string> refused_;  // settings with the value that the player did not want
    std::string lastMessage_, lastAnswer_;  // more would be slow to read, and the model would repeat it
};

}  // namespace

int main(int argc, char** argv) {
    const sched_param none{};
    sched_setscheduler(0, SCHED_IDLE, &none);  // the game comes first: the AI only takes the time that is left
    try {
        Companion companion(argc > 1 ? argv[1] : "/IA");
        const bool onlyLearn = argc > 2 && std::string(argv[2]) == "--learn";  // at the installation
        if (!onlyLearn) companion.run();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "AI: %s\n", e.what());
        return 1;
    }
}
