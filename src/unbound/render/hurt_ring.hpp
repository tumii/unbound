/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>

#include "unbound/common/units.hpp"

// The HUD rings around the crosshair: an overcharge ring glowing just inside a shared border while
// the agent is overcharged, and a hurt ring flashing just outside it on every damage tick, brighter
// and reaching further out toward the bearing the damage came from. Pure geometry/timing/alpha leaf
// -- deps //unbound/common only, no ImGui -- so the numbers behind both cues are unit-testable
// without a GPU; render/hud.cpp does the actual ImGui draw on top of these.
namespace unbound::render {

/// The ring's alpha multiplier outside the direction arc (and, via hurtArcWeight, at its feathered
/// edge) -- keeps the plain ring visible without competing with the bright arc.
inline constexpr double k_hurt_ring_base_alpha_scale = 0.2;

/// Half-width, radians, of the direction arc's full-brightness span each side of its centre.
inline constexpr double k_hurt_arc_half_width_rad = std::numbers::pi / 6.0;

/// Radians beyond `k_hurt_arc_half_width_rad`, each side, over which the arc's alpha tapers
/// linearly down to `k_hurt_ring_base_alpha_scale`.
inline constexpr double k_hurt_arc_feather_rad = std::numbers::pi / 12.0;

/// How long a damage tick's ring stays lit, counting down from `k_hurt_ring_peak_alpha` to 0 --
/// shorter than the attacker-side hit marker's 500 ms (hud_overlay_tuning.hpp's
/// k_hitmarker_duration_ns). See `hurtRingAlpha`'s own `\detail` for why the ring reaching 0
/// within this span is not by itself enough to make sustained fire pulse rather than plateau --
/// the fade's SHAPE (quadratic, not linear) is what actually does that.
inline constexpr NanosecondI64 k_hurt_ring_duration_ns = 400'000'000 * ns;

/// The ring's alpha the instant a damage tick lands (age 0), before hurtArcWeight's own
/// direction-dependent scaling.
inline constexpr float k_hurt_ring_peak_alpha = 0.6f;

/// The hurt ring's inner radius as a fraction of the viewport height: an input of `ringLayout`
/// only, which derives the border and the ring width from it; drawing code reads `ringLayout`.
inline constexpr float k_hurt_ring_inner_fraction = 1.0f / 6.0f;

/// The hurt ring's outer radius as a fraction of the viewport height: an input of `ringLayout`
/// only (see `k_hurt_ring_inner_fraction`).
inline constexpr float k_hurt_ring_outer_fraction = 1.0f / 4.0f;

/// \todo ISSUE 26-12-14-15 Bullet and shuriken hits that do not kill show no impact effect
/// \brief The hurt ring's overall alpha at tick `now` for an agent last damaged at `last_damage`
///   (callers pass `vitals.last_damage`) that is `alive` (callers pass `vitals.armor > 0`): 0 when
///   `last_damage` is nullopt, when `!alive`, or when `now - *last_damage >=
///   k_hurt_ring_duration_ns`; otherwise `k_hurt_ring_peak_alpha * (1 - t)^2`, `t = age /
///   k_hurt_ring_duration_ns` (peak at age 0, strictly decreasing in age, 0 at t == 1). A
///   `last_damage` later than `now` counts as age 0.
/// \detail The quadratic (not linear) ease-out is deliberate: sustained fire re-touches
///   `last_damage` every hit, and a linear fade sat above 90% of peak for the whole span between
///   two hits 100 ms apart (t == 0.25 gives 0.75 of peak) -- a near-solid ring for the whole time
///   a player is under sustained fire, contradicting this constant's own "pulses rather than
///   plateauing" intent. The quadratic drops faster early (t == 0.25 gives (0.75)^2 == 0.5625 of
///   peak) and levels out approaching 0, so successive hits visibly pulse instead of holding a
///   near-constant glow.
[[nodiscard]] inline float hurtRingAlpha(std::optional<TickPoint> last_damage, bool alive,
                                         TickPoint now) {
    if (!last_damage.has_value()) return 0.0f;
    if (!alive) return 0.0f;
    NanosecondI64 age = now - *last_damage;
    if (age < 0 * ns) age = 0 * ns;
    if (age >= k_hurt_ring_duration_ns) return 0.0f;
    double const t =
        static_cast<double>(toNanos(age)) / static_cast<double>(toNanos(k_hurt_ring_duration_ns));
    double const ease_out = (1.0 - t) * (1.0 - t);
    return static_cast<float>(k_hurt_ring_peak_alpha * ease_out);
}

namespace detail {
/// Wraps `radians` into (-pi, pi] -- the shared wrap every angle-difference computation below
/// needs so a bearing/weight never sees a raw difference outside that range.
[[nodiscard]] inline double wrapAngleToPi(double radians) {
    double const two_pi = 2.0 * std::numbers::pi;
    double wrapped = std::fmod(radians + std::numbers::pi, two_pi);
    if (wrapped <= 0.0) wrapped += two_pi;
    return wrapped - std::numbers::pi;
}
}  // namespace detail

/// \brief Where on the ring the direction arc is centred, as a screen angle in radians measured
///   CLOCKWISE from screen-up, in (-pi, pi]: `-(damage_yaw - view_yaw)` wrapped. Source straight
///   ahead -> 0 (top); to the viewer's left -> negative (left half); to the right -> positive;
///   directly behind -> pi (bottom).
[[nodiscard]] inline double hurtArcScreenAngle(double damage_yaw_rad, double view_yaw_rad) {
    double const relative = detail::wrapAngleToPi(damage_yaw_rad - view_yaw_rad);
    return detail::wrapAngleToPi(-relative);
}

/// \brief Alpha multiplier in [k_hurt_ring_base_alpha_scale, 1] for the ring at screen angle
///   `angle_rad` when the arc is centred on `arc_center_rad`: 1 within `k_hurt_arc_half_width_rad`
///   of the centre (shortest angular distance), falling linearly to the base scale over the next
///   `k_hurt_arc_feather_rad`, the base scale beyond.
[[nodiscard]] inline float hurtArcWeight(double angle_rad, double arc_center_rad) {
    double const diff = std::abs(detail::wrapAngleToPi(angle_rad - arc_center_rad));
    if (diff <= k_hurt_arc_half_width_rad) return 1.0f;
    double const feather_edge = k_hurt_arc_half_width_rad + k_hurt_arc_feather_rad;
    if (diff >= feather_edge) return static_cast<float>(k_hurt_ring_base_alpha_scale);
    double const t = (diff - k_hurt_arc_half_width_rad) / k_hurt_arc_feather_rad;
    return static_cast<float>(1.0 - t * (1.0 - k_hurt_ring_base_alpha_scale));
}

/// The overcharge ring's steady alpha at the border (before the radial shape): 10 % below
/// `k_hurt_ring_peak_alpha`.
/// \todo ISSUE 26-09-20-09 Hurt ring and overcharge ring legibility, colour roles, cleanup
inline constexpr float k_overcharge_ring_alpha = 0.54f;

/// The shared border between the two rings as a multiple of the hurt ring's middle radius
/// (`(k_hurt_ring_inner_fraction + k_hurt_ring_outer_fraction) / 2` of the height).
inline constexpr float k_ring_border_scale = 1.1f;

/// How much further out the hurt ring reaches on its direction arc, as a multiple of the ring
/// width: the outer edge sits at `border + width * (1 + this * n)`, `n` the normalised arc weight.
inline constexpr float k_hurt_arc_extra_width = 1.0f;

/// \brief The overcharge ring's steady alpha: `k_overcharge_ring_alpha` when `overcharged` and
///   `alive` are both true (callers pass `isOvercharged(state)` and `vitals.armor > 0`), else 0.
/// \detail Constant for the whole overcharge, independent of the time left, of the last damage
///   and of what caused the overcharge (a shock hit or the agent's own dash). Symmetric in its two
///   arguments. Pure.
[[nodiscard]] constexpr float overchargeRingAlpha(bool overcharged, bool alive) {
    if (!overcharged || !alive) return 0.0f;
    return k_overcharge_ring_alpha;
}

/// \brief The two rings' radii for a viewport `height_px` tall: `border_px = 1.1 * 5/24 *
///   height_px` (1.1 times the mean of `k_hurt_ring_inner_fraction` and
///   `k_hurt_ring_outer_fraction`), `width_px = height_px / 12` (their difference). The overcharge
///   ring spans [border - width, border], the hurt ring [border, hurtRingOuterPx(...)] per angle;
///   `border - width > 0` for every positive height.
/// \pre `height_px > 0`.
struct RingLayout {
    float border_px;
    float width_px;
};
[[nodiscard]] constexpr RingLayout ringLayout(float height_px) {
    float const middle = (k_hurt_ring_inner_fraction + k_hurt_ring_outer_fraction) * 0.5f;
    return RingLayout{height_px * k_ring_border_scale * middle,
                      height_px * (k_hurt_ring_outer_fraction - k_hurt_ring_inner_fraction)};
}

/// \brief The overcharge ring's alpha at `t`, the fraction of the way from its inner edge
///   (`border - width`, t == 0) to the border (t == 1): `ring_alpha * sin(pi/2 * t)`. 0 at
///   `t == 0`, `ring_alpha` at `t == 1`, strictly increasing between when `ring_alpha > 0`; 0 for
///   `t < 0` or `t > 1` (nothing inside the inner edge, nothing beyond the border); 0 everywhere
///   when `ring_alpha == 0`.
/// \pre `ring_alpha >= 0` (callers pass `overchargeRingAlpha(...)`).
[[nodiscard]] inline float overchargeRingVertexAlpha(float ring_alpha, float t) {
    if (t < 0.0f || t > 1.0f) return 0.0f;
    double const radial = std::sin(std::numbers::pi / 2.0 * static_cast<double>(t));
    return static_cast<float>(static_cast<double>(ring_alpha) * radial);
}

/// \brief The hurt ring's outer radius in px away from its direction arc, and everywhere when
///   there is no bearing to centre an arc on: `border + width`.
[[nodiscard]] constexpr float hurtRingRestOuterPx(RingLayout layout) {
    return layout.border_px + layout.width_px;
}

/// \brief The hurt ring's outer radius in px at screen angle `angle_rad` for the arc centred on
///   `arc_center_rad` (both clockwise from screen-up): `border + width * (1 +
///   k_hurt_arc_extra_width * n)`, `n = (hurtArcWeight - k_hurt_ring_base_alpha_scale) / (1 -
///   k_hurt_ring_base_alpha_scale)`: 1 within `k_hurt_arc_half_width_rad` of the centre (outer
///   radius `border + 2 * width`), 0 beyond the feather (`border + width`), linear in angular
///   distance through the feather.
[[nodiscard]] inline float hurtRingOuterPx(RingLayout layout, double angle_rad,
                                           double arc_center_rad) {
    double const weight = hurtArcWeight(angle_rad, arc_center_rad);
    double const n = (weight - k_hurt_ring_base_alpha_scale) / (1.0 - k_hurt_ring_base_alpha_scale);
    return layout.border_px +
           layout.width_px * static_cast<float>(1.0 + k_hurt_arc_extra_width * n);
}

/// \brief The hurt ring's alpha at `t`, the fraction of the way from the border (t == 0) to its
///   outer radius at that angle (t == 1): `clamp(damage_alpha * arc_weight * cos(pi/2 * t), 0,
///   1)`. Peak `damage_alpha * arc_weight` (clamped) at `t == 0`, strictly decreasing to 0 at
///   `t == 1` when the product is positive; 0 for `t < 0` or `t > 1` (nothing inside the border).
/// \pre `damage_alpha >= 0`, `arc_weight >= 0`.
[[nodiscard]] inline float hurtRingVertexAlpha(float damage_alpha, float arc_weight, float t) {
    if (t < 0.0f || t >= 1.0f) return 0.0f;
    double const radial = std::cos(std::numbers::pi / 2.0 * static_cast<double>(t));
    double const alpha = static_cast<double>(damage_alpha) * arc_weight * radial;
    return static_cast<float>(std::clamp(alpha, 0.0, 1.0));
}

}  // namespace unbound::render
