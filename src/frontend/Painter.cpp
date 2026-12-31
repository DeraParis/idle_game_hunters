#include "frontend/Painter.hpp"

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

#include <memory>

#include "frontend/Shaders.hpp"
#include "frontend/Window.hpp"

using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;

static void uploadImage(GLuint texture, int width, int height, int rowPixels, const void* pixels) {
    gl::ActiveTexture(GL_TEXTURE0);
    gl::BindTexture(GL_TEXTURE_2D, texture);
    gl::PixelStorei(GL_UNPACK_ROW_LENGTH, rowPixels);
    gl::TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    gl::PixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    for (const GLenum filter : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER})
        gl::TexParameteri(GL_TEXTURE_2D, filter, GL_NEAREST);
    for (const GLenum wrap : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T})
        gl::TexParameteri(GL_TEXTURE_2D, wrap, GL_CLAMP_TO_EDGE);
}

// 'style' is the number of a named style of a variable font (Regular, Bold...), counted from
// 1; 0 is the default one, also used if the font does not have that style.
static TTF_Font* openFont(const std::string& path, int style) {
    const SDL_PropertiesID options = SDL_CreateProperties();
    SDL_SetStringProperty(options, TTF_PROP_FONT_CREATE_FILENAME_STRING, path.c_str());
    SDL_SetFloatProperty(options, TTF_PROP_FONT_CREATE_SIZE_FLOAT, 16);
    SDL_SetNumberProperty(options, TTF_PROP_FONT_CREATE_FACE_NUMBER, Sint64(style) << 16);
    TTF_Font* font = TTF_OpenFontWithProperties(options);
    SDL_DestroyProperties(options);
    return font;
}

Painter::Painter(const std::string& fontPath) {
    regular_ = openFont(fontPath, 0);
    if (!regular_) failSdl("cannot open the font " + fontPath);
    constexpr int kSemiBold = 6;
    bold_ = openFont(fontPath, kSemiBold);
    if (!bold_) bold_ = openFont(fontPath, 0);
    if (!bold_) failSdl("cannot open the font " + fontPath);

    program_ = gl::buildProgram(shaders::kHudVertex, shaders::kHudFragment);
    rect_ = gl::GetUniformLocation(program_, "uRect");
    size_ = gl::GetUniformLocation(program_, "uSize");
    color_ = gl::GetUniformLocation(program_, "uColor");
    opacity_ = gl::GetUniformLocation(program_, "uOpacity");
    gl::GenVertexArrays(1, &vertexArray_);
    gl::GenTextures(1, &white_);
    const uint32_t pixel = 0xffffffff;
    uploadImage(white_, 1, 1, 0, &pixel);
}

Painter::~Painter() {
    TTF_CloseFont(regular_);
    TTF_CloseFont(bold_);
}

void Painter::begin(int width, int height) const {
    gl::Viewport(0, 0, width, height);
    gl::UseProgram(program_);
    gl::Uniform3f(gl::GetUniformLocation(program_, "uScreen"), float(width), float(height), 0);
    gl::ActiveTexture(GL_TEXTURE0);
    gl::BindVertexArray(vertexArray_);
    gl::Disable(GL_DEPTH_TEST);
    gl::Enable(GL_BLEND);
}

void Painter::end() const {
    gl::Disable(GL_BLEND);
    gl::Enable(GL_DEPTH_TEST);
}

void Painter::prepare(Label& label, float size, bool bold) const {
    if (label.drawn == label.text && label.drawnSize == size && label.drawnBold == bold && label.drawnWrap == label.wrap) return;
    label.drawnBold = bold;
    TTF_Font* font = bold ? bold_ : regular_;
    label.drawn = label.text;
    label.drawnSize = size;
    label.drawnWrap = label.wrap;
    label.width = label.height = 0;
    if (label.text.empty()) return;

    if (!TTF_SetFontSize(font, size)) failSdl("cannot resize the font");
    const Surface drawn(TTF_RenderText_Blended_Wrapped(font, label.text.c_str(), 0, {255, 255, 255, 255}, int(label.wrap)),
                        SDL_DestroySurface);
    const Surface image(drawn ? SDL_ConvertSurface(drawn.get(), SDL_PIXELFORMAT_RGBA32) : nullptr, SDL_DestroySurface);
    if (!image) failSdl("cannot draw text");
    label.width = image->w;
    label.height = image->h;
    if (label.texture == 0) gl::GenTextures(1, &label.texture);
    uploadImage(label.texture, image->w, image->h, image->pitch / 4, image->pixels);
}

void Painter::clip(float x, float y, float width, float areaHeight, int height) const {
    gl::Enable(GL_SCISSOR_TEST);
    gl::Scissor(int(x), height - int(y + areaHeight), std::max(0, int(width)), std::max(0, int(areaHeight)));
}
void Painter::unclip() const { gl::Disable(GL_SCISSOR_TEST); }

void Painter::drawImage(GLuint texture, float x, float y, float width, float height, Vec3 color, float opacity) const {
    gl::BindTexture(GL_TEXTURE_2D, texture);
    gl::Uniform3f(rect_, x, y, 0);
    gl::Uniform3f(size_, width, height, 0);
    gl::Uniform3f(color_, color.x, color.y, color.z);
    gl::Uniform1f(opacity_, opacity);
    gl::DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void Painter::draw(const Label& label, float x, float y, Vec3 color, float opacity) const {
    if (label.width == 0) return;
    // On whole pixels, to stay sharp.
    drawImage(label.texture, std::round(x), std::round(y), float(label.width), float(label.height), color, opacity);
}

void Painter::rectangle(float x, float y, float width, float height, Vec3 color, float opacity) const {
    drawImage(white_, x, y, width, height, color, opacity);
}
