#pragma once

#include <mutex>

#include "src/fpsz/physics/state.hpp"

namespace fpsz {

// The input hand-off from the render thread (samples at frame rate, up to
// ~240 fps) to the sim thread (consumes at the fixed 100 Hz tick). A plain
// latest-wins SnapshotBuffer LOSES sub-tick button presses: a click shorter
// than one tick can be published and then overwritten between two sim reads,
// so the sim never sees the rising edge -- a fast disc click that fires
// nothing, in every mode (not a netcode problem). Here every boolean button
// LATCHES once pressed and stays reported-held until the next consume(), so
// no press is ever lost; everything else (aim target, weapon choice,
// timestamp) stays latest-wins.
//
// publish() is the render thread's side; consume() is the sim thread's side
// and clears the latches -- call it exactly once per sim tick (calling it
// more often would split a latched press across reads).
//
// Granularity note: multiple full click-release-click cycles inside ONE tick
// still collapse to a single held tick -- the sim is only defined at tick
// boundaries by design; sub-tick fire *timing* is the separate flagged
// follow-up (sub-tick offsets inside the input).
class LatchedInputBuffer {
   public:
    void publish(PlayerInputState const& sampled) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_latest = sampled;
        m_fire_pressed |= sampled.fire_held;
        m_jump_pressed |= sampled.jump_key_held;
        m_ski_pressed |= sampled.ski_key_held;
        m_jet_pressed |= sampled.jet_modifier_held;
        m_left_pressed |= sampled.move_left;
        m_right_pressed |= sampled.move_right;
    }

    PlayerInputState consume() {
        std::lock_guard<std::mutex> lock(m_mutex);
        PlayerInputState out = m_latest;
        out.fire_held |= m_fire_pressed;
        out.jump_key_held |= m_jump_pressed;
        out.ski_key_held |= m_ski_pressed;
        out.jet_modifier_held |= m_jet_pressed;
        out.move_left |= m_left_pressed;
        out.move_right |= m_right_pressed;
        m_fire_pressed = false;
        m_jump_pressed = false;
        m_ski_pressed = false;
        m_jet_pressed = false;
        m_left_pressed = false;
        m_right_pressed = false;
        return out;
    }

   private:
    mutable std::mutex m_mutex;
    PlayerInputState m_latest;
    // Pressed at any point since the last consume() -- the anti-loss latches.
    bool m_fire_pressed = false;
    bool m_jump_pressed = false;
    bool m_ski_pressed = false;
    bool m_jet_pressed = false;
    bool m_left_pressed = false;
    bool m_right_pressed = false;
};

}  // namespace fpsz
