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
// everything else (aim target, weapon choice, timestamp, thrust_z) stays
// latest-wins.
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
        m_fire_held_latch |= sampled.fire_held;
        m_fire_pressed_latch |= sampled.fire_pressed;
        m_jump_pressed_latch |= sampled.jump_pressed;
        m_ski_held_latch |= sampled.ski_held;
        m_throw_held_latch |= sampled.throw_held;
        m_attach_held_latch |= sampled.attach_held;
        m_jet_held_latch |= sampled.jet_held;
        m_dash_pressed_latch |= sampled.dash_pressed;
        m_left_pressed_latch |= sampled.move_left;
        m_right_pressed_latch |= sampled.move_right;
        m_forward_pressed_latch |= sampled.move_forward;
        m_back_pressed_latch |= sampled.move_back;
    }

    /// Sim thread's side: returns the latest sample with latched buttons
    /// OR'd in, then clears the latches.
    /// @pre called exactly once per sim tick -- calling it more often splits
    /// a latched press across reads.
    PlayerInputState consume() {
        std::lock_guard<std::mutex> lock(m_mutex);
        PlayerInputState out = m_latest;
        out.fire_held |= m_fire_held_latch;
        out.fire_pressed |= m_fire_pressed_latch;
        out.jump_pressed |= m_jump_pressed_latch;
        out.ski_held |= m_ski_held_latch;
        out.throw_held |= m_throw_held_latch;
        out.attach_held |= m_attach_held_latch;
        out.jet_held |= m_jet_held_latch;
        out.dash_pressed |= m_dash_pressed_latch;
        out.move_left |= m_left_pressed_latch;
        out.move_right |= m_right_pressed_latch;
        out.move_forward |= m_forward_pressed_latch;
        out.move_back |= m_back_pressed_latch;
        m_fire_held_latch = false;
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
        return out;
    }

   private:
    mutable std::mutex m_mutex;
    PlayerInputState m_latest;
    // Pressed at any point since the last consume() -- the anti-loss latches.
    bool m_fire_held_latch = false;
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
};

}  // namespace unbound
