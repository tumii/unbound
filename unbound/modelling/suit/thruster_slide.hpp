/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"

// How far a main or shoulder orb slides before it fires along a jet of its field, and between
// jets: the firing position moves clear of the stowed guns, the pelvis, the shoulder joint and
// the cluster's own orbs.
// Presentation only (never read by the simulation). Pure.
namespace unbound {
inline namespace modelling {

/// \brief One non-zero slide: the orb of `role` on `suit` firing along jet `jet` (right-twin
///   frame `(out, forward, up)`) slides `distance_mm` (measured: the least whole millimetre at
///   which its exhaust column clears the body, legs excepted on a main's down-forward jets, the
///   glutes, the shoulder joint, the stows, the arm sockets, the other orbs and their trunks,
///   with the whole cluster slid for the same world exhaust).
struct JetSlide {
    suit::SuitType suit;
    ThrusterRole role;
    JetDirection jet;
    I32 distance_mm;
};

/// \brief Every non-zero slide, by suit, role, then jet index: the mains' rows and the shoulders'
///   forward-down rows. A (suit, role, jet) without a row slides 0. Every row's jet is one its role
///   allows on its suit (bit clear in `thrusterForbiddenMask(suit, role)`,
///   modelling/suit/thruster_field.hpp), so no entry of `k_main_field_exceptions` has a row.
inline constexpr std::array<JetSlide, 31> k_jet_slides{{
    {suit::SuitType::k_light, ThrusterRole::k_main_lower, {-1, -1, 1}, 68},
    {suit::SuitType::k_light, ThrusterRole::k_main_lower, {-1, 1, -1}, 85},
    {suit::SuitType::k_light, ThrusterRole::k_main_lower, {0, -1, 1}, 51},
    {suit::SuitType::k_light, ThrusterRole::k_main_lower, {1, -1, 1}, 51},
    {suit::SuitType::k_light, ThrusterRole::k_shoulder, {0, 1, -1}, 1},
    {suit::SuitType::k_medium, ThrusterRole::k_main_lower, {-1, -1, 1}, 42},
    {suit::SuitType::k_medium, ThrusterRole::k_main_lower, {0, -1, 1}, 23},
    {suit::SuitType::k_medium, ThrusterRole::k_main_lower, {1, -1, 1}, 63},
    {suit::SuitType::k_medium, ThrusterRole::k_main_upper, {-1, -1, -1}, 11},
    {suit::SuitType::k_medium, ThrusterRole::k_main_upper, {-1, -1, 1}, 103},
    {suit::SuitType::k_medium, ThrusterRole::k_main_upper, {-1, 0, -1}, 67},
    {suit::SuitType::k_medium, ThrusterRole::k_main_upper, {0, -1, 1}, 100},
    {suit::SuitType::k_medium, ThrusterRole::k_main_upper, {0, 1, -1}, 15},
    {suit::SuitType::k_medium, ThrusterRole::k_main_upper, {1, -1, 1}, 77},
    {suit::SuitType::k_medium, ThrusterRole::k_shoulder, {0, 1, -1}, 28},
    {suit::SuitType::k_heavy, ThrusterRole::k_main_lower, {-1, -1, 1}, 45},
    {suit::SuitType::k_heavy, ThrusterRole::k_main_lower, {0, -1, 1}, 98},
    {suit::SuitType::k_heavy, ThrusterRole::k_main_lower, {1, -1, 1}, 90},
    {suit::SuitType::k_heavy, ThrusterRole::k_main_lower, {1, 0, 0}, 66},
    {suit::SuitType::k_heavy, ThrusterRole::k_main_upper, {-1, -1, -1}, 13},
    {suit::SuitType::k_heavy, ThrusterRole::k_main_upper, {-1, -1, 0}, 61},
    {suit::SuitType::k_heavy, ThrusterRole::k_main_upper, {-1, -1, 1}, 127},
    {suit::SuitType::k_heavy, ThrusterRole::k_main_upper, {-1, 0, -1}, 77},
    {suit::SuitType::k_heavy, ThrusterRole::k_main_upper, {-1, 1, -1}, 17},
    {suit::SuitType::k_heavy, ThrusterRole::k_main_upper, {0, -1, 1}, 6},
    {suit::SuitType::k_heavy, ThrusterRole::k_main_lower_outer, {-1, -1, 1}, 109},
    {suit::SuitType::k_heavy, ThrusterRole::k_main_lower_outer, {0, -1, 1}, 42},
    {suit::SuitType::k_heavy, ThrusterRole::k_main_lower_outer, {1, -1, 1}, 14},
    {suit::SuitType::k_heavy, ThrusterRole::k_main_rear, {0, -1, 1}, 10},
    {suit::SuitType::k_heavy, ThrusterRole::k_main_rear, {1, 1, -1}, 37},
    {suit::SuitType::k_heavy, ThrusterRole::k_shoulder, {0, 1, -1}, 5},
}};

/// \brief Where a main role's trunk leaves the ridge at rest: the right twin's root (body frame,
///   mm), the point a slide along the trunk points away from. Equal to the `point` of the right
///   twin's `render::thrusterRoots(suit)` entry (asserted there).
struct TrunkSlideAnchor {
    suit::SuitType suit;
    ThrusterRole role;
    FrameOffsetMm root;
};

/// \brief The anchor of every main role of every suit, by suit then role.
inline constexpr std::array<TrunkSlideAnchor, 7> k_trunk_slide_anchors{{
    {suit::SuitType::k_light, ThrusterRole::k_main_lower, {27 * mm, -107 * mm, 1005 * mm}},
    {suit::SuitType::k_medium, ThrusterRole::k_main_lower, {27 * mm, -129 * mm, 1122 * mm}},
    {suit::SuitType::k_medium, ThrusterRole::k_main_upper, {60 * mm, -130 * mm, 1119 * mm}},
    {suit::SuitType::k_heavy, ThrusterRole::k_main_lower, {27 * mm, -137 * mm, 1188 * mm}},
    {suit::SuitType::k_heavy, ThrusterRole::k_main_upper, {60 * mm, -186 * mm, 1202 * mm}},
    {suit::SuitType::k_heavy, ThrusterRole::k_main_lower_outer, {60 * mm, -138 * mm, 1185 * mm}},
    {suit::SuitType::k_heavy, ThrusterRole::k_main_rear, {27 * mm, -185 * mm, 1205 * mm}},
}};

/// \brief The slide (mm, the orb's bone axes `(right, forward, up)`) of an orb of `role` on
///   `side` of `suit` firing along jet `k`.
/// \pre `suit` valid; `k < k_jet_direction_count`.
/// \detail With `g = k_jet_directions[k]`, `d` the `distance_mm` of the row of
///   `k_jet_slides` with this `suit`, `role` and `jet == g` (0 when there is none), and `σ =
///   -1` on `k_left`, else `+1`:
///   - `d == 0`: `(0, 0, 0)`;
///   - `g.forward == 1 && g.up == -1` (down-forward): `(σ d, 0, 0)`, straight out;
///   - otherwise: `d u` with `u = unit(c - a)`, `c` the centre of the orb of `role` on `side`
///     (`suitThrusters(suit)`), `a` the anchor of `role` (`k_trunk_slide_anchors`) with `right`
///     multiplied by `σ`: back along its trunk.
///   So the left twin's slide is the right twin's with `right` negated; `|slide| == d`; every
///   role without a row (`k_waist`, the heel roles) slides 0 at every jet, and `k_shoulder` slides
///   only along its down-forward jet. Every row that is not down-forward is a main role's and has
///   an anchor (a down-forward row reads none).
[[nodiscard]] inline Vec3<double> thrusterJetSlideMm(suit::SuitType suit, ThrusterRole role,
                                                     ThrusterSide side, std::size_t k) {
    JetDirection const g = k_jet_directions[k];
    I32 d = 0;
    for (JetSlide const& row : k_jet_slides) {
        if (row.suit == suit && row.role == role && row.jet == g) d = row.distance_mm;
    }
    if (d == 0) return {0.0, 0.0, 0.0};
    double const sigma = side == ThrusterSide::k_left ? -1.0 : 1.0;
    double const dist = static_cast<double>(d);
    if (g.forward == 1 && g.up == -1) return {sigma * dist, 0.0, 0.0};
    FrameOffsetMm center{};
    for (ThrusterGeometry const& orb : suitThrusters(suit)) {
        if (orb.role == role && orb.side == side) center = orb.center;
    }
    FrameOffsetMm root{};
    for (TrunkSlideAnchor const& anchor : k_trunk_slide_anchors) {
        if (anchor.suit == suit && anchor.role == role) root = anchor.root;
    }
    double const dx = static_cast<double>(center.right.numerical_value_in(mm)) -
                      (sigma * static_cast<double>(root.right.numerical_value_in(mm)));
    double const dy = static_cast<double>(center.forward.numerical_value_in(mm)) -
                      static_cast<double>(root.forward.numerical_value_in(mm));
    double const dz = static_cast<double>(center.up.numerical_value_in(mm)) -
                      static_cast<double>(root.up.numerical_value_in(mm));
    double const len = std::sqrt((dx * dx) + (dy * dy) + (dz * dz));
    return {dist * dx / len, dist * dy / len, dist * dz / len};
}

/// \brief A shoulder orb's outward pass slide between level forward and its forward-down jet, by
///   suit (`shoulderPassSlideMm`): the least slide at which its exhaust column clears its own
///   shoulder joint, the pack and the other orbs at rest, rounded up to a profile.
struct ShoulderPassSlide {
    suit::SuitType suit;
    double rise_from_deg;  ///< tilt below forward (degrees) up to which the pass is 0
    double full_from_deg;  ///< tilt from which the pass is `peak_mm`; > rise_from_deg
    I32 peak_mm;           ///< the pass on the plateau, mm, > 0
};

/// \brief One row per suit, light, medium, heavy.
inline constexpr std::array<ShoulderPassSlide, 3> k_shoulder_pass_slides{{
    {suit::SuitType::k_light, 10.0, 16.0, 24},
    {suit::SuitType::k_medium, 5.0, 12.0, 56},
    {suit::SuitType::k_heavy, 10.0, 16.0, 37},
}};

/// \brief Tilt (degrees) up to which the pass holds `peak_mm`; from here it falls linearly to the
///   suit's forward-down row distance at 45 degrees.
inline constexpr double k_shoulder_pass_fall_from_deg = 41.0;

/// \brief Outward share `|e.x| / |e|` up to which the pass is not faded.
inline constexpr double k_shoulder_pass_fade_from_share = 0.02;

/// \brief Outward share `|e.x| / |e|` from which the pass is 0.
inline constexpr double k_shoulder_pass_fade_to_share = 0.3;

/// \brief The outward pass slide (mm, >= 0) of a shoulder orb of `suit` firing along `e`, in the
///   right twin's bone axes `(right, forward, up)`, any length.
/// \pre `suit` valid; `e` finite and non-zero (zero `e` is undefined).
/// \detail With `t = atan2(-e.z, e.y)` in degrees, `u = |e.x| / |e|`, the suit's row of
///   `k_shoulder_pass_slides` (`a = rise_from_deg`, `b = full_from_deg`, `p = peak_mm`), `R` the
///   `distance_mm` of the suit's `k_jet_slides` row for `k_shoulder` at jet `(0, 1, -1)` and
///   `f = k_shoulder_pass_fall_from_deg`:
///   - 0 when `e.y <= 0` or `e.z >= 0`;
///   - otherwise `F(u) * P(t)` with
///     `F(u) = clamp((k_shoulder_pass_fade_to_share - u) /
///             (k_shoulder_pass_fade_to_share - k_shoulder_pass_fade_from_share), 0, 1)` and
///     `P(t) = p * clamp((t - a) / (b - a), 0, 1)` for `t <= f`,
///     `p + (R - p) * (t - f) / (45 - f)` for `f < t <= 45`,
///     `R * e.y / (-e.z)` for `t > 45`.
///   Consequences: 0 for `t <= a`; `p` for `b <= t <= f` and `u <= 0.02`; `R` at `t == 45`,
///   `u <= 0.02`; 0 for `u >= 0.3`; even in `e.x`; scale-invariant; continuous in `e` (at
///   `t == 45` both pieces give `F(u) * R`; toward straight down and toward forward it tends to 0);
///   non-decreasing in `t` on `[a, b]` and non-increasing in `u` at fixed `t`. Pure.
[[nodiscard]] inline double shoulderPassSlideMm(suit::SuitType suit, Vec3<double> const& e) {
    if (e.y <= 0.0 || e.z >= 0.0) return 0.0;
    ShoulderPassSlide row{};
    for (ShoulderPassSlide const& r : k_shoulder_pass_slides) {
        if (r.suit == suit) row = r;
    }
    double row_dist = 0.0;
    for (JetSlide const& jet : k_jet_slides) {
        if (jet.suit == suit && jet.role == ThrusterRole::k_shoulder &&
            jet.jet == JetDirection{0, 1, -1}) {
            row_dist = static_cast<double>(jet.distance_mm);
        }
    }
    double const len = std::sqrt((e.x * e.x) + (e.y * e.y) + (e.z * e.z));
    double const u = std::abs(e.x) / len;
    double const fade =
        std::clamp((k_shoulder_pass_fade_to_share - u) /
                       (k_shoulder_pass_fade_to_share - k_shoulder_pass_fade_from_share),
                   0.0, 1.0);
    double const t = std::atan2(-e.z, e.y) * 180.0 / std::numbers::pi;
    double const peak = static_cast<double>(row.peak_mm);
    double profile = 0.0;
    if (t <= k_shoulder_pass_fall_from_deg) {
        profile =
            peak *
            std::clamp((t - row.rise_from_deg) / (row.full_from_deg - row.rise_from_deg), 0.0, 1.0);
    } else if (t <= 45.0) {
        profile = peak + ((row_dist - peak) * (t - k_shoulder_pass_fall_from_deg) /
                          (45.0 - k_shoulder_pass_fall_from_deg));
    } else {
        profile = row_dist * e.y / (-e.z);
    }
    return fade * profile;
}

/// \brief The slide (mm, bone axes) of an orb of `role` on `side` of `suit` firing along `e`
///   (bone axes, any length).
/// \pre `suit` valid; `e` non-zero (a zero `e` is undefined).
/// \detail With `σ` as above, `e' = (σ e.x, e.y, e.z)`, `m = max(|e'.x|, |e'.y|, |e'.z|)`, `q =
///   e' / m`, the weight of lattice value `n` in {-1, 0, 1} on an axis with coordinate `q_a`
///   `w(q_a, n) = 1 - |q_a|` for `n == 0`, `|q_a|` for `n == sign(q_a)`, 0 otherwise; and
///   `S(g)` the right-side `thrusterJetSlideMm(suit, role, k_right, k)` of jet `g`: the result
///   is `R = Σ over the 26 jets g of w(q.x, g.out) w(q.y, g.forward) w(q.z, g.up) S(g)` with
///   `R.x` multiplied by `σ`. Consequences:
///   - at every positive multiple of jet `k`'s direction `(σ g.out, g.forward, g.up)` it equals
///     `thrusterJetSlideMm(suit, role, side, k)`;
///   - scale-invariant, continuous in `e`;
///   - mirror rule: `k_left` with `e` equals `k_right` with `e.x` negated, result `x` negated;
///   - the weights are non-negative and sum to 1, so the result is a convex combination of at
///     most four jet slides of one cube face; midway between two jets on a face edge (`q` with
///     one coordinate `±1/2` between them) it is their mean;
///   - zero for every role without a row.
///   For `role == k_shoulder`, `R.x` (right-twin frame, before the `σ` multiplication) is then
///   replaced by `max(R.x, shoulderPassSlideMm(suit, (σ e.x, e.y, e.z)))`. Consequences for it:
///   - the result is `(σ s, 0, 0)` with `s >= 0`, and `s >=` both the lattice value and the pass;
///     its length never exceeds `max(longest jet slide of the role, peak_mm of the suit)`;
///   - for every other role the result is the lattice value, so it never exceeds that role's
///     longest jet slide;
///   - a shoulder's slide is non-zero exactly when
///     `e.y > 0 && e.z < 0 && |e.x| < max(|e.y|, |e.z|)`.
///   Pure.
[[nodiscard]] inline Vec3<double> thrusterSlideMm(suit::SuitType suit, ThrusterRole role,
                                                  ThrusterSide side, Vec3<double> const& e) {
    double const sigma = side == ThrusterSide::k_left ? -1.0 : 1.0;
    double const ex = sigma * e.x;
    double const m = std::max({std::abs(ex), std::abs(e.y), std::abs(e.z)});
    std::array<double, 3> const q{ex / m, e.y / m, e.z / m};
    auto const weight = [](double qa, I8 n) {
        if (n == 0) return 1.0 - std::abs(qa);
        if (qa != 0.0 && (n > 0) == (qa > 0.0)) return std::abs(qa);
        return 0.0;
    };
    Vec3<double> result{0.0, 0.0, 0.0};
    for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
        JetDirection const g = k_jet_directions[k];
        double const w = weight(q[0], g.out) * weight(q[1], g.forward) * weight(q[2], g.up);
        if (w == 0.0) continue;
        Vec3<double> const s = thrusterJetSlideMm(suit, role, ThrusterSide::k_right, k);
        result.x += w * s.x;
        result.y += w * s.y;
        result.z += w * s.z;
    }
    if (role == ThrusterRole::k_shoulder) {
        result.x = std::max(result.x, shoulderPassSlideMm(suit, {ex, e.y, e.z}));
    }
    result.x *= sigma;
    return result;
}

}  // namespace modelling
}  // namespace unbound
