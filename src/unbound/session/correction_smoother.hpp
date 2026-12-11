/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <map>
#include <numbers>
#include <optional>

#include "src/unbound/session/render_smoothing.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/world.hpp"

// Render-side easing of a predicted ego's snapshot corrections, the ego's render position
// those corrections are measured with, the render offsets of the ego's own rounds, and the
// easing of every other agent's corrections and view angles. Pure, SDL-free; local play's
// simulated-ping path and the client thread each own one of each.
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

/// \brief The render position (toRenderVec3i) of every agent of `world` by `spawn.agent_id`,
///   leaving out spawn-held agents (`live.vitals.spawn_hold_remaining_ns > 0`): the positions a
///   reconcile's corrections are measured between.
/// \detail For a repeated id the first agent counts (spawn-held or not, as localAgentPositionMm):
///   when the first is spawn-held the id is absent even if a later one is not. An empty world
///   gives an empty map.
[[nodiscard]] std::map<std::uint64_t, Vec3i> agentPositionsMm(WorldState const& world);

/// \brief Render-only easing of small snapshot corrections of every agent but the local one: each
///   remote's drawn body is held where it was and slides to its re-extrapolated position with a
///   31 ms half-life. Corrections summing past k_snap_mm are shown at once. The simulation state
///   is never touched.
class RemoteCorrections {
   public:
    /// \brief Per-tick factor each offset shrinks by: a half-life of about 31 ms (3.1 ticks).
    static constexpr double k_decay_per_tick = 0.8;
    /// \brief A summed offset longer than this (mm, 1 m) is dropped instead of eased: the largest
    ///   gap accepted between a drawn remote and the predicted one own shots are judged against.
    static constexpr double k_snap_mm = 1000.0;

    /// \brief Folds one reconcile in: `before` and `after` are agentPositionsMm of the predicted
    ///   world just before and just after GameClient::applySnapshot.
    /// \detail Per agent id other than `local_id`:
    ///   - in both maps: its offset becomes (its current unrounded offset, zero if none)
    ///     + (`before` − `after`); when that sum is longer than k_snap_mm the entry is dropped;
    ///   - in only one map, or in neither (died, respawned, spawn-held, left): the entry is
    ///     dropped;
    ///   - `local_id`: never gets an entry.
    ///   offsets() is unchanged until the next advanceTick, except that dropped entries are
    ///   removed from it at once.
    void onReconcile(std::map<std::uint64_t, Vec3i> const& before,
                     std::map<std::uint64_t, Vec3i> const& after, std::uint64_t local_id);
    /// \brief Once per published tick: for each entry, `prev_position_mm` is its offset (mm,
    ///   std::llround per axis) before and `position_mm` after multiplying it by
    ///   k_decay_per_tick (zero when the decayed length is under 1 mm).
    /// \detail Each entry keeps its offset unrounded (a double per axis, as CorrectionSmoother)
    ///   and only the published fields are rounded, so every offset reaches exactly zero. An
    ///   entry whose offset was already zero before this call is dropped, so an entry always
    ///   publishes its last non-zero `prev_position_mm` once with `position_mm` zero before it
    ///   goes. For every correction under k_snap_mm the returned `prev_position_mm` equals the
    ///   previous call's `position_mm` plus that agent's `before` − `after` within 1 mm per axis
    ///   (exactly, unless an axis of the decayed offset lies on a half mm).
    void advanceTick();
    /// \brief Drops every entry (Welcome, client rebuild).
    void reset();
    /// \brief The offsets the last advanceTick produced, by agent id; agents without an entry
    ///   are drawn where predicted. Empty for a fresh or reset instance.
    [[nodiscard]] std::map<std::uint64_t, RenderOffset> const& offsets() const;

   private:
    /// \brief The unrounded offset of one remote, mm per axis.
    struct Exact {
        double x = 0.0;
        double y = 0.0;
        double z = 0.0;
    };
    std::map<std::uint64_t, Exact> m_exact;
    std::map<std::uint64_t, RenderOffset> m_offsets;
};

/// \brief Render-only smoothing of every other agent's view angles, which the prediction carries
///   from the newest snapshot (so they step at the snapshot rate): each published tick the drawn
///   look moves toward the predicted one by the shortest arc with a 20 ms time constant.
class RemoteLookSmoother {
   public:
    /// \brief Time constant of the exponential approach (20 ms).
    static constexpr std::int64_t k_time_constant_ns = 20'000'000;
    /// \brief A yaw gap (wrapped to (−π, π]) or pitch gap larger than this (120°) is shown at once.
    static constexpr double k_snap_rad = 2.0 * std::numbers::pi / 3.0;

    /// \brief Once per published tick: moves each agent's drawn look toward its `live.look`
    ///   (view_yaw, view_pitch) in `world`, for every agent of `world.agents` but `local_id`.
    /// \detail Drawn angles are kept in double radians; per agent:
    ///   - first sight, spawn-held (`spawn_hold_remaining_ns > 0`), or |wrapped yaw gap| >
    ///     k_snap_rad or |pitch gap| > k_snap_rad: the drawn look becomes the target exactly;
    ///   - otherwise yaw += wrapped gap × α and pitch += gap × α, α = 1 − exp(−k_physics_tick_ns /
    ///     k_time_constant_ns); once the gap quantises to the target the drawn look becomes the
    ///     target exactly;
    ///   - an agent with no body in `world` (absent) loses its entry, so a respawn starts fresh.
    ///   A constant target is reproduced exactly at once on first sight and stays exact; from a
    ///   gap at or under k_snap_rad the published quanta equal the target after at most 22 calls.
    ///   For a repeated id the first agent counts. `local_id` never gets an entry.
    void advanceTick(WorldState const& world, std::uint64_t local_id);
    /// \brief Drops every entry (Welcome, client rebuild).
    void reset();
    /// \brief The drawn looks after the last advanceTick, by agent id, quantised with
    ///   yawToQuantum and pitchToQuantum. Empty for a fresh or reset instance.
    [[nodiscard]] std::map<std::uint64_t, LookQuanta> const& looks() const;

   private:
    /// \brief One agent's drawn look, radians.
    struct Drawn {
        double yaw = 0.0;
        double pitch = 0.0;
    };
    std::map<std::uint64_t, Drawn> m_drawn;
    std::map<std::uint64_t, LookQuanta> m_looks;
};

}  // namespace unbound
