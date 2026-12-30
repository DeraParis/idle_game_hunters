#pragma once
#include <set>

#include "backend/Census.hpp"
#include "frontend/Painter.hpp"

// Panel at the bottom of the window: number of creatures of each kind over time. One button per
// species shows or hides its curves; a new species gets its button without any change here.
class Graph {
public:
    Graph(const GraphParameters& parameters, const HudParameters& style);

    // For a window of this height, both in the same unit.
    float height(float windowHeight) const { return std::min(p_.height, windowHeight * 0.4f); }

    // Mouse positions are in pixels, from the top left corner of the window.
    void click(float x, float y);
    // Under the mouse: the values of that moment instead of the current ones, and a label with the
    // name, the number and the time of the curves that it points at.
    void draw(const Painter& painter, const Census& census, int width, int height, float pixelScale, float mouseX, float mouseY);

private:
    struct Button {
        std::string species;
        Label label;
        float left = 0, top = 0, right = 0, bottom = 0;  // where it was drawn
    };
    struct Curve {
        const Census::Series* series;
        Vec3 color;
        float shift;  // so that curves with the same value stay visible side by side
    };
    struct Area { float left, top, right, bottom; };
    // From the times and the numbers to the pixels.
    struct Axes {
        Area area;
        double start, range;
        int top;
        float thick;  // of the curves
        float x(double time) const { return std::round(area.left + float((time - start) / range) * (area.right - area.left)); }
        float y(int count) const { return std::round(area.bottom - float(count) / float(top) * (area.bottom - area.top)); }
        double time(float x) const { return start + double((x - area.left) / (area.right - area.left)) * range; }
    };

    void drawButtons(const Painter& painter, const Census& census, float x, float middle, float scale);
    Axes drawPlot(const Painter& painter, const Census& census, const std::vector<Curve>& curves, const Area& area, float scale);
    void drawPointed(const Painter& painter, const Census& census, const std::vector<Curve>& curves, const Axes& axes, float mouseX, float mouseY, float scale);
    void drawText(const Painter& painter, const std::string& text, float x, float y, float opacity, float align, bool bold = false);

    GraphParameters p_;
    HudParameters style_;
    std::set<std::string> shown_;  // species
    std::vector<Button> buttons_;
    std::vector<Label> labels_;  // reused from one frame to the next, in the order of drawing
    size_t usedLabels_ = 0;
    float textSize_ = 0;
};
