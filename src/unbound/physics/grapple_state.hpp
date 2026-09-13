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

}  // namespace unbound
