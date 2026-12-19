/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon.hpp"
#include "unbound/state/controls.hpp"

namespace unbound {

/// \brief Every bindable action the mapper understands: elemental movement/jet/jump/ski/attach,
///   the composite convenience bindings, fire and weapon selection.
/// \detail The `k_fov_*` actions are VIEW commands: bindable and sampled like every other action,
///   but KeyMapper::map never reads them and they never reach PlayerInputState (shell/fov_input.hpp
///   consumes them). `k_trajectory_preview` and `k_marker_laser` are shell keys the same way
///   (the shell's shell/hold_or_toggle.hpp consumes them).
enum class InputAction : std::uint8_t {
    k_move_left,
    k_move_right,
    k_move_forward,
    k_move_back,
    k_up,
    k_down,
    k_jump,
    k_ski,
    k_attach,
    k_jet,
    k_ski_down,
    k_up_jump,
    k_up_jet,
    k_up_jump_jet,
    k_fire,
    k_throw,
    /// \todo ISSUE 26-09-03-19 Melee and grenade usable as equip slot or direct-use
    k_melee_attack,
    k_weapon_slot_1,
    k_weapon_slot_2,
    k_weapon_slot_3,
    k_weapon_slot_4,
    k_weapon_slot_melee,
    k_weapon_slot_arm,
    k_weapon_next,
    k_weapon_prev,
    k_weapon_last,
    /// Manual magazine reload -- `KeyMapper::map`'s rising edge feeds
    /// `PlayerInputState::reload_pressed`.
    k_reload,
    k_fov_hold_in,
    k_fov_hold_out,
    k_fov_step_in,
    k_fov_step_out,
    k_fov_set_min,
    k_fov_set_max,
    k_fov_reset,
    /// The own trajectory tube's key (hold, or toggle with
    /// `trajectory_preview_toggle`); a shell key, never read by KeyMapper::map.
    k_trajectory_preview,
    /// The marker laser's key (hold, or toggle with
    /// `marker_laser_toggle`); a shell key, never read by KeyMapper::map.
    k_marker_laser,
    k_count,
};

/// \brief One device sample: which actions are held right now. Produced by the SDL sampler (or a
///   test).
using ActionLevels = std::array<bool, static_cast<std::size_t>(InputAction::k_count)>;

/// \brief The least cosine between a lock face's horizontal direction now and the one stored when
///   the re-arm block was set for the face to count as the same face (60 degrees). A face turned
///   further lifts the block.
inline constexpr double k_rearm_face_min_cos = 0.5;

/// \brief How an engaged attach signal turns into `attach_held`.
enum class AttachMode : std::uint8_t {
    k_hold,    ///< the engage level itself, blocked after a jump-off until re-armed
    k_toggle,  ///< toggles on the engage level's rising edge; clears when the ego stops being
               ///< attached or jumps off
};

/// \brief Player preferences the mapper applies; filled by the app from GameConfig's input domain.
struct KeymapSettings {
    bool jet_down_enabled = true;
    /// The ski key (`k_ski` or `k_ski_down`) engages attach while `k_move_forward` is held.
    bool attach_with_ski = true;
    bool attach_with_direction = false;
    /// The shipped default (`configs/default.input.cfg`).
    AttachMode attach_mode = AttachMode::k_hold;
    NanosecondI64 dash_double_tap_window = 300'000'000 * ns;
    /// Whether a dash is issued while the ego carries the flag (a dash overcharges the carrier and
    /// so drops it) -- false (the default) suppresses `dash_pressed`
    /// entirely while `ego.arm_item == ArmItem::k_flag`.
    bool dash_while_carrying = false;
    /// Whether `k_melee_attack` toggles a hold-to-deploy melee weapon (`holdsToDeploy`: speed
    /// lance, buckler) instead of holding it out while held. See `KeyMapper` for the rule.
    bool melee_deploy_toggle = false;
};

/// \brief What the mapper knows about the ego this frame (from the last published view; a frame
///   stale is fine).
struct EgoContext {
    bool has_body = false;
    bool grounded = false;
    /// The ego's ski field is locked onto a face (AgentLive::body.ski_locked).
    bool attached = false;
    bool jetting = false;
    /// The ego's own inventory (AgentSpawn::loadout.weapons) -- k_none marks an empty slot.
    std::array<weapon::WeaponType, k_inventory_slot_count> weapons = k_all_melee_weapons;
    /// The ego's own equipped slot (AgentLive::slots.current).
    std::uint8_t current_slot = 0;
    /// The ego's own arm item (AgentLive::arm.item): when this is
    /// `ArmItem::k_weapon`, F/k_weapon_slot_arm select the arm slot instead of throwing.
    ArmItem arm_item = ArmItem::k_grenade;
    /// The ego's melee weapon is out (AgentLive::melee.deployed): a raised buckler or a held-out
    /// speed lance. False without a body.
    bool melee_deployed = false;
    suit::SuitType suit_type = suit::SuitType::k_light;
    /// The outward normal of the lock face within the ski field's reach (physics/ski_field.hpp's
    /// `skiLockFaceNear`), empty when there is none.
    std::optional<Vec3d> facing_face_normal;
    /// The ego's velocity, mm/s (AgentLive::body.velocity); zero without a body.
    Vec3d velocity_mm_s{};
    /// The outward unit normal of the surface the ego skis on (AgentLive::body.ski_normal); zero
    /// while it does not ski and without a body.
    Vec3d ski_normal{};
    /// The ego's jump cooldown (AgentLive::body.jump_cooldown_remaining); 0 without a body.
    NanosecondI64 jump_cooldown_remaining = 0 * ns;
};

/// \brief The least uphill steepness along the travel (sine of the slope angle times the cosine of
///   the angle between the travel and the slope's fall line) at which up_jump_jet stops jumping.
///   Above slope 0.1 (5.7 degrees) straight up; measured, see compositeJumpAgainstSlope.
inline constexpr double k_composite_jump_uphill_min = 0.1;

/// \brief The least horizontal speed, mm/s, at which a jump can count as against the travel.
inline constexpr double k_composite_jump_min_speed_mm_s = 500.0;

/// \brief Whether a jump off the ego's ski surface would push against its travel up the slope, so
///   up_jump_jet resolves as jet + up instead of a jump.
/// \detail With `n_h = (ski_normal.x, ski_normal.y)` and `v_h = (velocity_mm_s.x,
///   velocity_mm_s.y)`: true iff `has_body && !attached`, `|n_h| > 0`, `|v_h| >=
///   k_composite_jump_min_speed_mm_s` and `-dot(n_h, v_h) / |v_h| > k_composite_jump_uphill_min`.
///   So: never while attached (a wall jump-off stays a jump), never without a ski normal (not
///   skiing, airborne, flat ground has `n_h == 0`), never below the speed floor, never downhill or
///   across the fall line (`dot >= 0`). `velocity_mm_s.z` is not read, nor is `grounded`: without
///   a ski normal there is nothing to gate. Pure.
[[nodiscard]] bool compositeJumpAgainstSlope(EgoContext const& ego);

/// \brief The app's mouselook heading + camera pitch, radians, SDL-free.
struct MouseLookAngles {
    double yaw_radians = 0.0;
    double pitch_radians = 0.0;
};

/// \brief Turns action levels + ego context + settings into one tick's worth of commands.
/// \pre map() is called at most once per rendered frame with a non-decreasing `now`; reset()
///   between lives.
/// \detail Stateful only in what edge detection needs (previous elemental jump/jet/fire/melee/
///   reload levels, the previous raw jet-key level, previous raw levels for the weapon-select
///   actions, the last dash-tap time, the attach toggle latch and whether the ego was attached
///   last frame, and the previous
///   ego slot so a change can be remembered for `k_weapon_last`). Elemental expansion:
///   `up_jump_jet` resolves to a jump when `ego.has_body && (ego.grounded || ego.attached) &&
///   jumpCooldownOpen(ego.jump_cooldown_remaining) && !compositeJumpAgainstSlope(ego)`
///   (kinematics/jump_cooldown.hpp: the jump physics would admit), otherwise to a jet-up
///   (`jet_held`, `thrust_z` +1 and no `jump_pressed`), also without a body
///   (`!ego.has_body`, whatever `grounded`/`attached` say: there is no body for it to move);
///   `up_jet` is a jet with up: `jet_held` and an up for `thrust_z`, grounded, attached, airborne
///   and without a body alike; it never sets `jump_pressed`.
///   Level attach: while `ego.has_body && ego.attached`, the up of `up_jet` and the down of
///   `ski_down` are dropped: the up counts only `k_up` and `k_up_jump`, the down only `k_down`;
///   `jet_held` and `ski_held` are not affected. Not attached, every source counts as before.
///   `down` and `ski_down` thrust down only when `jet_down_enabled`;
///   `thrust_z` is `+1` for up-only, `-1` for down-only, `0` for neither or both. `jump_pressed`,
///   `fire_pressed` and `dash_pressed` derive from the expanded jump/fire/jet signals: jump and
///   fire are their rising edges; a dash tap is a frame where the expanded jet signal rises AND the
///   level of `k_jet || k_up_jet || k_up_jump_jet` rises, and a dash fires when a tap comes within
///   `dash_double_tap_window` of the previous tap. A jet that comes back on while its key stays
///   held (up_jump_jet after a landing or while its jump cooldown runs) and a press that resolves
///   to a jump are no taps and leave the window untouched -- EXCEPT when
///   `!settings.dash_while_carrying && ego.arm_item == ArmItem::k_flag`, where a would-be dash
///   never sets `dash_pressed` at all (a dash overcharges its carrier, which drops the flag): the
///   double-tap is simply consumed, not deferred -- `m_last_jet_rise` still advances to `now` on
///   the tap exactly as it would otherwise, so the ordinary double-tap window rule (a later press
///   outside the window behaves as a fresh first tap) is unaffected once the flag is not held.
///   Attach engages by `k_attach`, by `k_ski`/`k_ski_down` together with a held `k_move_forward`
///   when `attach_with_ski` (the forward key's level, whatever `k_move_back` does), or by a
///   movement direction (rotated by `view`'s yaw) into `ego.facing_face_normal` when
///   `attach_with_direction`; `attach_mode` selects between reporting that engage level directly
///   (`k_hold`) or toggling on its rising edge and clearing itself the frame the ego stops being
///   attached (`k_toggle`). Re-arm block (both modes): set by a lost lock or a jump while attached;
///   it stores the face normal of that frame (or, with none, the last one seen). While set,
///   `attach_held` is false. It lifts on the first frame where `ego.facing_face_normal` is empty
///   (or has no horizontal part), its horizontal part has `dot(n_h, stored) <
///   k_rearm_face_min_cos`, or the engage level rises; the lift is judged before the frame's set,
///   so a rising engage both lifts and engages. In `k_hold`, `attach_held = engage && !block`; in
///   `k_toggle`, setting the block clears the toggle, and the toggle edge that lifts the block also
///   toggles. `reset()` clears toggle and block. `controls.melee_held` and `intents.melee_pressed`.
///   While the toggle is inactive (`!settings.melee_deploy_toggle`, or the ego's melee weapon
///   `ego.weapons[k_melee]` is not `holdsToDeploy`, game/speed_lance.hpp), `melee_held` is the
///   level of `k_melee_attack` this frame (true on every frame the key is down, the edge frame
///   included) and `melee_pressed` its rising edge, the direct-use melee shortcut
///   (physics_world.hpp's step() also treats a `fire_pressed` edge as a melee request when the
///   melee slot is equipped, so this is the ADDITIONAL always-ready key, not the only way to
///   swing); the toggle latch is cleared. While the toggle is active, in this order: (1) the latch
///   clears on a frame where `ego.melee_deployed` is false after being true the
///       previous frame (the weapon dropped, whoever dropped it);
///   (2) a rising edge of `k_melee_attack` with `ego.melee_deployed` true clears the latch and sets
///       no `melee_pressed` (a lowering press);
///   (3) any other rising edge sets the latch and `melee_pressed` (a raising press);
///   (4) `melee_held` is the latch, whatever the key's level.
///   So one press raises and the next press lowers. After the sim drops the weapon, the next press
///   raises again. A raising press the sim refuses leaves the latch set; the next press is again a
///   raising press. A press made before the view shows the raise is another raising press. Both
///   fields are independent of `fire_pressed`/`fire_held`: fire with the melee slot drawn is never
///   toggled. `reset()` clears the latch. `reload_pressed` is the rising edge of `k_reload`,
///   independent of every other action. `intents.select_slot` is an EDGE: set only on the tick a
///   slot-select key, the arm weapon-select or a cycle key resolves, empty on every other tick,
///   including while such a key stays held. It follows `k_weapon_slot_1..4`'s rising edge via
///   `nthWeaponSlot(ego.weapons, n)` (n = 1..4) -- no selection when that returns nullopt (no n-th
///   occupied non-melee, non-arm slot) -- `k_weapon_slot_melee`'s rising edge selecting 0
///   unconditionally (the melee slot is never empty), `k_weapon_next`/`k_weapon_prev` cycling
///   (against `ego.current_slot`) to the next/previous slot `ego.weapons` has occupied (wrapping,
///   skipping empty slots -- this can land on the arm slot too, when it holds a weapon),
///   `k_weapon_last` recalling the slot equipped just before the most recent change to
///   `ego.current_slot`. With `bool const arm_is_weapon = ego.arm_item == ArmItem::k_weapon &&
///   ego.weapons[InventorySlot::k_arm]
///   != weapon::WeaponType::k_none`, a rising edge of EITHER `k_throw` or `k_weapon_slot_arm`
///   additionally selects `InventorySlot::k_arm` (a weapon-select event) when
///   `arm_is_weapon`; otherwise (the utility arm) `k_weapon_slot_arm`'s rising edge changes
///   nothing, as before. `throw_held` is `levels[k_throw] && !arm_is_weapon` -- with the arm a
///   weapon slot, F never drives `stepArm` (the throw key instead only selects the slot; fire fires
///   it), with no edge of its own otherwise: the arm's charge/cooldown state (PlayerState, see
///   physics_world.hpp's stepArm) is the edge detector, so this is unaffected by `reset()` -- a
///   still-held throw key reads `throw_held == true` on the very next `map()` after a `reset()`.
///   `controls.aim_target` is always present: `aim_world_target` rounded to the nearest
///   millimetre; `view_yaw`/`view_pitch` are
///   `view` quantized the way the SDL sampler quantizes it. Pure with respect to its arguments and
///   its own state; never reads devices, clocks or config.
class KeyMapper {
   public:
    [[nodiscard]] PlayerInputState map(ActionLevels const& levels, EgoContext const& ego,
                                       KeymapSettings const& settings, TickPoint now,
                                       Vec3d const& aim_world_target, MouseLookAngles const& view);

