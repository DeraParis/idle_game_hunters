#include "frontend/ChatPanel.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

void ChatPanel::click(float x, float y) {
    const bool inside = covers(x, y);
    if (inside && y < titleBottom_) open_ = !open_, typing_ = false;
    else typing_ = inside && y >= inputTop_;
}

std::string ChatPanel::write(const Requests& requests) {
    if (!typing_) {
        if (requests.enter) open_ = typing_ = true;
        return "";
    }
    for (int i = 0; i < requests.erased; ++i) eraseLast(text_);
    for (const char c : requests.typed) text_ += c == '\n' || c == '\r' || c == '\t' ? ' ' : c;
    if (text_.size() > 1000) {
        while (text_.size() > 1000) eraseLast(text_);
    }
    if (requests.escape) typing_ = false;
    if (!requests.enter) return "";
    std::string message = std::exchange(text_, "");
    if (message.find_first_not_of(' ') == std::string::npos) typing_ = false, message.clear();
    showLast();
    return message;
}

void ChatPanel::draw(const Painter& painter, const Chat& chat, int width, int height, int windowHeight, float scale, double time) {
    const float margin = style_.margin * scale, textSize = style_.text_size * scale;
    const float panelWidth = std::min(p_.chat_width * scale, float(width));
    const auto text = [&](const Label& label, float x, float y, float opacity) { painter.draw(label, x, y, style_.text_color, opacity); };
    title_.text = open_ ? "AI chat  –" : "AI chat  +";
    painter.prepare(title_, textSize, true);
    status_.text = chat.status().empty() ? "No AI is running" : chat.status();
    painter.prepare(status_, textSize * 0.85f);

    right_ = float(width);
    left_ = right_ - (open_ ? panelWidth : float(title_.width) + 2 * margin);
    top_ = 0;
    titleBottom_ = top_ + float(title_.height) + 1.5f * margin;
    bottom_ = open_ ? float(height) : titleBottom_;
    inputTop_ = bottom_;
    painter.rectangle(left_, top_, right_ - left_, bottom_ - top_, style_.panel_color, style_.panel_opacity);
    const float x = left_ + margin, inside = right_ - left_ - 2 * margin;
    text(title_, x, top_ + 0.75f * margin, 1);
    if (!open_) return;
    text(status_, right_ - margin - float(status_.width), top_ + 0.75f * margin + float(title_.height - status_.height) / 2, 0.7f);

    // What the player writes. A long message shows its end.
    const bool cursor = typing_ && std::fmod(time, 1.0) < 0.5;
    const bool hint = text_.empty() && !typing_;
    input_.text = hint ? "Click here or press Enter to write" : text_ + (cursor ? "|" : " ");
    input_.wrap = inside - margin;
    painter.prepare(input_, textSize);
    const float line = textSize * 1.25f, inputHeight = std::clamp(float(input_.height), line, 6 * line) + margin;
    inputTop_ = std::max(titleBottom_, bottom_ - inputHeight - margin);
    painter.rectangle(x, inputTop_, inside, inputHeight, style_.text_color, typing_ ? 0.2f : 0.1f);
    painter.clip(x, inputTop_ + margin / 2, inside, inputHeight - margin, windowHeight);
    text(input_, x + margin / 2, inputTop_ + inputHeight - margin / 2 - float(std::max(input_.height, int(line))), hint ? 0.6f : 1);
    painter.unclip();

    // From the last message, at the bottom, to the first one that is visible.
    const auto& messages = chat.messages();
    const float areaTop = titleBottom_, areaBottom = inputTop_ - margin / 2;
    painter.clip(left_, areaTop, right_ - left_, areaBottom - areaTop, windowHeight);
    if (messages.empty()) {
        empty_.text = "Your messages, the answers of the AI and the changes of the settings appear here.";
        empty_.wrap = inside;
        painter.prepare(empty_, textSize);
        text(empty_, x, areaTop, 0.6f);
    }
    if (lines_.size() < messages.size()) lines_.resize(messages.size());
    float total = 0;
    for (size_t i = 0; i < messages.size(); ++i) {
        const Chat::Message& m = messages[messages.size() - 1 - i];
        Line& l = lines_[i];
        l.name.text = m.from == "player" ? "You" : m.from == "ai" ? "AI" : "Game";
        l.text.text = m.text;
        l.text.wrap = inside;
        painter.prepare(l.name, textSize * 0.85f, true);
        painter.prepare(l.text, textSize);
        total += float(l.name.height + l.text.height) + margin;
    }
    scroll_ = std::clamp(scroll_, 0.0f, std::max(0.0f, total - (areaBottom - areaTop)) / scale);
    float y = areaBottom + scroll_ * scale;
    for (size_t i = 0; i < messages.size() && y > areaTop; ++i) {
        const Chat::Message& m = messages[messages.size() - 1 - i];
        const Line& l = lines_[i];
        y -= float(l.name.height + l.text.height) + margin;
        if (y > areaBottom) continue;
        const bool isGame = m.from != "player" && m.from != "ai";
        painter.draw(l.name, x, y, m.from == "player" ? p_.player_color : isGame ? style_.text_color : p_.ai_color, isGame ? 0.6f : 1);
        text(l.text, x, y + float(l.name.height), isGame ? 0.7f : 1);
    }
    painter.unclip();
}
