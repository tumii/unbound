#include "src/fpsz/input/input_sampler.hpp"

#include <SDL3/SDL.h>

#include <cmath>

namespace fpsz {

namespace {

bool held(bool const* keys, SDL_MouseButtonFlags mouse_buttons,
          InputBindings::Action const& action) {
    return (action.keys[0] != SDL_SCANCODE_UNKNOWN && keys[action.keys[0]]) ||
           (action.keys[1] != SDL_SCANCODE_UNKNOWN && keys[action.keys[1]]) ||
           (mouse_buttons & action.mouse_mask) != 0;
}

}  // namespace

PlayerInputState sampleInput(TickPoint now, Vec3d const& aim_world_target,
                             WeaponType desired_weapon, InputBindings const& bindings) {
    bool const* keys = SDL_GetKeyboardState(nullptr);
    SDL_MouseButtonFlags const mouse_buttons = SDL_GetMouseState(nullptr, nullptr);

    PlayerInputState input;
    input.timestamp = now;
    input.move_left = held(keys, mouse_buttons, bindings.move_left);
    input.move_right = held(keys, mouse_buttons, bindings.move_right);
    input.jump_key_held = held(keys, mouse_buttons, bindings.jump);
    input.ski_key_held = held(keys, mouse_buttons, bindings.ski);
    input.jet_modifier_held = held(keys, mouse_buttons, bindings.jet);
    // Round the cursor-world point into fixed-point mm: exact to serialize and
    // identical client/server, so the {base, target} aim is pixel-perfect.
    input.aim_target = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(aim_world_target.x)),
                                              exactLengthFromMm(std::llround(aim_world_target.y)),
                                              exactLengthFromMm(std::llround(aim_world_target.z))};
    input.fire_held = (mouse_buttons & SDL_BUTTON_LMASK) != 0;
    input.desired_weapon = desired_weapon;
    input.dash_double_tap_window = k_dash_double_tap_window;
    return input;
}

}  // namespace fpsz
