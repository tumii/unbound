#pragma once

#include <optional>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/grapple.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/world/map_data.hpp"

namespace unbound {

/// \brief The grapple aim orb's smallest radius, near the cast origin (engineering choice).
inline constexpr double k_grapple_aim_orb_min_radius_mm = 150.0;
/// \brief The grapple aim orb's radius per mm of distance from the cast origin (about 6 px at
///   40 m on a 1080p, 90 degree view; engineering choice).
inline constexpr double k_grapple_aim_orb_angular_radius = 0.006;

/// \brief What a grapple release this tick would do: where the cast starts, how far it reaches,
///   and what it hits.
/// \todo ISSUE 26-09-28-04 Aim aids art: faint reach tint, grey orb, 1 px beam, owner's body blo...
struct GrappleAimPreview {
    Vec3<Length> origin;
    Length range;
    GrappleHit hit;
};

/// \brief The grapple cast `ego` would make if it released the throw key this tick, or nullopt
///   when it is not charging a grapple (`ego.live.arm.item != ArmItem::k_grapple` or
///   `ego.live.arm.charge_ns <= 0`).
/// \pre `ego` is in `world.agents` or is the ego of a preview world built by previewWorld.
/// \detail The same composition stepWorld's cast uses (world_step.cpp's decidingAimTarget +
///   grapple pass): aim target = effectiveAimTarget(ego, held_aim_target); basis =
///   grappleLaunchBasis(ego, aim target); dir = basisViewAimDirection(basis); hit =
///   grappleCast(basis.origin, dir, Grapple::range, map, worldSolids(map, world.deployables),
///   world.agents, ego.spawn.agent_id, world.flags). origin = basis.origin. range = Grapple::range.
///   The sim casts from the release tick's post-step state, so the orb leads the real cast by at
///   most one tick of the ego's own motion. It is identical for an agent that does not move in
///   that tick. Pure.
[[nodiscard]] std::optional<GrappleAimPreview> previewGrappleAim(
    WorldState const& world, GameMap const& map, PlayerState const& ego,
    std::optional<Vec3Point<ExactLength>> const& held_aim_target);

/// \brief The hit orb's radius at `distance_mm` from the cast origin:
///   max(k_grapple_aim_orb_min_radius_mm, distance_mm * k_grapple_aim_orb_angular_radius). Pure.
[[nodiscard]] double grappleAimOrbRadiusMm(double distance_mm);

}  // namespace unbound
