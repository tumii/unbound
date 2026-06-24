#include "src/fpsz/input/input_sampler.hpp"

#include <SDL3/SDL.h>

namespace fpsz {

PlayerInputState sampleInput(std::int64_t now_ns) {
    const bool* keys = SDL_GetKeyboardState(nullptr);
    const SDL_MouseButtonFlags mouse_buttons = SDL_GetMouseState(nullptr, nullptr);

    PlayerInputState input;
    input.m_timestamp_ns = now_ns;
    input.m_move_left = keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT];
    input.m_move_right = keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT];
    input.m_jump_key_held = keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_UP];
    input.m_ski_key_held = keys[SDL_SCANCODE_SPACE] || keys[SDL_SCANCODE_DOWN];
    input.m_jet_modifier_held = keys[SDL_SCANCODE_W] || (mouse_buttons & SDL_BUTTON_RMASK) != 0;
    return input;
}

}  // namespace fpsz
