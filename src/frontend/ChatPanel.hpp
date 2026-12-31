#pragma once
#include "assistant/Chat.hpp"
#include "frontend/Input.hpp"
#include "frontend/Painter.hpp"

// Conversation with the AI, on the right of the window. Its title hides or shows the rest.
class ChatPanel {
public:
    ChatPanel(const AssistantParameters& parameters, const HudParameters& style) : p_(parameters), style_(style) {}

    bool covers(float x, float y) const { return x >= left_ && x < right_ && y >= top_ && y < bottom_; }  // in pixels
    void click(float x, float y);  // anywhere in the window
    void scroll(float notches) { scroll_ += notches * 60; }

    bool isTyping() const { return typing_; }
    // Keys of this frame. Returns the message to send, or nothing.
    std::string write(const Requests& requests);
    void showLast() { scroll_ = 0; }

    // In the right part of an area of this size, in pixels. time: in seconds.
    void draw(const Painter& painter, const Chat& chat, int width, int height, int windowHeight, float pixelScale, double time);
    float width() const { return right_ - left_; }

private:
    AssistantParameters p_;
    HudParameters style_;
    bool open_ = true, typing_ = false;
    std::string text_;  // not sent yet
    float scroll_ = 0;  // towards the old messages, in window units
    float left_ = 0, top_ = 0, right_ = 0, bottom_ = 0, titleBottom_ = 0, inputTop_ = 0;  // where it was drawn
    Label title_, status_, input_, empty_;
    struct Line { Label name, text; };
    std::vector<Line> lines_;  // the last message first
};
