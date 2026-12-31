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

// Removes the last character, which may be several bytes long.
void eraseLast(std::string& text) {
    while (!text.empty() && (text.back() & 0xC0) == 0x80) text.pop_back();
    if (!text.empty()) text.pop_back();
}

static void write(Requests& requests, const SDL_Event& event) {
    if (event.type == SDL_EVENT_TEXT_INPUT) requests.typed += event.text.text;
    if (event.type != SDL_EVENT_KEY_DOWN) return;
    const SDL_Keycode code = event.key.key;
    if (code == SDLK_BACKSPACE) {
        if (requests.typed.empty()) ++requests.erased;
        else eraseLast(requests.typed);
    }
    if (code == SDLK_V && (event.key.mod & SDL_KMOD_CTRL)) {
        char* text = SDL_GetClipboardText();
        if (text) requests.typed += text;
        SDL_free(text);
    }
}

Requests readEvents(const Controls& controls, bool typing) {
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
        if (typing) write(requests, event);
        if (event.type != SDL_EVENT_KEY_DOWN || event.key.repeat) continue;
        if (event.key.key == SDLK_RETURN || event.key.key == SDLK_KP_ENTER) requests.enter = true;
        if (event.key.key == SDLK_ESCAPE) requests.escape = true;
        if (typing) continue;
        if (event.key.key == controls.quit) requests.quit = true;
        if (event.key.key == controls.nextCreature) requests.nextCreature = true;
    }
    return requests;
}
