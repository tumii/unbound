#pragma once

#include <cstddef>
#include <span>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/vec3.hpp"

// Exhaust columns, the carve over them, and the housing that joins an orb to the armour it
// rides: a cup on the orb's forbidden side and a bridge to its anchor, hollowed by the orb and
// cut by every column. Body frame (right, forward, up), mm. Pure; presentation only; never read
// by the simulation; housings are never flame obstacles. The rest columns of a suit are
// `suitExhaustRays` (animation/thruster_firing.hpp).
namespace unbound {

/// \brief One rest exhaust column: from `origin` along unit `direction` for `length` mm, of
///   radius `radius_mm`, of orb `pod` (index into `suitThrusters`).
struct ExhaustRay {
    Vec3<double> origin{};
    Vec3<double> direction{};
    double length = 0.0;
    double radius_mm = 0.0;
    std::size_t pod = 0;
};

/// \brief How far `p` lies inside the deepest of `rays`' columns: `max` over `rays` of
///   `radius_mm - cyl(p, ray)`, with `cyl` the distance from `p` to the ray's line when `p` lies
///   between the plane through `origin` normal to `direction` and the plane `length` further
///   (both included), `+infinity` otherwise. Positive inside a column; `-infinity` for no rays
///   and for a point outside every ray's two planes. Pure.
/// \pre every ray's `direction` unit.
[[nodiscard]] double exhaustCarveMm(std::span<ExhaustRay const> rays, Vec3<double> const& p);

/// \brief The share of an orb's radius its housing's cup reaches past the orb's centre plane
///   toward the exhaust side (engineering).
inline constexpr double k_housing_lip_share = 0.25;
/// \brief The radius of a housing's bridge as a share of the orb's radius (engineering).
inline constexpr double k_housing_bridge_share = 0.6;

/// \brief The rounding (mm) of the edges the exhaust columns cut into a housing (engineering: half
///   the shell wall `k_pack_shell_mm`, so a surface-nets mesh of the housing has no crease its
///   gradient normals fold on).
inline constexpr double k_housing_carve_round_mm = 4.0;

/// \brief The housing of one orb at rest (body frame, mm): orb `pod`'s centre `center` and ball
///   radius `ball_radius_mm`, the unit `cup_axis` the cup sits toward, and the bridge from
///   `center` to `anchor` of radius `bridge_radius_mm`.
struct ThrusterHousing {
    std::size_t pod = 0;
    Vec3<double> center{};
    double ball_radius_mm = 0.0;
    Vec3<double> cup_axis{};
    Vec3<double> anchor{};
    double bridge_radius_mm = 0.0;
};

/// \brief The housing of orb `pod` of `suitThrusters(suit)`: `center` and `ball_radius_mm` the
///   orb's; `anchor = thrusterStalks(suit)[pod].to` (strictly inside the drawn body);
///   `bridge_radius_mm = k_housing_bridge_share * ball_radius_mm`; `cup_axis` the unit sum of
///   `thrusterJetDirection(k, side)` over the set bits `k` of `thrusterForbiddenMask(suit,
///   role)` (the side the orb never fires toward). A mirror pair's housings are mirrored
///   (`right` of `center`, `anchor` and `cup_axis` negated, the rest equal). Pure.
/// \pre `suit` valid; `pod < suitThrusters(suit).size()`; the role forbids at least one jet
///   direction and the forbidden directions' sum is non-zero (true for every role).
/// \todo ISSUE 26-10-21-17 Foot-orb housings read as thin rings, not cups
[[nodiscard]] ThrusterHousing thrusterHousing(suit::SuitType suit, std::size_t pod);

/// \brief Signed value (mm; negative inside; a bound, not an exact distance) of `housing`'s
///   solid cut by `rays`.
/// \pre `housing.cup_axis` unit; `ball_radius_mm > 0`; `bridge_radius_mm >= 0`; every ray's
///   `direction` unit.
/// \detail With `c`, `R`, `n` the housing's centre, ball radius and cup axis, `t =
///   k_pack_shell_mm`, `g = k_pack_orb_gap_mm`, `h = k_housing_lip_share R`: `cup(p) = max(|p - c|
///   - (R + g + t), -((p - c) . n) - h)` (the ball shell's part toward `n`, reaching `h` past the
///   centre plane toward the exhaust side); `bridge(p) = |p - seg(c, anchor)| -
///   bridge_radius_mm`; `base(p) = max(smin_t(cup(p), bridge(p)), R + g - |p - c|)`; value `=
///   smax_e(base(p), exhaustCarveMm(rays, p))` with `e = k_housing_carve_round_mm`, `smin_k(a, b)
///   = min(a, b) - max(k - |a - b|, 0)^2 / (4k)` and `smax_k(a, b) = -smin_k(-a, -b)` (each the
///   plain `min` / `max` when a term is infinite); with `bridge_radius_mm == 0` the bridge term is
///   `+infinity` (a cup alone). The value is never below `max(base(p), exhaustCarveMm(rays, p))`.
///   So:
///   - every point strictly within `R + g` of `c` is outside (value `> 0`);
///   - every point where `exhaustCarveMm(rays, p) > 0` is outside;
///   - every point outside the ball `R + g` with `exhaustCarveMm(rays, p) <= -e` (clear of every
///     column by the rounding) and `cup(p) <= 0` or `bridge(p) <= 0` is inside (value `<= 0`;
///     `< 0` where `smin_t(cup, bridge) < 0` and the cavity term is `< 0`);
///   - no point with `min(cup(p), bridge(p)) > t / 4` is inside.
///   Pure, deterministic.
[[nodiscard]] double thrusterHousingOutsideMm(ThrusterHousing const& housing,
                                              std::span<ExhaustRay const> rays,
                                              Vec3<double> const& p);

}  // namespace unbound
