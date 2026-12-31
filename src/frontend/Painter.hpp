#pragma once
#include <string>

#include "core/Math.hpp"
#include "frontend/Gl.hpp"

struct TTF_Font;

// A text on the screen. Keeps its picture until the text or the size changes.
struct Label {
    std::string text;
    float wrap = 0;  // width after which a line is cut, 0 for none
    GLuint texture = 0;
    int width = 0, height = 0;
    std::string drawn;  // what the texture shows
    float drawnSize = 0, drawnWrap = 0;
    bool drawnBold = false;
};

// Draws flat texts and rectangles over the window. All measures are in pixels, from the top
// left corner.
class Painter {
public:
    explicit Painter(const std::string& fontPath);
    ~Painter();
    Painter(const Painter&) = delete;
    Painter& operator=(const Painter&) = delete;

    void begin(int width, int height) const;
    void end() const;

    // To call before using the width or the height of a label, and before drawing it.
    void prepare(Label& label, float size, bool bold = false) const;
    void draw(const Label& label, float x, float y, Vec3 color, float opacity = 1) const;
    void rectangle(float x, float y, float width, float height, Vec3 color, float opacity = 1) const;

    // Draws only inside this area, until unclip(). height: of the window.
    void clip(float x, float y, float width, float areaHeight, int height) const;
    void unclip() const;

private:
    void drawImage(GLuint texture, float x, float y, float width, float height, Vec3 color, float opacity) const;

    TTF_Font *regular_ = nullptr, *bold_ = nullptr;
    GLuint program_ = 0, vertexArray_ = 0;
    GLuint white_ = 0;
    GLint rect_ = -1, size_ = -1, color_ = -1, opacity_ = -1;
};
