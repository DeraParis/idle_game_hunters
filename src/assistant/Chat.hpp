#pragma once
#include <filesystem>
#include <string>
#include <vector>

// Conversation between the player, the game and the AI. It is a file that both sides only add
// lines to: see IA/README.md. The AI is another program: the two never wait for each other.
class Chat {
public:
    struct Message {
        std::string from, text;  // from: "player", "ai" or "game"
    };

    explicit Chat(std::filesystem::path folder) : folder_(std::move(folder)) {}

    // Reads what is new, a few times per second. True if there is something.
    bool update(double now);
    // Adds a message to the file; update() then reads it like the others. False if it cannot be written.
    bool send(const std::string& from, const std::string& text);

    const std::vector<Message>& messages() const { return messages_; }  // the last ones
    size_t received() const { return received_; }  // number of messages since the start, even forgotten
    // What the AI does now, in its own words. Empty if no AI runs.
    const std::string& status() const { return status_; }

private:
    std::filesystem::path file() const { return folder_ / "chat.jsonl"; }
    void readStatus();

    std::filesystem::path folder_;
    std::vector<Message> messages_;
    std::string status_;
    size_t received_ = 0;
    std::uintmax_t read_ = 0;  // bytes
    double nextRead_ = 0;
};
