/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <mutex>
#include <optional>

#include "unbound/state/controls.hpp"

namespace unbound {

// The input hand-off from the render thread (samples at frame rate) to the
// sim thread (consumes at the fixed sim tick). A plain latest-wins
// SnapshotBuffer LOSES sub-tick button presses: a click shorter than one tick
// can be published and then overwritten between two sim reads, so the sim
// never sees the rising edge. Here every boolean button -- the key levels
// (fire, melee, ski, attach, jet, moves) and the edges (fire, melee, reload,
// jump, dash, throw) -- LATCHES once pressed and stays reported-held until the
// next consume(), so no press is lost: a melee tap shorter than one tick still
// commits, and so deploys a held melee weapon for that tick;
// the slot selection (an edge, see PlayerIntents::select_slot) latches its most
// recent value the same way; everything else (aim target, tick, thrust_z, view
// angles) stays latest-wins.
//
// Granularity: multiple full click-release-click cycles inside ONE tick still
// collapse to a single held tick -- the sim is only defined at tick boundaries
// by design (ISSUE 26-07-06-00).
/// \todo ISSUE 26-09-26-13 Chaingun spin trails prediction after a late first-held datagram
class LatchedInputBuffer {
   public:
    /// Render thread's side: records the latest sample and OR-latches its
    /// buttons in.
    void publish(PlayerInputState const& sampled) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_latest = sampled;
        m_fire_held_latch |= sampled.controls.fire_held;
        m_melee_held_latch |= sampled.controls.melee_held;
        m_melee_pressed_latch |= sampled.intents.melee_pressed;
        m_reload_pressed_latch |= sampled.intents.reload_pressed;
        m_fire_pressed_latch |= sampled.intents.fire_pressed;
        m_jump_pressed_latch |= sampled.intents.jump_pressed;
        m_ski_held_latch |= sampled.controls.ski_held;
        m_throw_held_latch |= sampled.intents.throw_held;
        m_attach_held_latch |= sampled.controls.attach_held;
        m_jet_held_latch |= sampled.controls.jet_held;
        m_dash_pressed_latch |= sampled.intents.dash_pressed;
        m_left_pressed_latch |= sampled.controls.move_left;
        m_right_pressed_latch |= sampled.controls.move_right;
        m_forward_pressed_latch |= sampled.controls.move_forward;
        m_back_pressed_latch |= sampled.controls.move_back;
        if (sampled.intents.select_slot.has_value())
            m_select_slot_latch = sampled.intents.select_slot;
    }

    /// Sim thread's side: returns the latest sample with latched buttons OR'd in, then clears the
    /// latches and the latest sample's edge intents (jump, dash, fire, melee, reload pressed), so
    /// each published edge reaches exactly one consume; levels (held buttons, moves, throw_held),
    /// controls, view and aim stay as published.
    /// @pre called at most once per sim tick -- calling it more often splits a latched press across
    /// reads.
    PlayerInputState consume() {
        std::lock_guard<std::mutex> lock(m_mutex);
        PlayerInputState out = m_latest;
        out.controls.fire_held |= m_fire_held_latch;
        out.controls.melee_held |= m_melee_held_latch;
        out.intents.melee_pressed |= m_melee_pressed_latch;
        out.intents.reload_pressed |= m_reload_pressed_latch;
        out.intents.fire_pressed |= m_fire_pressed_latch;
        out.intents.jump_pressed |= m_jump_pressed_latch;
        out.controls.ski_held |= m_ski_held_latch;
        out.intents.throw_held |= m_throw_held_latch;
        out.controls.attach_held |= m_attach_held_latch;
        out.controls.jet_held |= m_jet_held_latch;
        out.intents.dash_pressed |= m_dash_pressed_latch;
        out.controls.move_left |= m_left_pressed_latch;
        out.controls.move_right |= m_right_pressed_latch;
        out.controls.move_forward |= m_forward_pressed_latch;
        out.controls.move_back |= m_back_pressed_latch;
        out.intents.select_slot = m_select_slot_latch;
        m_fire_held_latch = false;
        m_melee_held_latch = false;
        m_melee_pressed_latch = false;
        m_reload_pressed_latch = false;
        m_fire_pressed_latch = false;
        m_jump_pressed_latch = false;
        m_ski_held_latch = false;
        m_throw_held_latch = false;
        m_attach_held_latch = false;
        m_jet_held_latch = false;
        m_dash_pressed_latch = false;
        m_left_pressed_latch = false;
        m_right_pressed_latch = false;
        m_forward_pressed_latch = false;
        m_back_pressed_latch = false;
        m_select_slot_latch.reset();
        m_latest.intents.jump_pressed = false;
        m_latest.intents.dash_pressed = false;
        m_latest.intents.fire_pressed = false;
        m_latest.intents.melee_pressed = false;
        m_latest.intents.reload_pressed = false;
        return out;
    }

   private:
    mutable std::mutex m_mutex;
    PlayerInputState m_latest;
    // Pressed at any point since the last consume() -- the anti-loss latches.
    bool m_fire_held_latch = false;
    bool m_melee_held_latch = false;
    bool m_melee_pressed_latch = false;
    bool m_reload_pressed_latch = false;
    bool m_fire_pressed_latch = false;
    bool m_jump_pressed_latch = false;
    bool m_ski_held_latch = false;
    bool m_throw_held_latch = false;
    bool m_attach_held_latch = false;
    bool m_jet_held_latch = false;
    bool m_dash_pressed_latch = false;
    bool m_left_pressed_latch = false;
    bool m_right_pressed_latch = false;
    bool m_forward_pressed_latch = false;
    bool m_back_pressed_latch = false;
    // The most recent slot selection published since the last consume() -- select_slot is an
    // edge, so a frame that selected must not be overwritten by the next frame's empty one.
    std::optional<std::uint8_t> m_select_slot_latch;
};

/// \brief `input` with every edge intent cleared: jump_pressed, dash_pressed, fire_pressed,
///   melee_pressed and reload_pressed false, select_slot empty. Every other field (controls
///   levels, view, aim target, tick, throw_held) is kept. Pure.
/// \detail For the later steps of a catch-up pass that predicts several ticks from one consumed
///   input: the first step gets the input, the rest its levels only.
[[nodiscard]] inline PlayerInputState withoutEdges(PlayerInputState input) {
    input.intents.jump_pressed = false;
    input.intents.dash_pressed = false;
    input.intents.fire_pressed = false;
    input.intents.melee_pressed = false;
    input.intents.reload_pressed = false;
    input.intents.select_slot.reset();
    return input;
}

}  // namespace unbound
