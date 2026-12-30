#include "frontend/Window.hpp"

#include <SDL3_ttf/SDL_ttf.h>

#include <filesystem>
#include <memory>
#include <stdexcept>

#include "frontend/Gl.hpp"

void failSdl(const std::string& what) { throw std::runtime_error(what + ": " + SDL_GetError()); }

Sdl::Sdl() {
    if (!SDL_Init(SDL_INIT_VIDEO)) failSdl("SDL_Init");
    if (!TTF_Init()) failSdl("TTF_Init");
}

Sdl::~Sdl() {
    TTF_Quit();
    SDL_Quit();
}

Window::Window(const WindowParameters& p) {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, p.msaa_samples > 1);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, p.msaa_samples > 1 ? p.msaa_samples : 0);
    handle = SDL_CreateWindow(p.title.c_str(), p.width, p.height,
                              SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY |
                                  (p.maximized ? SDL_WINDOW_MAXIMIZED : 0));
    if (!handle) failSdl("SDL_CreateWindow");
    context = SDL_GL_CreateContext(handle);
    if (!context) failSdl("SDL_GL_CreateContext (OpenGL 3.3 is required)");
    gl::load();
    SDL_GL_SetSwapInterval(p.vsync ? 1 : 0);
}

Window::~Window() {
    if (context) SDL_GL_DestroyContext(context);
    if (handle) SDL_DestroyWindow(handle);
}

std::string findFile(const std::string& name) {
    const char* base = SDL_GetBasePath();
    const std::string executableFolder = base ? base : "";
    for (const std::string& folder : {std::string(), executableFolder, executableFolder + "../", executableFolder + "../../"})
        if (std::filesystem::exists(folder + name)) return folder + name;
    throw std::runtime_error(name + " not found");
}

void saveScreenshot(const std::string& path, int width, int height) {
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> image(
        SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
    if (!image) failSdl("SDL_CreateSurface");
    gl::ReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, image->pixels);
    SDL_FlipSurface(image.get(), SDL_FLIP_VERTICAL);
    if (!SDL_SaveBMP(image.get(), path.c_str())) failSdl("SDL_SaveBMP");
}
