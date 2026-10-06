#pragma once

#include <array>
#include <cstddef>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/thruster.hpp"

// Data leaf: the 26 jet directions of the movement CSV ("'direction' is the linear combination of
// x,y and z-axis, meaning you can jet/dash in 26 different directions") and, per thruster role,
// which of them the draft forbids (PLAN-thruster-orbs Design §Forbidden grid directions). The
// firing rule over them is animation/thruster_firing.hpp.
namespace unbound {
inline namespace modelling {

/// \brief One of the 26 jet directions (movement CSV): integer components in a pod's frame,
///   `out` away from the body's mid-plane, `forward`, `up`; each in {-1, 0, 1}, not all zero.
struct JetDirection {
    I8 out;
    I8 forward;
    I8 up;
    constexpr bool operator==(JetDirection const&) const = default;
};

/// \brief How many jet directions there are: every non-zero triple of {-1, 0, 1}.
inline constexpr std::size_t k_jet_direction_count = 26;

/// \brief The 26 jet directions in lexicographic order of `(out, forward, up)` from (-1,-1,-1)
///   to (1,1,1), skipping (0,0,0): index `9(o+1) + 3(f+1) + (u+1)`, minus 1 above 13.
inline constexpr std::array<JetDirection, k_jet_direction_count> k_jet_directions = [] {
    std::array<JetDirection, k_jet_direction_count> directions{};
    std::size_t next = 0;
    for (I8 out = -1; out <= 1; ++out) {
        for (I8 forward = -1; forward <= 1; ++forward) {
            for (I8 up = -1; up <= 1; ++up) {
                if (out == 0 && forward == 0 && up == 0) continue;
                directions[next++] = JetDirection{.out = out, .forward = forward, .up = up};
            }
        }
    }
    return directions;
}();

/// \brief Bit `k` set iff `k_jet_directions[k] = (o, f, u)` is forbidden for `role`: all mains
///   `u == 1 || f == 1 || (o,f,u) == (-1,0,0)`; `k_shoulder` `(o,f,u) == (-1,0,0) || (f == 1 &&
///   (u == -1 || o == -1))` or the inward family `(o,f,u)` in {(-1,0,-1), (-1,-1,-1), (-1,-1,0),
///   (-1,0,1)} (developer 2026-10-06, PLAN-compact-pods: the shoulder strut runs down and inward,
///   so the shoulder never fires along it); `k_hip` `(o,f,u) == (-1,0,0) || (f == 1 && (u != 0 || o
///   == -1))`; `k_ankle_outer` `u == 1 || (o,f,u) == (-1,0,0) || (f == 1 && o == -1)`;
///   `k_ankle_inner` `u == 1 || f == 1 || (f == 0 && u == 0)`. Bits 26..31 are zero. Pure.
[[nodiscard]] constexpr U32 thrusterForbiddenMask(ThrusterRole role) {
    auto const forbidden = [role](JetDirection d) {
        bool const opposite_side = d.out == -1 && d.forward == 0 && d.up == 0;
        switch (role) {
            case ThrusterRole::k_main_lower:
            case ThrusterRole::k_main_upper:
            case ThrusterRole::k_main_lower_outer:
            case ThrusterRole::k_main_upper_outer:
                return d.up == 1 || d.forward == 1 || opposite_side;
            case ThrusterRole::k_shoulder:
                return opposite_side || (d.forward == 1 && (d.up == -1 || d.out == -1)) ||
                       (d.out == -1 &&
                        ((d.forward == 0 && d.up != 0) || (d.forward == -1 && d.up != 1)));
            case ThrusterRole::k_hip:
                return opposite_side || (d.forward == 1 && (d.up != 0 || d.out == -1));
            case ThrusterRole::k_ankle_outer:
                return d.up == 1 || opposite_side || (d.forward == 1 && d.out == -1);
            case ThrusterRole::k_ankle_inner:
                return d.up == 1 || d.forward == 1 || (d.forward == 0 && d.up == 0);
        }
        return false;
    };
    U32 mask = 0;
    for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
        if (forbidden(k_jet_directions[k])) mask |= U32{1} << k;
    }
    return mask;
}

/// \brief A wanted exhaust within this angle of a forbidden jet direction is forbidden (planner):
///   below the 35.26° minimum angle between two distinct jet directions, so no allowed jet
///   direction lies inside any forbidden cone. It is above half that angle, so two cones may
///   overlap and a direction between an allowed and a forbidden jet direction may be forbidden
///   though nearer the allowed one.
inline constexpr DegreeI32 k_thruster_forbidden_cone = 20 * deg;

}  // namespace modelling
}  // namespace unbound
