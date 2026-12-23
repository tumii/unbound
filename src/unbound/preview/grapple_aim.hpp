/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/physics/grapple.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// \brief The grapple aim orb's smallest radius, near the cast origin (engineering choice).
inline constexpr double k_grapple_aim_orb_min_radius_mm = 150.0;
/// \brief The grapple aim orb's radius per mm of distance from the cast origin (about 6 px at
///   40 m on a 1080p, 90 degree view; engineering choice).
inline constexpr double k_grapple_aim_orb_angular_radius = 0.006;
/// \brief Every how many flight steps the aim preview records a path point (engineering choice:
///   the arc's curvature is small, and this many steps of flight stay well below a visible kink).
inline constexpr std::int64_t k_grapple_aim_path_sample_ticks = 5;

/// \brief What a grapple release this tick would do: where the cast starts, how far it reaches,
///   what it hits, and the path the hook flies.
/// \todo ISSUE 26-09-28-04 Aim aids art: 1 px beam, owner's body blocks beam
struct GrappleAimPreview {
    Vec3<Length> origin;
    Length range;
    /// As the cast reports it: a deployable is `k_world` with its index in the solids, although the
    /// rope attached there is stored as `k_deployable`.
    GrappleHit hit;
    /// The hook's flight as drawn: `origin`, then its centre after every
    /// k_grapple_aim_path_sample_ticks-th step, then the flight's end (the hit's anchor on
    /// k_attached/k_ground, the last position on k_miss) unless it equals the last point.
    /// Always at least two points.
    std::vector<Vec3<Length>> path;
};

/// \brief The hook flight `ego` would launch if it released the throw key this tick, or nullopt
///   when it is not charging a grapple (`ego.live.arm.item != ArmItem::k_grapple` or
///   `ego.live.arm.charge_ns <= 0`).
/// \pre `ego` is in `world.agents` or is the ego of a preview world built by previewWorld.
/// \detail The same launch stepWorld's cast uses (world_step.cpp's decidingAimTarget + grapple
///   pass): aim target = effectiveAimTarget(ego, held_aim_target); basis =
///   grappleLaunchBasis(ego, aim target, effectiveConstraint(world).plane); position =
///   basis.origin, velocity =
///   `hookLaunchVelocity(basis)`. Then `stepHookFlight` against `SolidSet{map,
///   deployableSolids(world.deployables)}`, `world.agents` (ego excluded by `ego.spawn.agent_id`)
///   and `world.flags` is repeated at most `k_grapple lifetime / k_physics_tick` times:
///   - a hit ends it with that hit (`k_attached` or `k_ground`);
///   - a straight distance from basis.origin above `Grapple::range` ends it as `k_miss` (`kind
///     k_none`) with the anchor at that position;
///   - running out of steps ends it as `k_miss` with the anchor at the last position.
///   origin = basis.origin, range = `Grapple::range`. path = origin, then the hook's position
///   after step k for every k (counted from 1) divisible by k_grapple_aim_path_sample_ticks that
///   the flight completes without a hit, then the end (hit.anchor) appended unless it equals the
///   last point; a flight whose first step hits gives exactly (origin, anchor). A zero-length miss
///   (no step taken) still gives two points, both at origin. The preview ignores the ego's own
///   motion during the flight and rope wrapping; the sim launches from the release tick's post-step
///   state, so the orb leads the real flight by at most one tick of the ego's own motion. Pure.
[[nodiscard]] std::optional<GrappleAimPreview> previewGrappleAim(
    WorldState const& world, GameMap const& map, PlayerState const& ego,
    std::optional<Vec3Point<ExactLength>> const& held_aim_target);

/// \brief The hit orb's radius at `distance_mm` from the cast origin:
///   max(k_grapple_aim_orb_min_radius_mm, distance_mm * k_grapple_aim_orb_angular_radius). Pure.
[[nodiscard]] double grappleAimOrbRadiusMm(double distance_mm);

}  // namespace unbound
