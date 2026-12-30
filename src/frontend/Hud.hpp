#pragma once
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/Parameters.hpp"
#include "frontend/Painter.hpp"

// Content of the side panel.
struct Panel {
    std::string title;
    std::string subtitle;
    std::vector<bool> slots;  // drawn as a row of squares, full or empty
    Vec3 slotColor;
    std::vector<std::pair<std::string, std::string>> rows;  // name on the left, value on the right
};

// Buttons and text in the top left corner, frame counter, and side panel on the right.
class Hud {
public:
    explicit Hud(const HudParameters& parameters) : p_(parameters) {}

    void setText(const std::string& text) { corner_.text = text; }  // may have several lines
    void setPanel(const std::optional<Panel>& panel);  // nothing hides it
    // x: from the left of the window, whose width is given in the same unit.
    bool panelCovers(float x, float windowWidth) const { return panel_ && x >= windowWidth - p_.panel_width; }

    // Buttons in the top left corner.
    void setButtons(const std::vector<std::string>& texts);
    int buttonAt(float x, float y) const;  // in pixels; -1 for none

    // Call once per frame. Returns true when a new measure is ready.
    bool countFrame(float seconds);
    int fps() const { return fps_; }

    // Over the top left part of the window, of this size in pixels.
    // pixelScale: framebuffer pixels per window unit (above 1 on high density screens).
    void draw(const Painter& painter, int width, int height, float pixelScale);

private:
    HudParameters p_;
    struct Button {
        Label label;
        float left = 0, top = 0, right = 0, bottom = 0;  // where it was drawn
    };
    std::vector<Button> buttons_;
    Label corner_, title_, subtitle_;
    std::vector<std::pair<Label, Label>> rows_;  // may be more than the panel uses
    std::optional<Panel> panel_;
    int frames_ = 0, fps_ = 0;
    float elapsed_ = 0;
};
