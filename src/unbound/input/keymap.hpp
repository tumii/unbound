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
    /// \todo ISSUE 26-09-02-05 Keymap contract without a test: up-jump-jet with no body
    k_up_jump_jet,
    k_fire,
    k_throw,
    /// \todo ISSUE 26-09-03-19 Melee and grenade usable as equip slot or direct-use
    k_melee_attack,
    /// \todo ISSUE 26-09-03-12 Slot key ordering and weapon wheel notch counting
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

/// \brief The least cosine between a side key's world direction and the direction into (or out
///   of) the lock face for that key to latch (or release) the `k_side` attach (60 degrees).
inline constexpr double k_side_attach_min_cos = 0.5;

/// \brief How an engaged attach signal turns into `attach_held`.
enum class AttachMode : std::uint8_t {
    k_hold,    ///< the engage level itself, blocked after a jump-off until re-armed
    k_toggle,  ///< toggles on the engage level's rising edge; clears when the ego stops being
               ///< attached or jumps off
    k_side,    ///< ski + forward or the side key toward the lock face, held; see KeyMapper::map
};

/// \brief Player preferences the mapper applies; filled by the app from GameConfig's input domain.
struct KeymapSettings {
    bool jet_down_enabled = true;
    bool attach_with_ski = true;
    bool attach_with_direction = false;
    AttachMode attach_mode = AttachMode::k_side;
    NanosecondI64 dash_double_tap_window = 300'000'000 * ns;
    /// Whether a dash is issued while the ego carries the flag (a dash overcharges the carrier and
    /// so drops it) -- false (the default) suppresses `dash_pressed`
    /// entirely while `ego.arm_item == ArmItem::k_flag`.
    bool dash_while_carrying = false;
};

/// \brief What the mapper knows about the ego this frame (from the last published view; a frame
///   stale is fine).
struct EgoContext {
    bool has_body = false;
    bool grounded = false;
    /// The ego's ski field is locked onto a face (AgentLive::body.ski_locked).
    bool attached = false;
    bool jetting = false;
    /// The ego's ski field acted this tick (AgentLive::body.skiing).
    bool skiing = false;
    /// The ego's own inventory (AgentSpawn::loadout.weapons) -- k_none marks an empty slot.
    std::array<weapon::WeaponType, k_inventory_slot_count> weapons = k_all_melee_weapons;
    /// The ego's own equipped slot (AgentLive::slots.current).
    std::uint8_t current_slot = 0;
    /// The ego's own arm item (AgentLive::arm.item): when this is
    /// `ArmItem::k_weapon`, F/k_weapon_slot_arm select the arm slot instead of throwing.
    ArmItem arm_item = ArmItem::k_grenade;
    suit::SuitType suit_type = suit::SuitType::k_light;
    /// The outward normal of the lock face within the ski field's reach (physics/ski_field.hpp's
    /// `skiLockFaceNear`), empty when there is none.
    std::optional<Vec3d> facing_face_normal;
};

/// \brief The app's mouselook heading + camera pitch, radians, SDL-free.
struct MouseLookAngles {
    double yaw_radians = 0.0;
    double pitch_radians = 0.0;
};

