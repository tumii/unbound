/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <map>
#include <optional>

#include "src/unbound/session/render_smoothing.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/world.hpp"

// Render-side easing of a predicted ego's snapshot corrections, the ego's render position
// those corrections are measured with, and the render offsets of the ego's own rounds. Pure,
// SDL-free; local play's simulated-ping path and the client thread each own one of each.
namespace unbound {

/// \brief The render position (toRenderVec3i) of the agent `id` in `world`, or nullopt when it
///   has no body there (unspawned or dead) or its body is spawn-held
///   (`live.vitals.spawn_hold_remaining_ns > 0`): a held body is placed, never eased. What a
///   snapshot correction moved is measured with it.
/// \detail The first agent of `world.agents` whose `spawn.agent_id` is `id` is taken; when that
///   one is spawn-held the result is nullopt even if a later agent with the same id is not.
[[nodiscard]] std::optional<Vec3i> localAgentPositionMm(WorldState const& world, std::uint64_t id);

/// \brief Render-side easing of a predicted ego's snapshot corrections: an offset added to the
///   published ego (body, prev_position and what it carries, see SessionViewBuilder::setWorld),
///   so a misprediction's fix or an unpredicted knock slides over about 200 ms instead of
///   popping. The simulation state is never touched.
/// \detail A fresh smoother has offset {0, 0, 0}. When applySnapshot moves the predicted ego (a
///   genuine misprediction; with tick-tagged inputs a correct prediction reconciles as a no-op),
///   the render keeps showing the pre-correction position and decays the difference
///   exponentially.
class CorrectionSmoother {
   public:
    /// \brief Per-tick factor the remaining offset shrinks by: a half-life of about 43 ms
    ///   (4.3 ticks at 100 Hz), 95 % gone after about 184 ms.
    static constexpr double k_decay_per_tick = 0.85;
    /// \brief A summed offset longer than this (mm, 12 m) is reset to zero instead of eased:
    ///   above the largest knock a correction carries (about 40 m/s times the 30-tick lead cap).
    ///   Real teleports (respawn, rejoin, spawn re-placement) are reset by the caller, not by
    ///   this.
    static constexpr double k_snap_mm = 12000.0;

    /// \brief Adds `before_mm - after_mm` (the ego's render positions around one reconcile) to
    ///   the offset. When the summed offset is longer than k_snap_mm, the offset becomes zero
    ///   instead.
    void onCorrection(Vec3i const& before_mm, Vec3i const& after_mm);
    /// \brief Once per published tick: returns {position_mm, prev_position_mm} where
    ///   `prev_position_mm` is offsetMm() before and `position_mm` is offsetMm() after
    ///   multiplying the offset by k_decay_per_tick (an offset shorter than 1 mm after the
    ///   multiply becomes zero).
    /// \detail Corrections folded in since the previous call are part of `prev_position_mm`, so
    ///   for every correction under k_snap_mm the returned `prev_position_mm` equals the previous
    ///   call's `position_mm` plus `before_mm - after_mm` within 1 mm per axis (exactly, unless
    ///   an axis of the decayed offset lies on a half mm). A zero offset returns {0, 0}.
    [[nodiscard]] RenderOffset advanceTick();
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

/// \brief Render-only offsets of one owner's rounds, so a round first published while that
///   owner's body is drawn displaced (CorrectionSmoother) leaves the drawn gun and merges onto
///   its simulated path. The simulation never sees them.
class OwnRoundOffsets {
   public:
    /// \brief Once per published tick, after the owner's CorrectionSmoother::advanceTick (whose
    ///   result is `ego`): updates one entry per round of `world.projectiles` whose
    ///   `spawn.owner == owner`, and drops every other entry.
    /// \detail Per round of `owner`, by `spawn.id`:
    ///   - not tracked yet: tracked with entry `ego` (both fields as given), also when `ego` is
    ///     zero, so a round fired with no ego offset stays at zero for its whole flight. Its
    ///     unrounded offset (a double per axis) starts at `ego.position_mm`;
    ///   - tracked: the unrounded offset is multiplied by CorrectionSmoother::k_decay_per_tick
    ///     (and becomes exactly zero when its length is then under 1 mm); `prev_position_mm`
    ///     becomes the previous call's `position_mm`, and `position_mm` the unrounded offset
    ///     rounded per axis with std::llround. Decaying the unrounded value (never the rounded
    ///     one) is what lets every offset reach zero. Later ego corrections never change a
    ///     tracked round.
    ///   Rounds of other owners are ignored. A tracked id absent from `world.projectiles` (or no
    ///   longer of `owner`) is dropped; were it to come back it counts as not tracked yet.
    void advanceTick(WorldState const& world, std::uint64_t owner, RenderOffset const& ego);
    /// \brief Drops every entry (Welcome, client rebuild).
    void reset();
    /// \brief One entry per tracked round, zero offsets included.
    [[nodiscard]] std::map<std::uint64_t, RenderOffset> const& offsets() const;

   private:
    /// \brief The unrounded offset of one tracked round, mm per axis.
    struct Exact {
        double x = 0.0;
        double y = 0.0;
        double z = 0.0;
    };
    std::map<std::uint64_t, RenderOffset> m_offsets;
    std::map<std::uint64_t, Exact> m_exact;
};

}  // namespace unbound
