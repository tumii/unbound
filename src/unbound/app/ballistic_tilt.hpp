/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/physics/ballistic_aim.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/rules.hpp"

// The drawn tilt of a guided shoulder gravity weapon (the large carrier's or the arm's) onto its
// ballistic launch: which agents tilt,
// a per-tick cache of the solve that reuses
// an agent's previous solve while nothing that matters moved, the crosshair's owner and its
// launch elevation, whether it is out of reach and the max-range elevation its shaft reads.
// main.cpp and tools/scene_viewer both call it.
namespace unbound::app {

/// \brief Reuse tolerances of `BallisticTiltCache`: an agent's previous solve is kept while its
///   laser mark moved less than `k_tilt_reuse_mark_mm`, its muzzle less than
///   `k_tilt_reuse_muzzle_mm` and its velocity less than `k_tilt_reuse_velocity_mm_per_s`.
///   Engineering choices.
inline constexpr double k_tilt_reuse_mark_mm = 50.0;
inline constexpr double k_tilt_reuse_muzzle_mm = 20.0;
inline constexpr double k_tilt_reuse_velocity_mm_per_s = 100.0;

/// \brief The launch the presentation draws `agent`'s current weapon along:
///   `ballisticLaunch(agents, map, constraint, agent, agent.live.slots.current,
///   (agent.spawn.agent_id << 32) | agent.live.projectiles_spawned)` -- the id the agent's next
///   shot gets, the one `stepWorld`'s fire path passes, so the drawn barrel and the fired round
///   share the solve.
/// \pre as `ballisticLaunch` with `slot = agent.live.slots.current`.
[[nodiscard]] std::optional<BallisticLaunch> drawnBallisticLaunch(
    std::span<PlayerState const> agents, GameMap const& map, MovementConstraint const& constraint,
    PlayerState const& agent);

/// \brief One `BallisticTilt` per agent of `agents` whose current shoulder weapon (a guided
///   carrier: the large carrier's or the arm's) gets the ballistic aim this tick, in `agents`
///   order.
/// \pre every agent's `slots.current < k_inventory_slot_count` and `suit_type` valid.
/// \detail An agent whose `drawnBallisticLaunch` has a value gets `{agent_id, aim_point in mm
///   doubles, elevation_rad, body.position in mm doubles}`, every other agent none. So an agent
///   tilts only while its current slot is a guided carrier (`guidedCarrierSlot`: the large
///   carrier's, or the arm slot while the arm fires a weapon), the weapon launches a gravity
///   round, the session is free heading, it is guided (`look.guided`) and its laser is warm
///   (`look.laser_warmup_ns >= k_laser_warmup_ns`), and its laser's eye ray ends on a solid or an
///   agent. `reaches` copies the launch's `reaches` (false: the mark is out of reach and the
///   launch is the max-range fallback). Pure; each entry costs up to two full ballistic solves.
[[nodiscard]] std::vector<BallisticTilt> ballisticTilts(std::span<PlayerState const> agents,
                                                        GameMap const& map,
                                                        MovementConstraint const& constraint);

/// \brief `ballisticTilts` refreshed at most once per sim tick, reusing each agent's previous
///   solve while its weapon, mark, muzzle and velocity barely moved.
class BallisticTiltCache {
   public:
    /// \brief Whether the stored tilts are those of `tick`: an `update` since the last `reset`
    ///   (or since construction) was made with this `tick`. A caller checks it to skip gathering
    ///   the agents on a hit.
    [[nodiscard]] bool current(TickPoint tick) const;

    /// \brief The tilts the last `update` returned; empty after construction or `reset`.
    [[nodiscard]] std::vector<BallisticTilt> const& tilts() const;

