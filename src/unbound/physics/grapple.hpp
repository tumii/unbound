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

/// \brief What a cast landed on: `kind == k_none` is a miss (`anchor` = the range end); `k_world`
///   the hit point on a structure/deployable; `k_agent` the hooked agent's capsule CENTRE (not the
///   surface point -- the cord pulls at the centre of mass) with `target_id` its `agent_id`;
///   `k_flag` the flag's pole midpoint (`position + (0,0,k_flag_pole_height_mm/2)`) with
///   `target_id` its index in `flags`.
struct GrappleHit {
    Vec3Point<ExactLength> anchor;
    GrappleTargetKind kind = GrappleTargetKind::k_none;
    std::uint64_t target_id = 0;
};

/// \brief The point and body the grappling hook attaches to: a sphere of `k_grapple_hook_radius_mm`
///   swept from `origin` along unit `dir` for `range_mm` against `solids` (map structures +
///   deployables, `worldSolids`), every agent's capsule except `self` (current positions, not
///   swept), and every `k_dropped`/`k_flying` flag's pole (an upright capsule from
///   `flag.position` to `flag.position + (0,0,k_flag_pole_height_mm)` of radius
///   `k_grapple_flag_hit_radius_mm`; `k_home`/`k_carried` flags are never hit).
/// \pre `dir` is a unit vector; `range_mm > 0`.
/// \detail The nearest hit (smallest sweep parameter) wins; on an exact tie solids beat agents
///   beat flags, lower index first. A `k_world` anchor is the sweep's contact point rounded to
///   int mm; a `k_agent`/`k_flag` anchor is the body's centre/pole midpoint at the time of the
///   cast, not the contact point. Terrain and region walls are never hit (not in `solids`). No
///   hit returns `{origin + dir * range_mm, k_none, 0}`. The sweep is split into fixed ~1 m
///   segments (nearest first) so the hit resolution does not degrade with `range_mm`. Pure.
[[nodiscard]] GrappleHit grappleCast(Vec3Point<ExactLength> const& origin, Vec3<double> const& dir,
                                     MilliMeterF64 range_mm,
                                     std::span<StructurePrimitive const> solids,
                                     std::vector<PlayerState> const& agents, std::uint64_t self,
                                     std::span<FlagState const> flags);

}  // namespace unbound