/// \brief Turns action levels + ego context + settings into one tick's worth of commands.
/// \pre map() is called at most once per rendered frame with a non-decreasing `now`; reset()
///   between lives.
/// \detail Stateful only in what edge detection needs (previous elemental jump/jet/fire/melee/
///   reload levels, previous raw levels for the weapon-select actions, the last jet rising-edge
///   time, the attach toggle latch, the side-key attach latch and whether the ego was attached
///   last frame, and the previous
///   ego slot so a change can be remembered for `k_weapon_last`). Elemental expansion:
///   `up_jump_jet` resolves to a jump when `ego.has_body && (ego.grounded || ego.attached)`,
///   otherwise to a jet-up; `down` and `ski_down` thrust down only when `jet_down_enabled`;
///   `thrust_z` is `+1` for up-only, `-1` for down-only, `0` for neither or both. `jump_pressed`,
///   `fire_pressed` and `dash_pressed` are rising edges of the expanded jump/fire/jet signals; a
///   dash fires when the jet signal rises again within `dash_double_tap_window` of its previous
///   rise -- EXCEPT when `!settings.dash_while_carrying &&
///   ego.arm_item == ArmItem::k_flag`, where a would-be dash never sets `dash_pressed` at all (a
///   dash overcharges its carrier, which drops the flag): the double-tap is simply consumed, not
///   deferred -- `m_last_jet_rise` still advances to `now` exactly as it would otherwise, so the
///   ordinary double-tap window rule (a later press outside the window behaves as a fresh first
///   tap) is unaffected once the flag is not held. In `k_hold` and `k_toggle`, attach
///   engages by `k_attach`, by `k_ski`/`k_ski_down` when `attach_with_ski`, or by a movement
///   direction (rotated by `view`'s yaw) into `ego.facing_face_normal` when
///   `attach_with_direction`; `attach_mode` selects between reporting that engage level directly
///   (`k_hold`) or toggling on its rising edge and clearing itself the frame the ego stops being
///   attached (`k_toggle`).
///   In `k_side` (the default) `attach_held` is a latch and neither `k_attach`,
///   `attach_with_ski` nor `attach_with_direction` is read. With `n_h` the normalized horizontal
///   part of `ego.facing_face_normal`, `c = k_side_attach_min_cos`, forward `d_f = (cos yaw, sin
///   yaw)` and the side keys' directions `k_move_right` `(sin yaw, -cos yaw)` / `k_move_left` its
///   negation (yaw from `view`): the latch is set on a frame where the ski engage level
///   (`k_ski` or `k_ski_down`) is held, `n_h` exists, and either a side key is HELD with
///   `dot(dir, -n_h) >= c` (toward the face) or `k_move_forward` is HELD with `dot(d_f, n_h) < c`
///   (forward not leading away), while no side key is held with `dot(dir, n_h) >= c` (away) and
///   the re-arm block is off. Holding the keys before the face comes within reach therefore
///   locks on the first frame it does. The latch clears on a frame where the ski engage level is
///   not held, a side key away from the face rises, `ego.attached` is false after being true on
///   the previous `map()`, or `jump_pressed` is set while `ego.attached`; and on `reset()`.
///   Clearing wins over setting on the same frame.
///   Re-arm block (every mode): set by a clear through a lost lock, a jump while attached, or (in
///   `k_side`) an away-key rise; it stores the face normal of that frame (or, with none, the last
///   one seen). While set, `attach_held` is false. It lifts on the first frame where
///   `ego.facing_face_normal` is empty (or has no horizontal part), its horizontal part has
///   `dot(n_h, stored) < c`, or the mode's engage signal rises again (`k_side`: ski, forward or a
///   toward side key rising; `k_hold`/`k_toggle`: the engage level rising); the lift is judged
///   before the frame's set, so a rising engage both lifts and engages. In `k_hold`,
///   `attach_held = engage && !block`; in `k_toggle`, setting the block clears the toggle, and
///   the toggle edge that lifts the block also toggles. `reset()` clears latch, toggle and
///   block. same frame. `melee_pressed` is the rising edge of `k_melee_attack`, independent of
///   `fire_pressed`/`select_slot` -- the direct-use melee shortcut (physics_world.hpp's step()
///   also treats a `fire_pressed` edge as a melee request when the melee slot is equipped, so this
///   is the ADDITIONAL always-ready key, not the only way to swing). `reload_pressed` is the rising
///   edge of `k_reload`, independent of every other action. `intents.select_slot`
///   is an EDGE: set only on the tick a slot-select key, the arm weapon-select or a cycle key
///   resolves, empty on every other tick, including while such a key stays held. It follows
///   `k_weapon_slot_1..4`'s rising edge via `nthWeaponSlot(ego.weapons, n)` (n = 1..4) -- no
///   selection when that returns nullopt (no n-th occupied non-melee, non-arm slot) --
///   `k_weapon_slot_melee`'s rising edge selecting 0 unconditionally (the melee slot is never
///   empty), `k_weapon_next`/`k_weapon_prev` cycling (against `ego.current_slot`) to the
///   next/previous slot `ego.weapons` has occupied (wrapping, skipping empty slots -- this can
///   land on the arm slot too, when it holds a weapon), `k_weapon_last` recalling the slot
///   equipped just before the most recent change to `ego.current_slot`. With
///   `bool const arm_is_weapon = ego.arm_item == ArmItem::k_weapon &&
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

    /// \brief Lifts the re-arm block when `face` is empty, turned by `dot < k_side_attach_min_cos`
    ///   from the stored one, or `engage_rose`.
    void liftRearmBlock(std::optional<FaceDir> const& face, bool engage_rose);

    /// \brief The `k_side` attach latch after this frame (KeyMapper::map's `k_side` rule), from
    ///   this frame's `levels` against the previous frame's, with `ski` the ski engage level,
    ///   `cos_yaw`/`sin_yaw` the view yaw's, `lock_lost` and `jump_off` the frame's clear causes.
    bool sideLatch(ActionLevels const& levels, std::optional<FaceDir> const& face, bool ski,
                   double cos_yaw, double sin_yaw, bool lock_lost, bool jump_off);

    ActionLevels m_prev_levels{};
    bool m_prev_jump = false;
    bool m_prev_jet = false;
    bool m_prev_fire = false;
    bool m_prev_melee = false;
    bool m_prev_reload = false;
    bool m_prev_engage = false;
    bool m_prev_attached = false;
    bool m_attach_toggled = false;
    bool m_side_latched = false;
    bool m_rearm_block = false;
    std::optional<FaceDir> m_rearm_face;
    std::optional<FaceDir> m_last_face;
    bool m_seen_ego_slot = false;
    std::uint8_t m_prev_ego_slot = 0;
    std::uint8_t m_last_slot = 0;
    std::optional<TickPoint> m_last_jet_rise;
};

}  // namespace unbound
