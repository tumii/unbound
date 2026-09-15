#pragma once

#include <cstddef>
#include <cstdint>

// PLAN-grapple-physics: the grapple cord's attachment kind. Dependency-free data leaf (no core/no
// world includes) so state.hpp can name it without pulling in anything beyond itself, per
// GUIDELINES's "separate data from algorithm" rule -- the pull/detach algorithm lives in
// grapple_step.hpp (:sim) instead.
namespace unbound {

/// \brief What a grapple cord is attached to -- see `PlayerState::grapple_target`. `k_none`: no
///   cord. `k_world`: a fixed point on a map structure or deployable (immovable, infinite mass).
///   `k_agent`: another agent's capsule centre (`grapple_target_id` = its `agent_id`). `k_flag`:
///   a `k_dropped`/`k_flying` flag's pole midpoint (`grapple_target_id` = index into
///   `WorldState::flags`).
enum class GrappleTargetKind : std::uint8_t { k_none, k_world, k_agent, k_flag };

/// \brief Number of `GrappleTargetKind` values -- the wire-decode range check rejects any raw
///   byte at/past this.
inline constexpr std::size_t k_grapple_target_kind_count = 4;

/// \brief How a `grappleCast` ended (PLAN-grapple-rope): `k_attached` -- a structure, deployable,
///   agent or flag, exactly as `GrappleTargetKind` describes. `k_ground` -- terrain or a region
///   wall stopped the cast first (`clearanceAlong`); the anchor is the ground hit point,
///   `GrappleHit::kind` stays `k_none`. `k_miss` -- nothing at all within range; the anchor is the
///   range end, `kind` stays `k_none`.
enum class GrappleCastOutcome : std::uint8_t { k_attached, k_ground, k_miss };

/// \brief The post-cast presentation a `PlayerState` carries while `grapple_target == k_none` and
///   `grapple_remaining_ns > 0` (PLAN-grapple-rope): `k_none` -- attached, or the timer already
///   expired. `k_flying_off` -- a `k_miss` cast; the whole cord flies off along the cast direction
///   and fades out. `k_retracting` -- a `k_ground` cast; the hook end runs back to the hand.
enum class GrappleMissKind : std::uint8_t { k_none, k_flying_off, k_retracting };

/// \brief Number of `GrappleMissKind` values -- the wire-decode range check rejects any raw byte
///   at/past this.
inline constexpr std::size_t k_grapple_miss_kind_count = 3;

/// \brief Maximum number of solids a live tether may bend around before the cord is cut
///   (PLAN-grapple-rope draft: "max two, break at third point"). See
///   `physics/grapple_step.hpp`'s `updateGrappleBends`.
inline constexpr std::uint8_t k_grapple_max_bends = 2;

}  // namespace unbound
