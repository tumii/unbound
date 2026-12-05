/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/thruster.hpp"

// The 26 jet directions of the movement CSV ("'direction' is the linear combination of
// x,y and z-axis, meaning you can jet/dash in 26 different directions") and, per suit and thruster
// role, which of them lie outside the role's field of fire (the main roles' few exceptions are
// per suit). Constexpr. The firing rule over them is animation/thruster_firing.hpp.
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

/// \brief One main (suit, role, jet) pair outside the field even though the main rule allows it;
///   `jet` in the right-twin frame `(out, forward, up)`.
struct MainFieldException {
    suit::SuitType suit;
    ThrusterRole role;
    JetDirection jet;
};

/// \brief The three main (suit, role, jet) pairs outside the field even though the main rule
///   allows them (developer decision: measured slides of 107 to 202 mm against the hip joint and
///   the cluster's outer lower orb): medium `k_main_upper` (-1, 1, -1), heavy `k_main_rear`
///   (-1, 1, -1) and (0, 1, -1), jets in the right-twin frame `(out, forward, up)`. No entry has a
///   slide row in `k_jet_slides` (modelling/suit/thruster_slide.hpp), whose rows are all
///   allowed jets.
inline constexpr std::array<MainFieldException, 3> k_main_field_exceptions{{
    {suit::SuitType::k_medium, ThrusterRole::k_main_upper, {-1, 1, -1}},
    {suit::SuitType::k_heavy, ThrusterRole::k_main_rear, {-1, 1, -1}},
    {suit::SuitType::k_heavy, ThrusterRole::k_main_rear, {0, 1, -1}},
}};

/// \brief Bit `k` set iff `k_jet_directions[k] = (o, f, u)` is outside the field of fire of `role`
///   on `suit`.
///   - The main roles (`isMainThruster`: `k_main_lower`, `k_main_upper`, `k_main_lower_outer`,
///     `k_main_rear`): `!(u == -1 || f == -1 || (o == 1 && f == 0 && u == 0))`, or (`suit`,
///     `role`, `(o, f, u)`) in `k_main_field_exceptions`. So 16 allowed: every downward
///     direction, every backward one and straight out; 15 for the medium's `k_main_upper`, 14 for
///     the heavy's `k_main_rear`.
///   - `k_shoulder`: `o == -1 && f != -1` (20 allowed: every direction without an inward part,
///     and inward-back `(-1, -1, u)`).
///   - `k_waist`: `!(o == 1 || (o >= 0 && (f == -1 || u == -1)) || (o, f, u) == (0, 1, 0))` (15
///     allowed: every outward direction, the backward and the downward ones without an inward
///     part, and straight forward).
///   - `k_heel_outer`: `f >= 0 && u >= 0 && o <= 0` (19 allowed: every direction with a backward,
///     downward or outward part).
///   - `k_heel_inner`: `f >= 0 && u >= 0` (15 allowed: every direction with a downward or
///     backward part).
///   Only the main roles depend on `suit`. Bits 26..31 are zero. Pure, constexpr.
/// \pre `suit` valid. For a role outside `thrusterRoles(suit)` the result is the role's rule.
[[nodiscard]] constexpr U32 thrusterForbiddenMask(suit::SuitType suit, ThrusterRole role) {
    auto const forbidden = [suit, role](JetDirection d) {
        switch (role) {
            case ThrusterRole::k_main_lower:
            case ThrusterRole::k_main_lower_outer:
            case ThrusterRole::k_main_rear:
            case ThrusterRole::k_main_upper:
                return !(d.up == -1 || d.forward == -1 ||
                         (d.out == 1 && d.forward == 0 && d.up == 0)) ||
                       std::ranges::any_of(
                           k_main_field_exceptions, [&](MainFieldException const& e) {
                               return e.suit == suit && e.role == role && e.jet == d;
                           });
            case ThrusterRole::k_shoulder:
                return d.out == -1 && d.forward != -1;
            case ThrusterRole::k_waist:
                return !(d.out == 1 || (d.out >= 0 && (d.forward == -1 || d.up == -1)) ||
                         (d.out == 0 && d.forward == 1 && d.up == 0));
            case ThrusterRole::k_heel_outer:
                return d.forward >= 0 && d.up >= 0 && d.out <= 0;
            case ThrusterRole::k_heel_inner:
                return d.forward >= 0 && d.up >= 0;
        }
        return false;
    };
    U32 mask = 0;
    for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
        if (forbidden(k_jet_directions[k])) mask |= U32{1} << k;
    }
    return mask;
}

/// \brief A wanted exhaust within this angle of a forbidden jet direction is forbidden:
///   below the 35.26° minimum angle between two distinct jet directions, so no allowed jet
///   direction lies inside any forbidden cone. It is above half that angle, so two cones may
///   overlap and a direction between an allowed and a forbidden jet direction may be forbidden
///   though nearer the allowed one.
inline constexpr DegreeI32 k_thruster_forbidden_cone = 20 * deg;

/// \brief A heel orb fires only within this angle of its main-direction hull; its boot is carved
///   5° wider (render/boot_form.hpp `k_heel_carve_cone_deg`). Above 54.74°, the largest angle of an
///   allowed heel jet direction from its hull, so every allowed jet stays allowed.
inline constexpr DegreeI32 k_heel_fire_cone = 55 * deg;

/// \brief The point of heel role `role`'s main-direction hull nearest `w`, in a pod's `(out,
///   forward, up)` axes: `(o, min(w.y, 0), min(w.z, 0))` with `o = max(w.x, 0)` for
///   `k_heel_outer` (hull: the octant of out, back and down) and `o = 0` for `k_heel_inner`
///   (hull: the quarter plane of back and down).
/// \detail Both hulls are convex cones and this is the Euclidean projection onto them, so `w - P`
///   is orthogonal to `P`, `|P| <= |w|`, and the angle from `w` to the hull is `acos(|P| / |w|)`
///   (90° when `P = 0`). Scale-equivariant: `heelHullNearest(role, s w) = s heelHullNearest(role,
///   w)` for `s > 0`. Pure.
/// \pre `role` is `k_heel_outer` or `k_heel_inner`.
[[nodiscard]] constexpr Vec3<double> heelHullNearest(ThrusterRole role, Vec3<double> const& w) {
    double const out = role == ThrusterRole::k_heel_outer ? std::max(w.x, 0.0) : 0.0;
    return Vec3<double>{out, std::min(w.y, 0.0), std::min(w.z, 0.0)};
}

}  // namespace modelling
}  // namespace unbound
