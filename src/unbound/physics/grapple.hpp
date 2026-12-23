/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/grapple_state.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/structure/structure_primitive.hpp"

// The grappling hook's swept cast (with a hit kind and flag targets) and its ballistic flight: pure
// functions of state + map solids, with no physics effect of their own -- the rope and its pull
// live in grapple_step.hpp. Lives in `:sim` (like deployable_step.hpp)
// since it calls the collision kernel (first_hit.hpp/collision.hpp).
namespace unbound {

struct GameMap;

/// \brief What a cast landed on: `kind == k_none` is a miss or a `k_ground` stop (`anchor` = the
///   range end or the ground hit point, respectively -- see `outcome`); `k_world` the hit point on
///   a structure or a deployable (a rope attached to a deployable is stored as `k_deployable`,
///   `advanceGrappleHook`, physics/grapple_step.hpp); `k_agent` the hooked agent's capsule CENTRE
///   (not the surface point -- the cord pulls at the centre of mass) with `target_id` its
///   `agent_id`; `k_flag` the flag's
///   pole midpoint (`position + (0,0,k_flag_pole_height_mm/2)`) with `target_id` its index in
///   `flags`.
struct GrappleHit {
    Vec3Point<ExactLength> anchor;
    GrappleTargetKind kind = GrappleTargetKind::k_none;
    std::uint64_t target_id = 0;
    GrappleCastOutcome outcome = GrappleCastOutcome::k_miss;
};

/// \brief The point and body the grappling hook attaches to: a sphere of radius
///   `weapon::describe(k_grapple_hook).radius` swept from `origin` along unit `dir` for `range_mm`
///   against `solids` (`SolidSet{map, deployableSolids(...)}`: the map structures first, then the
///   deployables), every agent's capsule except
///   `self` (current positions, not swept), every `k_dropped`/`k_flying` flag's pole (an upright
///   capsule from `flag.live.position` to `flag.live.position + (0,0,k_flag_pole_height_mm)` of
///   radius `Grapple::flag_hit_radius`; `k_home`/`k_carried` flags are never hit) and, via `map`,
///   terrain and region walls
///.
/// \pre `dir` is a unit vector; `range_mm > 0`.
/// \detail Let `d_solid` be the nearest attach candidate's own distance along `dir` (solids beat
///   agents beat flags on an exact tie, lower index first within each; infinite if none) and
///   `d_ground` be `clearanceAlong(map, origin, dir, range_mm, Grapple::ground_step, 0)`'s own
///   distance (infinite if it found nothing). `d_solid <= d_ground`: `outcome = k_attached`, with
///   `anchor`/`kind`/`target_id` set as follows (a `k_world` anchor is the hook centre where the
///   sweep first touched, rounded to int mm, and `target_id` the hit solid's index in `solids`,
///   below `map.structures.size()` for a map structure when `solids` is `SolidSet{map,
///   deployableSolids(...)}`; a `k_agent`/`k_flag` anchor is the body's centre/pole midpoint at
///   cast time). Else, `d_ground < range_mm`: `outcome = k_ground`, `anchor = origin + dir *
///   d_ground` (rounded int mm), `kind = k_none`. Else: `outcome = k_miss`, `anchor = origin + dir
///   * range_mm`, `kind = k_none`. Since a structure is also in `solids`, `d_solid <= d_ground`
///   holds for it: the hook's sphere touches it no later than its centre enters it, so a structure
///   hit always wins its own tie against the ground. `solids` are swept once over the whole range,
///   exactly (`firstSolidHit`, physics/first_hit.hpp: a solid of any thickness is met, and one
///   touched at `origin` is a hit at distance 0). The sweep against agents and flags is split into
///   fixed ~1 m segments (nearest first) so its own hit resolution does not degrade with
///   `range_mm`. It is sampled: an agent's or flag's distance may be late by up to half the
///   combined radius of hook and body, so a solid that close behind the body's front can win. The
///   result is the same whether or not `solids` carries a structure grid. Pure.
/// \todo ISSUE 26-12-22-34 A wall can beat an agent the hook grazes first
[[nodiscard]] GrappleHit grappleCast(Vec3Point<ExactLength> const& origin, Vec3<double> const& dir,
                                     MilliMeterF64 range_mm, GameMap const& map, SolidSet solids,
                                     std::vector<PlayerState> const& agents, std::uint64_t self,
                                     std::span<FlagState const> flags);

/// \brief The hook's launch velocity: `basis.shooter_velocity` + `basisViewAimDirection(basis)` *
///   the `k_grapple` row's launch speed, each component rounded to whole mm/s. Pure.
[[nodiscard]] Vec3<ExactSpeed> hookLaunchVelocity(LaunchBasis const& basis);

/// \brief One tick of hook flight: the next centre and velocity, and the hit that ended the
///   flight this tick, if any.
struct HookFlightTick {
    Vec3Point<ExactLength> position;
    Vec3<ExactSpeed> velocity;
    std::optional<GrappleHit> hit;
};

/// \brief Advances a hook at `position` with `velocity` by one `k_physics_tick`: gravity, then a
///   swept cast along the tick's segment.
/// \pre `self` is the owner's `agent_id`.
/// \detail velocity' = `velocity` + (0, 0, -`k_gravity`) * tick, rounded to whole mm/s; end =
///   `position` + velocity' * tick, rounded to mm. No drag; no map-edge or play-bounds rule.
///   When |end - position| >= 1 mm: hit = `grappleCast(position, unit(end - position), |end -
///   position|, map, solids, agents, self, flags)`. On `k_attached`/`k_ground` the returned
///   `position` is `hit.anchor`, `velocity` is velocity', and `hit` is set. On `k_miss`, or a
///   segment shorter than 1 mm, `position` = end, `velocity` = velocity', no hit. So a hook falls
///   by exactly g * tick of vertical speed per tick, attaches on structures, deployables, agents
///   (not `self`) and free flags, and stops on terrain and region walls. Pure.
[[nodiscard]] HookFlightTick stepHookFlight(Vec3Point<ExactLength> const& position,
                                            Vec3<ExactSpeed> const& velocity, GameMap const& map,
                                            SolidSet solids, std::vector<PlayerState> const& agents,
                                            std::uint64_t self, std::span<FlagState const> flags);

}  // namespace unbound
