/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

#include "unbound/common/vec3.hpp"
#include "unbound/state/world.hpp"

// Render-side easing of a predicted ego's snapshot corrections, and the ego's render position
// those corrections are measured with. Pure, SDL-free; local play's simulated-ping path and the
// client thread each own one smoother.
namespace unbound {

/// \brief The render position (toRenderVec3i) of the agent `id` in `world`, or nullopt when it
///   has no body there (unspawned or dead): what a snapshot correction moved is measured with it.
/// \detail The first agent of `world.agents` whose `spawn.agent_id` is `id` is taken.
[[nodiscard]] std::optional<Vec3i> localAgentPositionMm(WorldState const& world, std::uint64_t id);

/// \brief Render-side easing of a predicted ego's snapshot corrections: an offset added to the
///   published ego position only, so a misprediction's fix lands over about 100 ms instead of
///   as a snap. The simulation state is never touched.
/// \detail A fresh smoother has offset {0, 0, 0}. When applySnapshot moves the predicted ego (a
///   genuine misprediction; with tick-tagged inputs a correct prediction reconciles as a no-op),
///   the render keeps showing the pre-correction position and decays the difference
///   exponentially.
class CorrectionSmoother {
   public:
    /// \brief Per-tick factor the remaining offset shrinks by (about a 60 ms half-life at
    ///   100 Hz): fast enough to stay honest to the authoritative state, slow enough that a
    ///   few-cm correction reads as a nudge, not a pop.
    static constexpr double k_decay_per_tick = 0.85;
    /// \brief An offset longer than this (mm, 2 m) is a teleport (respawn, rejoin), not a
    ///   misprediction.
    static constexpr double k_snap_mm = 2000.0;

    /// \brief Adds `before_mm - after_mm` (the ego's render positions around one reconcile) to
    ///   the offset. When the summed offset is longer than k_snap_mm, the offset becomes zero
    ///   instead.
    void onCorrection(Vec3i const& before_mm, Vec3i const& after_mm);
    /// \brief Once per published tick: multiplies the offset by k_decay_per_tick; an offset
    ///   shorter than 1 mm afterwards becomes zero.
    void decay();
    /// \brief Sets the offset to zero.
    void reset();
    /// \brief The offset, each axis rounded to the nearest mm (std::llround, half away from
    ///   zero).
    [[nodiscard]] Vec3i offsetMm() const;

   private:
    double m_x = 0.0;
    double m_y = 0.0;
    double m_z = 0.0;
};

}  // namespace unbound
