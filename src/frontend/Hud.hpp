#pragma once
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/Parameters.hpp"
#include "frontend/Painter.hpp"

// What is said about the selected tree, house or creature.
struct Panel {
    std::string title;
    std::string subtitle;
    std::vector<bool> slots;  // drawn as a row of squares, full or empty
    Vec3 slotColor;
    std::vector<std::pair<std::string, std::string>> rows;  // name on the left, value on the right
};

// In the top left corner, from top to bottom: buttons, text with the frame counter, and panel of what is selected.
class Hud {
public:
    explicit Hud(const HudParameters& parameters) : p_(parameters) {}

    void setText(const std::string& text) { corner_.text = text; }  // may have several lines
    void setPanel(const std::optional<Panel>& panel);  // nothing hides it
    bool panelCovers(float x, float y) const { return panel_ && panelArea_.contains(x, y); }  // in pixels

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
    struct Area {  // where something was drawn
        float left = 0, top = 0, right = 0, bottom = 0;
        bool contains(float x, float y) const { return x >= left && x < right && y >= top && y < bottom; }
    };
    struct Button : Area {
        Label label;
    };
    void drawPanel(const Painter& painter, float cornerTop, float width, float height, float pixelScale);

    std::vector<Button> buttons_;
    Label corner_, title_, subtitle_;
    std::vector<std::pair<Label, Label>> rows_;  // may be more than the panel uses
    std::optional<Panel> panel_;
    Area panelArea_;
    int frames_ = 0, fps_ = 0;
    float elapsed_ = 0;
};
