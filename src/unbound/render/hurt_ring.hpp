#pragma once

#include <cmath>
#include <numbers>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/state.hpp"

// The hurt ring (PLAN-hurt-ring): a peripheral ring around the crosshair that flashes on every
// damage tick outside a shared border (the overcharge glow sits inside it), brighter and thicker
// toward the bearing the damage came from. Pure geometry/timing/ colour-choice leaf -- deps
// physics:types + core only, no ImGui -- so the numbers behind the cue are unit-testable without a
// GPU; render/hud.cpp does the actual ImGui draw on top of these.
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

/// The former single ring's inner radius as a fraction of the viewport height; `ringLayout`
/// derives the border and the ring width from it.
inline constexpr float k_hurt_ring_inner_fraction = 1.0f / 6.0f;

/// The former single ring's outer radius as a fraction of the viewport height (see `ringLayout`).
inline constexpr float k_hurt_ring_outer_fraction = 1.0f / 4.0f;

/// \brief The hurt ring's overall alpha for `state` at tick `now`: 0 when `last_damage`
///   is unset, when `armor <= 0`, or when `now - *last_damage >= k_hurt_ring_duration_ns`;
///   otherwise `k_hurt_ring_peak_alpha * (1 - t)^2`, `t = age / k_hurt_ring_duration_ns` (peak at
///   age/t 0, strictly decreasing, 0 at t == 1). A `last_damage` later than `now` counts as
///   age 0.
/// \detail The quadratic (not linear) ease-out is deliberate: sustained fire re-touches
///   `last_damage` every hit, and a linear fade sat above 90% of peak for the whole span between
///   two hits 100 ms apart (t == 0.25 gives 0.75 of peak) -- a near-solid ring for the whole time
///   a player is under sustained fire, contradicting this constant's own "pulses rather than
///   plateauing" intent. The quadratic drops faster early (t == 0.25 gives (0.75)^2 == 0.5625 of
///   peak) and levels out approaching 0, so successive hits visibly pulse instead of holding a
///   near-constant glow.
[[nodiscard]] inline float hurtRingAlpha(unbound::PlayerState const& state, TickPoint now) {
    if (!state.vitals.last_damage.has_value()) return 0.0f;
    if (state.vitals.armor <= 0) return 0.0f;
    NanosecondI64 age = now - *state.vitals.last_damage;
    if (age < 0 * ns) age = 0 * ns;
    if (age >= k_hurt_ring_duration_ns) return 0.0f;
    double const t =
        static_cast<double>(toNanos(age)) / static_cast<double>(toNanos(k_hurt_ring_duration_ns));
    double const ease_out = (1.0 - t) * (1.0 - t);
    return static_cast<float>(k_hurt_ring_peak_alpha * ease_out);
}

/// \brief The ring's radial alpha shape at `t`, the fraction of the way from the inner radius (0)
///   to the outer radius (1): `sin(pi * t)`. 0 at `t == 0` and `t == 1` (so the ring itself has no
///   hard edge at either end of its span -- nothing draws at or inside the inner radius,
///   nothing at or beyond the outer one), peaking at 1 at `t == 0.5`, symmetric about that
///   midpoint (`hurtRingRadialFactor(t) == hurtRingRadialFactor(1 - t)`).
/// \detail The draw code (hud.cpp) samples this continuously (a vertex-coloured mesh, not discrete
///   concentric rings) so the ring's own radial edge reads as a soft gradient rather than a set of
///   countable bands.
[[nodiscard]] inline float hurtRingRadialFactor(float t) {
    return static_cast<float>(std::sin(std::numbers::pi * static_cast<double>(t)));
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

/// The overcharge ring's steady alpha at the border (before the radial shape): 10 % below the
/// former single ring's 0.6 (developer decision, PLAN-hud-ring-split).
inline constexpr float k_overcharge_ring_alpha = 0.54f;

/// The shared border between the two rings as a multiple of the former single ring's middle
/// radius (`(k_hurt_ring_inner_fraction + k_hurt_ring_outer_fraction) / 2` of the height).
inline constexpr float k_ring_border_scale = 1.1f;

/// How much further out the hurt ring reaches on its direction arc, as a multiple of the ring
/// width: the outer edge sits at `border + width * (1 + this * n)`, `n` the normalised arc weight.
inline constexpr float k_hurt_arc_extra_width = 1.0f;

/// \brief The overcharge part of the ring for `state`: `k_overcharge_ring_alpha` while
///   `isOvercharged(state)` and `state.vitals.armor > 0`, else 0.
/// \detail Constant for the whole overcharge -- independent of `last_damage`, of the time left
///   and of what caused the overcharge (a shock hit or the agent's own dash). Pure.
[[nodiscard]] constexpr float overchargeRingAlpha(unbound::PlayerState const& state) {
    if (!isOvercharged(state) || state.vitals.armor <= 0) return 0.0f;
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
///   (`border - width`, t == 0) to the border (t == 1): `overchargeRingAlpha(state) *
///   sin(pi/2 * t)`. 0 at `t == 0`, `overchargeRingAlpha(state)` at `t == 1`, strictly increasing
///   between; 0 for `t < 0` or `t > 1` (nothing inside the inner edge, nothing beyond the border),
///   and 0 everywhere when `state` is not overcharged or has `armor <= 0`.
[[nodiscard]] inline float overchargeRingVertexAlpha(unbound::PlayerState const& state, float t) {
    if (t < 0.0f || t > 1.0f) return 0.0f;
    double const radial = std::sin(std::numbers::pi / 2.0 * static_cast<double>(t));
    return static_cast<float>(overchargeRingAlpha(state) * radial);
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
    if (alpha < 0.0) return 0.0f;
    if (alpha > 1.0) return 1.0f;
    return static_cast<float>(alpha);
}

}  // namespace unbound::render
