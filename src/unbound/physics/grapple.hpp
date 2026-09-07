#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/world/structure_primitive.hpp"

// The grappling hook's own cast (PLAN-arm-alternatives): a pure function of state + map solids,
// with no physics effect of its own yet -- the follow-up plan the grapple's own dummy leaves for
// later adds the pull. Lives in `:sim` (like deployable_step.hpp) since it calls the swept
// collision kernel (surface_contact.hpp/collision.hpp).
namespace unbound {

/// \brief The point the grappling hook attaches to: a sphere of `k_grapple_hook_radius_mm` swept
///   from `origin` along unit `dir` for `range_mm` against `solids` (map structures + deployables,
///   `deployable_step.hpp`'s `worldSolids`, via `sweptStructureContacts`) and every agent's
///   capsule except `self` (`sweptSphereCapsuleOverlap`, current positions -- the capsule is
///   treated as stationary this tick, not swept itself).
/// \pre `dir` is a unit vector; `range_mm > 0`.
/// \detail The nearest hit (smallest `hit_t` across both the structure sweep and every agent's
///   own sweep) wins: `origin + dir * range_mm * hit_t`, rounded to int mm. Terrain and region
///   walls are never hit (they are not in `solids`) -- decision 2: "terrain and region walls are
///   'ground' and ignored". No hit at all (open air, or an unreachable target) returns the full
///   range end, `origin + dir * range_mm`. Pure.
[[nodiscard]] Vec3Point<ExactLength> grappleCast(Vec3Point<ExactLength> const& origin,
                                                 Vec3<double> const& dir, MilliMeterF64 range_mm,
                                                 std::span<StructurePrimitive const> solids,
                                                 std::vector<PlayerState> const& agents,
                                                 std::uint64_t self);

}  // namespace unbound
