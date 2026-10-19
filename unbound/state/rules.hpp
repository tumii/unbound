#pragma once

#include <optional>

#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/flag.hpp"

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
    /// Present: clamped to this plane; absent: unclamped (free heading).
    std::optional<Slice> plane = Slice{};

    /// \brief Clamped to the origin/+x slice, `Slice{}`'s own default.
    constexpr MovementConstraint() = default;
    /// \brief Clamped to `clamp_plane`; implicit so a call site that passes a slice reads as
    ///   "clamped to this plane".
    // NOLINTNEXTLINE(google-explicit-constructor)
    constexpr MovementConstraint(Slice const& clamp_plane) : plane(clamp_plane) {}
    /// \brief Unclamped (free heading); implicit so `freeHeading()` is
    ///   `MovementConstraint{std::nullopt}`.
    // NOLINTNEXTLINE(google-explicit-constructor)
    constexpr MovementConstraint(std::nullopt_t) : plane(std::nullopt) {}

    /// \brief Whether a plane is present (the agent is clamped to it).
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

/// \brief The rules a session runs under, fixed for the session or changed only by a server action
///   between steps.
/// \detail `slice`: the one world-level playable slice shared by every agent; the single source of
///   truth for the clamped plane (stepWorld rebinds the threaded constraint to it each tick).
///   Rides every snapshot. `constraint`: the session movement mode (see MovementConstraint); only
///   its clamped/unclamped choice is consulted (a stored plane is ignored). The default is CLAMPED.
///   Not serialized: a deserialized snapshot defaults to clamped; the session's real mode travels
///   via the k_session_info announcement, and GameClient re-applies its sticky override after
///   every applySnapshot. `friendly_fire`: whether a teammate's damage lands; not serialized, the
///   server announces it via k_sim_rules and GameClient re-applies it after every applySnapshot
///   (setMatchOverride); false by default. `shockwave_damage_percent`: the share (0..100) of
///   `bluntHitpoints` a shockwave push also deals (physics/shockwave.hpp); not serialized,
///   announced via k_sim_rules and re-applied by GameClient after every applySnapshot, like
///   `friendly_fire`; 0 (push only) by default. `flag_return_ns`: how long an unheld flag (flying
///   or dropped) waits before it returns home on its own -- `ModeRules::flag_return_s` via
///   `GameServer::setModeRules`, default `k_flag_return_default_ns` (60s); a duration, never a
///   timestamp; rides every snapshot.
struct SessionRules {
    Slice slice;
    MovementConstraint constraint;
    bool friendly_fire = false;
    NanosecondI64 flag_return_ns = k_flag_return_default_ns;
    std::uint8_t shockwave_damage_percent = 0;
};

}  // namespace unbound
