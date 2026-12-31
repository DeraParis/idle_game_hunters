#pragma once
#include <filesystem>
#include <string>

// What has happened on the island, in a few lines for the AI. A small model counts badly and reads
// slowly: everything is calculated here, from the log of the game (see IA/README.md).
std::string tellStory(const std::filesystem::path& log);

// The answer to a question about numbers ("How many goats died?", "Comment vont les lapins ?"), counted in
// the log without the model. Empty if the message asks for something else.
std::string answerNumbers(const std::filesystem::path& log, const std::string& message);
