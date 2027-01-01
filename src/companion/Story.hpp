#pragma once
#include <filesystem>
#include <string>

// What has happened on the island, in a few lines for the AI. A small model counts badly and reads
// slowly: everything is calculated here, from the log of the game (see IA/README.md).
// With a question, only what it is about: the model takes 0.04 s to read each word.
std::string tellStory(const std::filesystem::path& log, const std::string& question = "");
// True if no setting can save this species: nobody is left, or no male, or no female.
bool isLost(const std::filesystem::path& log, const std::string& species);

// The answer to a question about numbers ("How many goats died?", "Comment vont les lapins ?",
// "When did the last man die?", "Why are there fewer gorillas?"), counted in
// the log without the model. Empty if the message asks for something else.
std::string answerNumbers(const std::filesystem::path& log, const std::string& message);