    /// \brief Forgets all edge state; an action still held afterwards fires no fresh edge until it
    ///   is released and pressed again.
    void reset();

   private:
    /// \brief A unit horizontal direction (a lock face's outward normal, z dropped).
    struct FaceDir {
        double x = 0.0;
        double y = 0.0;
    };

    /// \brief The unit horizontal part of `ego.facing_face_normal`, empty when there is none or
    ///   it has no horizontal part.
    static std::optional<FaceDir> horizontalFaceDir(EgoContext const& ego);

    /// \brief Turns the re-arm block on, storing `face` (or the last face seen when empty).
    void setRearmBlock(std::optional<FaceDir> const& face);

    /// \brief Lifts the re-arm block when `face` is empty, turned by `dot < k_rearm_face_min_cos`
    ///   from the stored one, or `engage_rose`.
    void liftRearmBlock(std::optional<FaceDir> const& face, bool engage_rose);

    ActionLevels m_prev_levels{};
    bool m_prev_jump = false;
    bool m_prev_jet = false;
    bool m_prev_jet_key = false;
    bool m_prev_fire = false;
    bool m_prev_melee = false;
    bool m_melee_toggled = false;
    bool m_prev_melee_deployed = false;
    bool m_prev_reload = false;
    bool m_prev_engage = false;
    bool m_prev_attached = false;
    bool m_attach_toggled = false;
    bool m_rearm_block = false;
    std::optional<FaceDir> m_rearm_face;
    std::optional<FaceDir> m_last_face;
    bool m_seen_ego_slot = false;
    std::uint8_t m_prev_ego_slot = 0;
    std::uint8_t m_last_slot = 0;
    std::optional<TickPoint> m_last_jet_rise;
};

}  // namespace unbound
