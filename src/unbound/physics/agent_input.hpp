#pragma once

#include <cstdint>
#include <optional>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"

namespace unbound {

/// \brief One agent's continuous per-tick commands: movement keys, jets, skis/attach, the view
///   angles and the aim point. On the wire every tick (k_inputs), applied at their tagged `tick`,
///   coasted when missing. Movement stays server-authoritative.
/// \detail `tick` is the tick these controls are for (the tick they produce; GameClient::predict
///   stamps it). `move_forward`/`move_back` are consumed only in the unclamped (free-heading) sim
///   mode (see MovementConstraint); in clamped (slice) mode the heading is the slice direction
///   and movement is the left/right pair. `jet_held`: jets on this tick (the sim still requires
///   energy). `thrust_z` is the vertical thrust component in {-1, 0, +1}, set by the key mapper
///   from up/down alone; `step()` reads it only while `jet_held`. The thrust vector the sim
///   resolves is (move_x, move_f, thrust_z) in the ego frame. `ski_held` engages the ski field
///   (physics/ski_field.hpp); `attach_held` wants the ski field to lock onto a face steeper than 60
///   degrees (the wall-run, physics_world.hpp's step()). `view_yaw`: uint16 turns (1/65536 of a
///   circle, core/angle.hpp convention; every bit pattern valid, wraps). `view_pitch`: int16 turns,
///   same unit, CLAMPED to [-16384, +16384] (+/- a quarter turn). `laser_held`: the laser key's
///   state this tick. `step()` copies it into `AgentLook::laser_on` (so every viewer draws a
///   smaller weapon's laser once it has been held for the warm-up, `AgentLook::laser_warmup_ns`),
///   and a press -- `laser_held` true while the previous tick's `laser_on` is false -- made with
///   the large carrier current flips the dumb-fire latch `AgentLook::large_laser_off`
///   (`nextLargeLaserOff`), which the ballistic aim reads. The client sends the small-weapon laser
///   (V held, or toggled on with `marker_laser_toggle`) on other carriers and V's raw level on the
///   large carrier
///   (`app::updateLaserKey`). `fire_held`: the fire key's level this tick. Automatic weapons fire
///   on it, and `step()` spins a spin-up weapon while it is held (`AgentSlots::spin_ns`). On the
///   wire every tick, so the server spins an authoring client's weapon exactly as its prediction
///   did.
/// \todo ISSUE 26-09-02-02 Jet gravity gating: record it once, document it, test it
struct PlayerControls {
    TickPoint tick = tickFromNanos(0);
    bool move_left = false;
    bool move_right = false;
    bool move_forward = false;
    bool move_back = false;
    bool jet_held = false;
    std::int8_t thrust_z = 0;
    bool ski_held = false;
    bool attach_held = false;
    bool laser_held = false;
    bool fire_held = false;
    std::uint16_t view_yaw = 0;
    std::int16_t view_pitch = 0;
    /// The world point under the crosshair or cursor (mm), or nullopt when the producer has none
    /// (bots, default input): the agent then aims along its view (`effectiveAimTarget`). On the
    /// wire every tick; `step()` copies it into `AgentLook::aim_target`.
    std::optional<Vec3Point<ExactLength>> aim_target;
};

/// \brief What the local keys asked for this tick: edges, the held throw level and the slot
///   selection. Never on the wire -- the sim decides actions from them.
/// \detail `jump_pressed`/`dash_pressed`/`fire_pressed`/`melee_pressed`/`reload_pressed` are edges
///   the mapper (input/keymap.hpp) already detected; `dash_pressed` is a jet double-tap and needs
///   a held direction and the energy (step()). The fire level is a control
///   (`PlayerControls::fire_held`); `fire_pressed` is its rising edge. `throw_held` is the arm
///   key level (stepArm is the arm's own edge detector). `melee_pressed` is the direct-use melee
///   key; step()'s melee rule also treats `fire_pressed` as a melee request
///   while the melee slot is equipped. `reload_pressed` starts a manual magazine reload only when
///   the equipped slot's magazine is partial and no reload runs. `select_slot` is an EDGE: set
///   only on the tick a slot key or cycle key resolved to a slot, empty otherwise; step()
///   switches when it names an occupied slot other than the current one. The aim point is a
///   control (`PlayerControls::aim_target`). `jump_pressed` is read by step() as a level, not an
///   edge: a press still asserted on the tick the jump cooldown clears fires then. The keymap
///   asserts it for one tick per key press (the rising edge), so in play the level and the edge
///   coincide.
/// \todo ISSUE 26-09-21-06 Document jump level, ski hover band and state.hpp nits
struct PlayerIntents {
    bool jump_pressed = false;
    bool dash_pressed = false;
    bool fire_pressed = false;
    bool melee_pressed = false;
    bool reload_pressed = false;
    bool throw_held = false;
    std::optional<std::uint8_t> select_slot;
};

/// \brief One agent's sampled input for one tick -- what KeyMapper, the tutorial boss, the scene
///   runner and the stress client produce: the continuous controls plus the local intents.
struct PlayerInputState {
    PlayerControls controls;
    PlayerIntents intents;
};

}  // namespace unbound
