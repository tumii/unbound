/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/input/keymap.hpp"
#include "src/unbound/ui/tutorial_view.hpp"

// Pure action gating for the tutorial course: the tutorial runs on the
// player's own active bindings, so a locked phase does not remap a key -- it masks the action
// the mapper would otherwise see, exactly as if the key were unbound.
namespace unbound::app {

/// \brief `levels` with every action the gates do not allow set to false.
/// \detail move gates k_move_left/right/forward/back; jump gates k_up, k_jump, k_up_jump,
///   k_up_jet, k_up_jump_jet; ski gates k_down, k_ski, k_ski_down; jet gates k_jet (and k_up_jet
///   and k_up_jump_jet need BOTH jump and jet); fire gates k_fire; k_weapon_slot_1 passes when
///   `gates.weapon_select || gates.weapon_slot_1`; weapon_select alone gates k_weapon_slot_2..4,
///   k_weapon_slot_melee, k_weapon_slot_arm, k_weapon_next/prev/last; melee gates
///   k_melee_attack (true from k_melee on); throw_grenade gates k_throw (true from k_grenades on,
///   so the arm is only throwable once that phase has taught it); `gates.attach` gates k_attach
///   (never before completion); k_reload is masked unconditionally -- the tutorial never grants a
///   magazine weapon, so it is never taught and never needed. The k_fov_* levels and the shell
///   preview keys k_trajectory_preview and k_marker_laser pass through untouched.
///   `completed == true` returns `levels` unchanged. Pure.
[[nodiscard]] inline ActionLevels applyTutorialGates(ActionLevels levels,
                                                     ui::TutorialGates const& gates,
                                                     bool completed) {
    if (completed) return levels;
    auto const mask = [&](InputAction action, bool allowed) {
        if (!allowed) levels[static_cast<std::size_t>(action)] = false;
    };
    mask(InputAction::k_move_left, gates.move);
    mask(InputAction::k_move_right, gates.move);
    mask(InputAction::k_move_forward, gates.move);
    mask(InputAction::k_move_back, gates.move);
    mask(InputAction::k_up, gates.jump);
    mask(InputAction::k_jump, gates.jump);
    mask(InputAction::k_up_jump, gates.jump);
    mask(InputAction::k_up_jet, gates.jump && gates.jet);
    mask(InputAction::k_up_jump_jet, gates.jump && gates.jet);
    mask(InputAction::k_down, gates.ski);
    mask(InputAction::k_ski, gates.ski);
    mask(InputAction::k_ski_down, gates.ski);
    mask(InputAction::k_jet, gates.jet);
    mask(InputAction::k_fire, gates.fire);
    mask(InputAction::k_weapon_slot_1, gates.weapon_select || gates.weapon_slot_1);
    mask(InputAction::k_weapon_slot_2, gates.weapon_select);
    mask(InputAction::k_weapon_slot_3, gates.weapon_select);
    mask(InputAction::k_weapon_slot_4, gates.weapon_select);
    mask(InputAction::k_weapon_slot_melee, gates.weapon_select);
    mask(InputAction::k_weapon_slot_arm, gates.weapon_select);
    mask(InputAction::k_weapon_next, gates.weapon_select);
    mask(InputAction::k_weapon_prev, gates.weapon_select);
    mask(InputAction::k_weapon_last, gates.weapon_select);
    mask(InputAction::k_throw, gates.throw_grenade);
    mask(InputAction::k_melee_attack, gates.melee);
    mask(InputAction::k_attach, gates.attach);
    mask(InputAction::k_reload, false);
    return levels;
}

}  // namespace unbound::app
