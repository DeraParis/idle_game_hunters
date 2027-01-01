#pragma once
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

struct llama_model;
struct llama_context;
struct llama_vocab;
struct llama_sampler;

// The language model, run by llama.cpp on the processor. The start of each question is always the
// same: it is read once, then kept in memory and in a file, because reading is slow.
class Brain {
public:
    Brain(const std::filesystem::path& model, int threads);
    ~Brain();
    Brain(const Brain&) = delete;
    Brain& operator=(const Brain&) = delete;

    // instructions: the text that never changes. cache: the file that keeps its reading.
    void learn(const std::string& instructions, const std::filesystem::path& cache);
    // The answer follows the grammar (GBNF). Throws if the question is too long.
    std::string ask(const std::string& question, const std::string& grammar);

private:
    std::vector<int> tokens(const std::string& text, bool special) const;
    void read(std::vector<int> tokens);
    int choose(llama_sampler& rules) const;

    std::unique_ptr<llama_model, void (*)(llama_model*)> model_;
    std::unique_ptr<llama_context, void (*)(llama_context*)> context_;
    const llama_vocab* vocab_ = nullptr;
    std::vector<uint8_t> learned_;
    size_t learnedTokens_ = 0;
};
