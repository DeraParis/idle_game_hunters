#pragma once
#include <array>

#include "core/Parameters.hpp"
#include "frontend/Gl.hpp"

// Last steps of the high quality. The scene is drawn in an image that keeps very bright colors,
// then come soft shadows in the corners, a glow around what shines, and the colors of the screen.
class PostProcess {
public:
    PostProcess(const GraphicsParameters& parameters, int samples);

    // Everything drawn between both calls goes through the effects.
    void begin(int width, int height);
    void end(int bottom, float nearPlane, float farPlane, float tangent, float aspect);

private:
    struct Target {
        GLuint framebuffer = 0, texture = 0;
        int width = 0, height = 0;
    };
    static constexpr int kGlows = 6;
    void resize(int width, int height);
    static Target createTarget(int width, int height, GLenum format);
    static void remove(Target& target);
    static void drawTo(const Target& target);
    static void bind(int unit, GLuint texture);

    GraphicsParameters p_;
    int samples_, width_ = 0, height_ = 0;
    GLuint sceneFramebuffer_ = 0, sceneColor_ = 0, sceneDepth_ = 0;  // with antialiasing
    Target scene_, corners_, softCorners_;
    GLuint depth_ = 0;
    std::array<Target, kGlows> glows_;
    GLuint cornerProgram_, blurProgram_, smallerProgram_, largerProgram_, finalProgram_;
    GLuint emptyVertexArray_;
};
