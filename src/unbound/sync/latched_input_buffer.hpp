#pragma once

#include <mutex>

#include "src/unbound/physics/state.hpp"

namespace unbound {

// The input hand-off from the render thread (samples at frame rate) to the
// sim thread (consumes at the fixed sim tick). A plain latest-wins
// SnapshotBuffer LOSES sub-tick button presses: a click shorter than one tick
// can be published and then overwritten between two sim reads, so the sim
// never sees the rising edge. Here every boolean button LATCHES once pressed
// and stays reported-held until the next consume(), so no press is ever lost;
// everything else (aim target, weapon choice, timestamp) stays latest-wins.
//
// Granularity: multiple full click-release-click cycles inside ONE tick still
// collapse to a single held tick -- the sim is only defined at tick boundaries
// by design (ISSUES.md, "sub-tick fire offsets").
class LatchedInputBuffer {
   public:
    /// Render thread's side: records the latest sample and OR-latches its
    /// buttons in.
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

    /// Sim thread's side: returns the latest sample with latched buttons
    /// OR'd in, then clears the latches.
    /// @pre called exactly once per sim tick -- calling it more often splits
    /// a latched press across reads.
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

}  // namespace unbound
