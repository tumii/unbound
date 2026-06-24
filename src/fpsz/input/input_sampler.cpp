#include "src/fpsz/input/input_sampler.hpp"

#include <SDL3/SDL.h>

namespace fpsz {

PlayerInputState sampleInput(std::int64_t now_ns) {
    bool const* keys = SDL_GetKeyboardState(nullptr);
    SDL_MouseButtonFlags const mouse_buttons = SDL_GetMouseState(nullptr, nullptr);

    PlayerInputState input;
    input.timestamp_ns = now_ns;
    input.move_left = keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT];
    input.move_right = keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT];
    input.jump_key_held = keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_UP];
    input.ski_key_held = keys[SDL_SCANCODE_SPACE] || keys[SDL_SCANCODE_DOWN];
    input.jet_modifier_held = keys[SDL_SCANCODE_W] || (mouse_buttons & SDL_BUTTON_RMASK) != 0;
    return input;
}

}  // namespace fpsz
