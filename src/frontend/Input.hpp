#pragma once
#include <SDL3/SDL.h>

#include <string>

#include "core/Parameters.hpp"
#include "frontend/Camera.hpp"

// Bindings are the letters printed on the keys, so ZQSD is in the usual place on a
// French AZERTY keyboard.
struct Controls {
    explicit Controls(const ControlParameters& p);

    CameraInput read() const;  // from the keys held down

    SDL_Keycode forward, backward, left, right, rise, fall, turnLeft, turnRight, nextCreature, quit;
};

// What the player asked for since the last call.
struct Requests {
    bool quit = false, nextCreature = false;
    float zoom = 0;         // notches of the mouse wheel, positive to come closer
    float zoomX = 0, zoomY = 0;  // where the pointer was, in window units
    bool click = false;
    float clickX = 0, clickY = 0;

    // For the chat. typed and erased only while the player writes.
    std::string typed;
    int erased = 0;  // characters, before 'typed'
    bool enter = false, escape = false;
};

void eraseLast(std::string& text);  // character

// typing: the keys write a text instead of commanding the game.
Requests readEvents(const Controls& controls, bool typing = false);
