#include "src/unbound/input/input_sampler.hpp"

#include <SDL3/SDL.h>

#include <cmath>

#include "src/unbound/core/angle.hpp"

namespace unbound {

namespace {

bool held(bool const* keys, SDL_MouseButtonFlags mouse_buttons,
          InputBindings::Action const& action) {
    return (action.keys[0] != SDL_SCANCODE_UNKNOWN && keys[action.keys[0]]) ||
           (action.keys[1] != SDL_SCANCODE_UNKNOWN && keys[action.keys[1]]) ||
           (mouse_buttons & action.mouse_mask) != 0;
}

}  // namespace

PlayerInputState sampleInput(TickPoint now, Vec3d const& aim_world_target,
                             WeaponType desired_weapon, InputBindings const& bindings,
                             Slice const& active_slice, std::optional<MouseLookAngles> mouselook) {
    bool const* keys = SDL_GetKeyboardState(nullptr);
    SDL_MouseButtonFlags const mouse_buttons = SDL_GetMouseState(nullptr, nullptr);

    PlayerInputState input;
    input.timestamp = now;
    input.move_left = held(keys, mouse_buttons, bindings.move_left);
    input.move_right = held(keys, mouse_buttons, bindings.move_right);
    // Free-heading second axis; the clamped slice sim ignores these, so filling
    // them from W/S is behavior-neutral today (see MovementConstraint).
    input.move_forward = held(keys, mouse_buttons, bindings.move_forward);
    input.move_back = held(keys, mouse_buttons, bindings.move_back);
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
    if (mouselook.has_value()) {
        // Mouselook (third/first person): the app's heading/camera pitch,
        // quantized at this boundary like every wire-borne input. The
        // unclamped sim steers by view_yaw; view_pitch stays view/aim-only.
        input.view_yaw = yawToQuantum(mouselook->yaw_radians);
        input.view_pitch = pitchToQuantum(mouselook->pitch_radians);
    } else {
        // Placeholder heading (side/2D modes): the heading IS the slice
        // direction; pitch has no source (0). A clamped session ignores both
        // fields. On an UNCLAMPED session a side/2D client steers by this same
        // slice-direction heading but has no hard plane clamp -- an explosion
        // can shove it off-plane and nothing snaps it back; that is accepted.
        input.view_yaw =
            yawToQuantum(std::atan2(active_slice.direction.y, active_slice.direction.x));
        input.view_pitch = 0;
    }
    return input;
}

}  // namespace unbound
