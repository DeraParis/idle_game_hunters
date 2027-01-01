#include "companion/Brain.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include <llama.h>

#pragma GCC diagnostic ignored "-Wdeprecated-declarations"  // llama_batch_get_one: simple, and the version of llama.cpp is fixed

namespace {
constexpr int kContext = 6144, kBatch = 256, kLongestAnswer = 400;  // tokens
}

Brain::Brain(const std::filesystem::path& file, int threads) : model_(nullptr, llama_model_free), context_(nullptr, llama_free) {
    llama_log_set([](ggml_log_level level, const char* text, void*) { if (level == GGML_LOG_LEVEL_ERROR) std::fputs(text, stderr); }, nullptr);
    llama_backend_init();
    llama_model_params model = llama_model_default_params();
    model.n_gpu_layers = 0;
    model_.reset(llama_model_load_from_file(file.c_str(), model));
    if (!model_) throw std::runtime_error("cannot read the model " + file.string());
    vocab_ = llama_model_get_vocab(model_.get());
    llama_context_params context = llama_context_default_params();
    context.n_ctx = kContext;
    context.n_batch = context.n_ubatch = kBatch;
    context.n_threads = context.n_threads_batch = threads;
    context_.reset(llama_init_from_model(model_.get(), context));
    if (!context_) throw std::runtime_error("not enough memory for the model");
}

Brain::~Brain() = default;

std::vector<int> Brain::tokens(const std::string& text, bool special) const {
    std::vector<int> result(text.size() + 8);
    result.resize(size_t(std::max(0, llama_tokenize(vocab_, text.data(), int(text.size()), result.data(), int(result.size()), false, special))));
    return result;
}

void Brain::read(std::vector<int> list) {
    for (size_t i = 0; i < list.size(); i += size_t(kBatch))
        if (llama_decode(context_.get(), llama_batch_get_one(list.data() + i, int(std::min(size_t(kBatch), list.size() - i)))) != 0)
            throw std::runtime_error("the model cannot read the text");
}

void Brain::learn(const std::string& instructions, const std::filesystem::path& cache) {
    const std::vector<int> list = tokens("<|im_start|>system\n" + instructions + "<|im_end|>\n", true);
    llama_context* context = context_.get();
    llama_memory_clear(llama_get_memory(context), true);
    std::vector<int> saved(size_t(kContext), 0);
    size_t count = 0;
    const bool known = std::filesystem::exists(cache) && llama_state_seq_load_file(context, cache.c_str(), 0, saved.data(), saved.size(), &count) > 0;
    saved.resize(count);
    if (!known || saved != list) {
        llama_memory_clear(llama_get_memory(context), true);
        read(list);
        llama_state_seq_save_file(context, cache.c_str(), 0, list.data(), list.size());
    }
    learnedTokens_ = list.size();
    learned_.resize(llama_state_seq_get_size(context, 0));
    learned_.resize(llama_state_seq_get_data(context, learned_.data(), learned_.size(), 0));
}

// The most probable token that the rules allow. To check all of them is slow, and the first one is
// nearly always allowed: the others are only checked if it is not.
int Brain::choose(llama_sampler& rules) const {
    const float* scores = llama_get_logits_ith(context_.get(), -1);
    const int count = llama_vocab_n_tokens(vocab_);
    const int best = int(std::max_element(scores, scores + count) - scores);
    llama_token_data first{best, scores[best], 0};
    llama_token_data_array one{&first, 1, -1, false};
    llama_sampler_apply(&rules, &one);
    if (std::isfinite(first.logit)) return best;

    std::vector<llama_token_data> all(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) all[size_t(i)] = {i, scores[i], 0};
    llama_token_data_array list{all.data(), all.size(), -1, false};
    llama_sampler_apply(&rules, &list);
    return std::max_element(list.data, list.data + list.size, [](const auto& a, const auto& b) { return a.logit < b.logit; })->id;
}

std::string Brain::ask(const std::string& question, const std::string& grammar) {
    llama_context* context = context_.get();
    llama_memory_clear(llama_get_memory(context), true);
    if (llama_state_seq_set_data(context, learned_.data(), learned_.size(), 0) == 0) throw std::runtime_error("the model has lost its instructions");
    // The question may contain anything: its text can never be taken for a command of the model.
    std::vector<int> list = tokens("<|im_start|>user\n", true);
    const std::vector<int> middle = tokens(question, false), end = tokens("<|im_end|>\n<|im_start|>assistant\n<think>\n\n</think>\n\n", true);
    list.insert(list.end(), middle.begin(), middle.end());
    list.insert(list.end(), end.begin(), end.end());
    if (learnedTokens_ + list.size() + size_t(kLongestAnswer) > size_t(kContext)) throw std::runtime_error("the question is too long");
    read(list);

    const std::unique_ptr<llama_sampler, void (*)(llama_sampler*)> rules(llama_sampler_init_grammar(vocab_, grammar.c_str(), "root"), llama_sampler_free);
    if (!rules) throw std::runtime_error("wrong grammar");
    std::string answer;
    for (int i = 0; i < kLongestAnswer; ++i) {
        const int token = choose(*rules);
        if (llama_vocab_is_eog(vocab_, token)) break;
        llama_sampler_accept(rules.get(), token);
        char piece[128];
        const int length = llama_token_to_piece(vocab_, token, piece, sizeof piece, 0, false);
        if (length > 0) answer.append(piece, size_t(length));
        read({token});
    }
    return answer;
}