    /// \brief The tilts of `agents` at `tick`.
    /// \pre as `ballisticTilts`.
    /// \detail When `current(tick)`, returns the stored list unchanged (whatever `agents`, `map`
    ///   or `constraint` are now). Otherwise builds the list in `agents` order: an agent without
    ///   `ballisticMark(agents, map, constraint, agent, agent.live.slots.current)` gets no entry
    ///   (and its stored solve is dropped). An agent with a mark `Q` reuses its stored solve `L`
    ///   (from the last `update` that listed it) when all of: the current weapon is the one `L` was
    ///   solved for; `|Q - L.mark| < k_tilt_reuse_mark_mm`; `|tickStartLaunchBasis(agent,
    ///   fireLaunchBasis(agent, L.aim_point, next id)).origin - L.muzzle| < k_tilt_reuse_muzzle_mm`
    ///   (`L.muzzle` is `ballisticLaunch`'s tick-start `O2`, so like is compared with like); and
    ///   the body velocity differs by less than `k_tilt_reuse_velocity_mm_per_s` from the one `L`
    ///   was solved with. Otherwise it solves `drawnBallisticLaunch` afresh (no entry when that is
    ///   `nullopt`). Each entry is
    ///   `{agent_id, L.aim_point, L.elevation_rad, the agent's body.position now, L.reaches}`. A
    ///   fresh solve equals `ballisticTilts`' entry; a reused one was solved for a mark, muzzle and
    ///   velocity within the tolerances of the current ones, so the drawn barrel may differ from
    ///   the fired round's fresh solve by roughly `(k_tilt_reuse_mark_mm +
    ///   k_tilt_reuse_muzzle_mm) / D` radians at a mark `D` away (about 0.2 degrees at 20 m); the
    ///   fired round is always solved fresh by `stepWorld`. Stores `tick`. The reference stays
    ///   valid until the next `update` or `reset`.
    [[nodiscard]] std::vector<BallisticTilt> const& update(TickPoint tick,
                                                           std::span<PlayerState const> agents,
                                                           GameMap const& map,
                                                           MovementConstraint const& constraint);

    /// \brief Forgets the tick, the tilts and every stored solve, as a fresh cache.
    void reset();

   private:
    struct Solve {
        std::uint64_t agent_id = 0;
        weapon::WeaponType weapon = weapon::WeaponType::k_none;
        Vec3<double> velocity_mm_per_s{};
        BallisticLaunch launch;
    };
    std::optional<TickPoint> m_tick;
    std::vector<BallisticTilt> m_tilts;
    std::vector<Solve> m_solves;
};

/// \brief Whose aim the frame's crosshair shows: with `scene.follow_active`, the followed agent
///   (`scene.follow_state.agent_id`) when `scene.follow_first_person`, else `nullopt` (a
///   third-person follow draws no crosshair); without a follow, `scene.ego.agent_id` when
///   `scene.ego_has_body`, else `nullopt`. Pure.
[[nodiscard]] std::optional<std::uint64_t> crosshairOwner(FrameScene const& scene);

/// \brief The launch elevation the crosshair reads: the `elevation_rad` of the first entry of
///   `tilts` whose `agent_id` is `owner_id`, else `nullopt` (also when `owner_id` is `nullopt`,
///   a frame whose crosshair has no owner). Pure.
[[nodiscard]] std::optional<double> crosshairLaunchElevation(std::span<BallisticTilt const> tilts,
                                                             std::optional<std::uint64_t> owner_id);

/// \brief Whether the crosshair's owner's tilt is out of reach: the first entry of `tilts` whose
///   `agent_id` is `owner_id` has `reaches == false`; false when there is none or `owner_id` is
///   nullopt. Pure.
[[nodiscard]] bool crosshairOutOfReach(std::span<BallisticTilt const> tilts,
                                       std::optional<std::uint64_t> owner_id);

/// \brief `levelMaxRangeElevation` per weapon, computed on first use and kept.
class MaxRangeElevationCache {
   public:
    /// \brief `levelMaxRangeElevation(weapon)` (physics/ballistic_aim.hpp) when
    ///   `hasBallisticAim(weapon)`, else nullopt; the first call per weapon computes it, later
    ///   calls return the stored value (equal bits).
    /// \pre `weapon < WeaponType::k_count`.
    [[nodiscard]] std::optional<double> elevation(weapon::WeaponType weapon);

   private:
    std::array<std::optional<std::optional<double>>, toUnderlying(weapon::WeaponType::k_count)>
        m_values{};
};

/// \brief The max-range elevation the crosshair's shaft reads: with `s` the owner's state
///   (`scene.follow_state` when `scene.follow_active && scene.follow_first_person`, else
///   `scene.ego` when `scene.ego_has_body` and no follow is active, else none, as
///   `crosshairOwner`), `cache.elevation(render::crosshairWeapon(s))`; nullopt when there is no
///   owner.
[[nodiscard]] std::optional<double> crosshairMaxRangeElevation(FrameScene const& scene,
                                                               MaxRangeElevationCache& cache);

}  // namespace unbound::app
