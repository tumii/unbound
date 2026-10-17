#pragma once

#include <optional>

#include "src/unbound/core/types.hpp"

// The rules a session runs under, as pure data.
namespace unbound {

/// \brief How a session constrains an agent's horizontal movement -- pure data, per GUIDELINES
///   "separate data from algorithm": the movement math that consumes this lives in
///   physics_world.cpp (step()), never here, so neutral code can name the mode without pulling in
///   the integrator.
/// \detail Two modes: CLAMPED (`plane` present -- the 2D / side view): the agent is hard-clamped to
///   a fixed vertical plane (the slice). "Left/right" runs along `plane.direction`, skiing is
///   slice-directional, and position + horizontal velocity are projected back onto the line every
///   tick. move_forward/move_back and the input's view_yaw are ignored (the heading IS the slice
///   direction). The slice line wins over the play area: step() confines the body to the play
///   area only where the line crosses it, so a caller must choose a line that crosses the play
///   area (see step()'s play-area paragraph). UNCLAMPED (`plane` absent -- free heading): the plane
///   clamp is dropped. Horizontal accel follows the agent input's quantized view_yaw (W/S along the
///   heading, A/D strafing perpendicular to it); momentum stays world-space (turning re-aims
///   thrust, it does not rotate velocity). Ski is omnidirectional. Selected by the client's view
///   toggles in local play, and by the server-announced session clamp in networked play. The
///   default is CLAMPED to the origin/+x slice, matching Slice{}'s own default, so a
///   default-constructed constraint keeps the established clamped behavior. Implicitly
///   constructible from a Slice ("clamped to this plane") so call sites that pass a slice keep
///   compiling unchanged.
/// \todo ISSUE 26-09-30-08 Slice and circle clamp edge cases
struct MovementConstraint {
    // Present => clamped to this plane; absent => unclamped / free heading.
    std::optional<Slice> plane = Slice{};

    constexpr MovementConstraint() = default;
    // NOLINTNEXTLINE(google-explicit-constructor) -- deliberate: "clamped to
    // this plane" reads naturally at call sites, and keeps existing
    // step(..., slice) callers source-compatible.
    constexpr MovementConstraint(Slice const& clamp_plane) : plane(clamp_plane) {}
    // NOLINTNEXTLINE(google-explicit-constructor) -- freeHeading() spelled as
    // MovementConstraint{std::nullopt}.
    constexpr MovementConstraint(std::nullopt_t) : plane(std::nullopt) {}

    [[nodiscard]] constexpr bool clamped() const noexcept { return plane.has_value(); }
    /// \brief The plane the agent is confined to.
    /// \pre `clamped()`.
    [[nodiscard]] constexpr Slice const& slice() const { return *plane; }
};

/// \brief Readable factory for a session clamped to `plane` (the implicit Slice ctor covers the
///   rest).
[[nodiscard]] constexpr MovementConstraint clampedTo(Slice const& plane) {
    return MovementConstraint{plane};
}

/// \brief Readable factory for an unclamped (free-heading) session.
[[nodiscard]] constexpr MovementConstraint freeHeading() {
    return MovementConstraint{std::nullopt};
}

}  // namespace unbound
