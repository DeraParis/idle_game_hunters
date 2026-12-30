#pragma once
#include <SDL3/SDL.h>

#include <string>

#include "core/Parameters.hpp"

// Throws an error made of 'what' and of the last error of SDL.
[[noreturn]] void failSdl(const std::string& what);

struct Sdl {
    Sdl();
    ~Sdl();
    Sdl(const Sdl&) = delete;
    Sdl& operator=(const Sdl&) = delete;
};

// The window and its OpenGL context.
struct Window {
    explicit Window(const WindowParameters& p);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    SDL_Window* handle = nullptr;
    SDL_GLContext context = nullptr;
};

// Path of a file of the game: looks in the working directory, then next to the executable and
// in the folders above it. Throws if it is nowhere.
std::string findFile(const std::string& name);

// Saves what has just been drawn, as a BMP image.
void saveScreenshot(const std::string& path, int width, int height);
