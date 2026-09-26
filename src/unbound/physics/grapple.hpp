#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/grapple_state.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/world/structure_primitive.hpp"

// The grappling hook's own cast (PLAN-arm-alternatives, extended by PLAN-grapple-physics with a
// hit kind and flag targets): a pure function of state + map solids, with no physics effect of
// its own -- the pull itself lives in grapple_step.hpp. Lives in `:sim` (like deployable_step.hpp)
// since it calls the swept collision kernel (surface_contact.hpp/collision.hpp).
namespace unbound {

struct GameMap;

/// \brief What a cast landed on: `kind == k_none` is a miss or a `k_ground` stop (`anchor` = the
///   range end or the ground hit point, respectively -- see `outcome`); `k_world` the hit point on
///   a structure/deployable; `k_agent` the hooked agent's capsule CENTRE (not the surface point --
///   the cord pulls at the centre of mass) with `target_id` its `agent_id`; `k_flag` the flag's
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
///   against `solids` (map structures + deployables, `worldSolids`), every agent's capsule except
///   `self` (current positions, not swept), every `k_dropped`/`k_flying` flag's pole (an upright
///   capsule from `flag.position` to `flag.position + (0,0,k_flag_pole_height_mm)` of radius
///   `Grapple::flag_hit_radius`; `k_home`/`k_carried` flags are never hit) and, via `map`, terrain
///   and region walls
///   (`world/jet_clearance.hpp`'s `clearanceAlong`, PLAN-grapple-rope).
/// \pre `dir` is a unit vector; `range_mm > 0`.
/// \detail Let `d_solid` be the nearest attach candidate's own distance along `dir` (solids beat
///   agents beat flags on an exact tie, lower index first within each; infinite if none) and
///   `d_ground` be `clearanceAlong(map, origin, dir, range_mm, Grapple::ground_step, 0)`'s own
///   distance (infinite if it found nothing). `d_solid <= d_ground`: `outcome = k_attached`, same
///   `anchor`/`kind`/`target_id` rules as before (a `k_world` anchor is the sweep's contact point
///   rounded to int mm; a `k_agent`/`k_flag` anchor is the body's centre/pole midpoint at cast
///   time). Else, `d_ground < range_mm`: `outcome = k_ground`, `anchor = origin + dir * d_ground`
///   (rounded int mm), `kind = k_none`. Else: `outcome = k_miss`, `anchor = origin + dir *
///   range_mm`, `kind = k_none`. Since a structure is also in `solids`, `d_solid <= d_ground`
///   holds for it within the march's own sample spacing, so a structure hit always wins its own
///   tie against the ground. The sweep against `solids`/agents/flags is split into fixed ~1 m
///   segments (nearest first) so its own hit resolution does not degrade with `range_mm`. Pure.
[[nodiscard]] GrappleHit grappleCast(Vec3Point<ExactLength> const& origin, Vec3<double> const& dir,
                                     MilliMeterF64 range_mm, GameMap const& map,
                                     std::span<StructurePrimitive const> solids,
                                     std::vector<PlayerState> const& agents, std::uint64_t self,
                                     std::span<FlagState const> flags);

}  // namespace unbound
