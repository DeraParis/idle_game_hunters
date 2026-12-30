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
};

Requests readEvents(const Controls& controls);
