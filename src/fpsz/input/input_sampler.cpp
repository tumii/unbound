#include "src/fpsz/input/input_sampler.hpp"

#include <SDL3/SDL.h>

namespace fpsz {

PlayerInputState SampleInput(std::int64_t now_ns) {
    const bool* keys = SDL_GetKeyboardState(nullptr);

    PlayerInputState input;
    input.timestamp_ns = now_ns;
    input.move_left = keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT];
    input.move_right = keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT];
    input.jump_key_held = keys[SDL_SCANCODE_LCTRL];
    input.ski_key_held = keys[SDL_SCANCODE_SPACE];
    input.jet_modifier_held = keys[SDL_SCANCODE_W];
    return input;
}

}  // namespace fpsz
