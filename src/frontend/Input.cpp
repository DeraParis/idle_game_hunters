#include "frontend/Input.hpp"

#include <stdexcept>

static SDL_Keycode key(const std::string& name) {
    const SDL_Keycode code = SDL_GetKeyFromName(name.c_str());
    if (code == SDLK_UNKNOWN) throw std::runtime_error("controls: unknown key name \"" + name + "\"");
    return code;
}

// Looked up every time, because the keyboard layout can change while running.
static bool held(SDL_Keycode code) {
    return SDL_GetKeyboardState(nullptr)[SDL_GetScancodeFromKey(code, nullptr)];
}

Controls::Controls(const ControlParameters& p)
    : forward(key(p.forward)), backward(key(p.backward)), left(key(p.left)), right(key(p.right)),
      rise(key(p.rise)), fall(key(p.fall)), turnLeft(key(p.turn_left)), turnRight(key(p.turn_right)),
      nextCreature(key(p.next_creature)), quit(key(p.quit)) {}

CameraInput Controls::read() const {
    const auto axis = [](SDL_Keycode positive, SDL_Keycode negative) {
        return float(held(positive)) - float(held(negative));
    };
    return {axis(forward, backward), axis(right, left), axis(rise, fall), axis(turnRight, turnLeft)};
}

Requests readEvents(const Controls& controls) {
    Requests requests;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT) requests.quit = true;
        if (event.type == SDL_EVENT_MOUSE_WHEEL) {
            // "Natural" scrolling reports the opposite of the movement of the wheel.
            requests.zoom += event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -event.wheel.y : event.wheel.y;
            requests.zoomX = event.wheel.mouse_x;
            requests.zoomY = event.wheel.mouse_y;
        }
        if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT) {
            requests.click = true;
            requests.clickX = event.button.x;
            requests.clickY = event.button.y;
        }
        if (event.type != SDL_EVENT_KEY_DOWN || event.key.repeat) continue;
        if (event.key.key == controls.quit) requests.quit = true;
        if (event.key.key == controls.nextCreature) requests.nextCreature = true;
    }
    return requests;
}
