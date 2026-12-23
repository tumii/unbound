/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"

// The grappling hook's phase and the rope's pivots as pure data (`AgentGrapple` holds them).
namespace unbound {

/// \brief The phase of an agent's grappling hook: `k_idle` (no hook out), `k_flying` (the hook is
///   in the air, `AgentGrapple::anchor`/`hook_velocity` its centre and velocity, the rope paying
///   out with no force), `k_attached` (the rope holds `AgentGrapple::target`), `k_retracting` (the
///   hook runs back to the launcher over `Grapple::retract`, no rope physics).
enum class GrapplePhase : std::uint8_t { k_idle, k_flying, k_attached, k_retracting };

/// \brief Number of `GrapplePhase` values; the decoder rejects a byte at or past it.
inline constexpr std::size_t k_grapple_phase_count = 4;

/// \brief What a rope pivot wraps: `k_edge` a straight edge of a box or wedge or a rim of a pipe
///   (arc or bend), `k_round` the side of a frustum, a sphere, a capsule or a pipe's outer shell
///   (feature 0), `k_point` a fixed bend point (a frustum's rim, a capsule's cap, or a bend the
///   rope cannot lie round).
enum class RopePivotKind : std::uint8_t { k_edge, k_round, k_point };

/// \brief Number of `RopePivotKind` values; the decoder rejects a byte at or past it.
inline constexpr std::size_t k_rope_pivot_kind_count = 3;

/// \brief Most pivots one rope holds. A wrap that needs one more, or a second `k_edge`, snaps the
///   rope (`updateRopePivots`).
inline constexpr std::uint8_t k_rope_max_pivots = 2;

/// \brief One place the rope bends around a map structure.
/// \detail `structure` indexes `GameMap::structures`. `feature` is `ropePivotAxis`'s feature index
///   (0 for `k_point`). `winding` is +1 or -1 for `k_edge`/`k_round` (always +1 on a sphere) and 0
///   for `k_point`. `wrapped_urad` is the wrapped angle in micro-radians, > 0 while the pivot
///   exists (0 for `k_point`); a pole wound twice holds about 4π. `far_point`/`owner_point`: where
///   the rope meets the pivot coming from the far end and where it leaves toward the owner, a
///   rope radius off the surface; equal for `k_point` (the bend point). Default-constructed for
///   unused entries.
struct RopePivot {
    RopePivotKind kind = RopePivotKind::k_point;
    std::uint16_t structure = 0;
    std::uint8_t feature = 0;
    std::int8_t winding = 0;
    std::int32_t wrapped_urad = 0;
    Vec3Point<ExactLength> far_point;
    Vec3Point<ExactLength> owner_point;
};

/// \brief Whether two pivots hold the same fields, points compared component-wise (`Vec3Point` has
///   no `operator==` of its own).
constexpr bool operator==(RopePivot const& a, RopePivot const& b) {
    auto const same_point = [](Vec3Point<ExactLength> const& p, Vec3Point<ExactLength> const& q) {
        return p.x == q.x && p.y == q.y && p.z == q.z;
    };
    return a.kind == b.kind && a.structure == b.structure && a.feature == b.feature &&
           a.winding == b.winding && a.wrapped_urad == b.wrapped_urad &&
           same_point(a.far_point, b.far_point) && same_point(a.owner_point, b.owner_point);
}

}  // namespace unbound
