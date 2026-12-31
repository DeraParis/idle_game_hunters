#include "assistant/Chat.hpp"

#include <chrono>
#include <ctime>
#include <fstream>

#include <nlohmann/json.hpp>

namespace fs = std::filesystem;

namespace {
constexpr size_t kMostMessages = 100, kLongestText = 2000;
constexpr std::uintmax_t kLongestRead = 1 << 20;  // of an old and long conversation, only the end
constexpr auto kSilence = std::chrono::seconds(15);  // without news, the AI has stopped

// Without the characters that cannot be drawn. The AI may write anything.
std::string clean(const std::string& text) {
    std::string result;
    for (const char c : text)
        if (c == '\n' || c == '\t' || (static_cast<unsigned char>(c) >= 32 && c != 127)) result += c == '\t' ? ' ' : c;
    while (!result.empty() && (result.back() == '\n' || result.back() == ' ')) result.pop_back();
    if (result.size() <= kLongestText) return result;
    size_t end = kLongestText;
    while (end > 0 && (result[end] & 0xC0) == 0x80) --end;  // not in the middle of a character
    return result.substr(0, end) + "...";
}
}  // namespace

bool Chat::update(double now) {
    if (now < nextRead_) return false;
    nextRead_ = now + 0.25;
    readStatus();
    std::error_code error;
    const std::uintmax_t size = fs::file_size(file(), error);
    if (error || size == read_) return false;
    if (size < read_) read_ = 0, messages_.clear();  // it was replaced
    std::ifstream input(file(), std::ios::binary);
    const bool skipped = size - read_ > kLongestRead;
    if (skipped) read_ = size - kLongestRead;
    input.seekg(std::streamoff(read_));
    std::string added(size_t(size - read_), '\0');
    input.read(added.data(), std::streamsize(added.size()));
    added.resize(size_t(input.gcount()));

    bool any = false;
    size_t start = 0;
    if (skipped) start = std::min(added.find('\n'), added.size() - 1) + 1;  // a line cut in two
    // A line without its end is still being written: it is read the next time.
    for (size_t end; (end = added.find('\n', start)) != std::string::npos; start = end + 1) {
        const auto line = nlohmann::json::parse(added.begin() + std::ptrdiff_t(start), added.begin() + std::ptrdiff_t(end), nullptr, false);
        if (!line.is_object() || !line.contains("from") || !line.contains("text") || !line["from"].is_string() || !line["text"].is_string()) continue;
        const std::string text = clean(line["text"].get<std::string>());
        if (text.empty()) continue;
        messages_.push_back({line["from"].get<std::string>(), text});
        any = true;
        ++received_;
    }
    read_ += start;
    if (messages_.size() > kMostMessages) messages_.erase(messages_.begin(), messages_.end() - std::ptrdiff_t(kMostMessages));
    return any;
}

void Chat::readStatus() {
    status_.clear();
    std::error_code error;
    const auto written = fs::last_write_time(folder_ / "status.txt", error);
    if (error || fs::file_time_type::clock::now() - written > kSilence) return;
    std::ifstream input(folder_ / "status.txt");
    std::string line;
    std::getline(input, line);
    line = clean(line.substr(0, 60));
    status_ = line.empty() ? "Ready" : line;
}

bool Chat::send(const std::string& from, const std::string& text) {
    char date[32];
    const std::time_t now = std::time(nullptr);
    std::strftime(date, sizeof date, "%Y-%m-%dT%H:%M:%S", std::localtime(&now));
    const nlohmann::ordered_json line = {{"date", date}, {"from", from}, {"text", clean(text)}};
    std::ofstream output(file(), std::ios::app | std::ios::binary);
    output << line.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace) + "\n";
    nextRead_ = 0;
    return bool(output.flush());
}
