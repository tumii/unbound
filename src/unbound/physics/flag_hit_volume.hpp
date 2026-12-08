/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <optional>

#include "src/unbound/physics/explosion.hpp"
#include "src/unbound/physics/explosion_cover.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

// The volume projectiles hit on a free or planted flag: the drawn
// pole as a capsule plus the drawn patch as a box, the swept-sphere test against it, the pole base
// of a flag projectile, and the blast push on a flag measured at the volume's nearest point
// or, for
// a planted flag's unearth, aimed at its centre of mass (`plantedFlagBlastVelocityDelta`). Pure
// geometry over unbound/game/flag.hpp's constants and kinematics/flag_standing_pose.hpp's standing
// pose; the orchestration (which rounds meet which flags) lives in projectile.cpp, explosion.cpp
// and flag_step.cpp.

namespace unbound {

/// \brief The volume projectiles hit on a free or planted flag standing at pole base `base`:
///   the pole as a capsule and the patch as a box, matching `flagPoseAt(base)`.
struct FlagHitVolume {
    Vec3<Length> pole_bottom;  ///< `base`
    Vec3<Length> pole_top;     ///< `base + (0, 0, k_flag_pole_height_mm)`
    Length pole_radius;        ///< `k_flag_pole_radius_mm`
    StructurePrimitive patch;  ///< `k_box`, centre `flagPoseAt(base).patch_center`, half extents
                               ///< `(k_flag_patch_mm / 2, k_flag_patch_half_thickness_mm,
                               ///< k_flag_patch_mm / 2)`, yaw 0
};

/// \brief `base`'s flag hit volume (see `FlagHitVolume`): the pole capsule's axis runs from
///   `base` straight up `k_flag_pole_height_mm` with radius `k_flag_pole_radius_mm`; the patch box
///   is centred on the pole axis `k_flag_patch_mm / 2` below the pole top, so its top face is level
///   with `pole_top`. Translation invariant in `base`. Pure.
[[nodiscard]] FlagHitVolume flagHitVolume(Vec3<Length> const& base);

/// \brief The exact offset from a flag's pole base up to its projectile centre: x and y 0, z the
///   `k_flag` body radius rounded to mm. A flag launched from pole base `b` is centred at
///   `b + flagCentreOffset()`. Pure.
[[nodiscard]] Vec3<ExactLength> flagCentreOffset();

/// \brief The pole base of a flag projectile centred at `centre`: `centre - flagCentreOffset()`,
///   so `flagPoleBaseOf(b + flagCentreOffset()) == b` exactly. Pure.
[[nodiscard]] Vec3Point<ExactLength> flagPoleBaseOf(Vec3Point<ExactLength> centre);

/// \brief The cover column of a flag, free or planted, standing at pole base `base`: its pole.
/// \detail bottom = base + (0, 0, k_flag_pole_radius_mm), top = base + (0, 0,
///   k_flag_pole_height_mm), half_width = k_flag_pole_radius_mm (unbound/game/flag.hpp). Bottom
///   and top share base's x and y. Translation invariant in `base`. Pure.
[[nodiscard]] CoverColumn flagCoverColumn(Vec3<Length> const& base);

/// \brief The point of `flagHitVolume(base)` nearest to `point`.
/// \detail The pole part's nearest point is `point` itself when `point` lies within
///   `pole_radius` of the axis segment `pole_bottom -> pole_top` (inside or on the capsule),
///   otherwise the capsule surface point on the line from `point`'s nearest axis point toward
///   `point` (below the base that is the bottom hemispherical cap, above the top the top cap). The
///   patch part's nearest point is `point` clamped to the patch box (`point` itself inside or on
///   the box). The result is the nearer of the two, the pole part when both are equally near.
///   Pure.
[[nodiscard]] Vec3<Length> nearestFlagPoint(Vec3<Length> const& base, Vec3<Length> const& point);

/// \brief The velocity change, in mm/s, a blast gives a free or planted flag standing at pole base
///   `base`, measured at the nearest point of its hit volume.
/// \pre `hasExtension<weapon::Explosion>(explosion.source_weapon)` (see `explosionRadius`).
/// \detail With `q = nearestFlagPoint(base, centre)`, `centre` the blast position and `d = |q -
///   centre|`: zero when `explosionRadius(explosion) <= 0` or `d >= explosionRadius(explosion)`.
///   Otherwise the magnitude is `peak_impulse * f / m * k_flag_impulse_scale` with `f` the blast
///   falloff at distance d (1 for d <= radius/2, then linear to 0 at the radius, as
///   `explosionFalloff`) and `m` the `k_flag` body mass (no cap), along `normalize(q - centre)`
///   when `d >= 1 mm`. When `d < 1 mm` (the centre inside or on the volume) the direction is the
///   horizontal from the centre to the pole axis (away from the blast across the pole), and `+z`
///   when the centre is also within 1 mm of the axis horizontally. A blast below the base pushes
///   up, one beside the pole pushes horizontally away, one beside the patch pushes away from the
///   patch. Pure.
[[nodiscard]] Vec3d flagBlastVelocityDelta(Explosion const& explosion, MomentumF64 peak_impulse,
                                           Vec3<Length> const& base);

/// \brief The velocity change, in mm/s, a blast gives a PLANTED (`k_dropped`) flag standing at pole
///   base `base`, the push `unearthPlantedFlags` sums and judges: measured like
///   `flagBlastVelocityDelta` with the planted share, aimed at the flag's centre of mass.
/// \pre `hasExtension<weapon::Explosion>(explosion.source_weapon)` (see `explosionRadius`).
/// \detail Magnitude: `peak_impulse * f / m * k_planted_flag_impulse_scale`, with f, m and the
///   nearest-point distance as in `flagBlastVelocityDelta`; so it equals, to floating-point
///   rounding, `k_planted_flag_impulse_scale / k_flag_impulse_scale` times
///   `magnitude(flagBlastVelocityDelta(explosion, peak_impulse, base))`. Zero (the zero vector)
///   when `explosionRadius(explosion) <= 0` or the nearest point is at or beyond the radius.
///   Direction: `normalize(com - centre)`, `com = base + (0, 0, k_flag_com_height_mm)` (the centre
///   of `flagHitVolume(base).patch`) and `centre` the blast position; `+z` when `centre` is
///   within 1 mm of `com`. So a blast below the centre-of-mass height has a positive z component,
///   one level with it (and farther than 1 mm) has none, and one above it has a negative one. The
///   horizontal component, when non-zero, points from the blast toward the pole axis (away from
///   the blast). Translation invariant in (`base`, blast position) together. Pure.
[[nodiscard]] Vec3d plantedFlagBlastVelocityDelta(Explosion const& explosion,
                                                  MomentumF64 peak_impulse,
                                                  Vec3<Length> const& base);

/// \brief The first contact of a sphere sweeping `sphere_start -> sphere_end` with a flag whose
///   pole base moves linearly `base_start -> base_end` over the same tick.
struct FlagContact {
    double hit_t = 0.0;   ///< in [0, 1] along both motions; 0 when overlapping at the start
    Vec3<double> normal;  ///< unit, from the flag toward the sphere
};

/// \brief The first contact, over the tick, of a sphere of `radius` moving linearly
///   `sphere_start -> sphere_end` with the hit volume (`flagHitVolume`) of a flag whose pole base
///   moves linearly `base_start -> base_end`; nullopt when the sphere touches neither part.
/// \pre `radius > 0`.
/// \detail Pole: `sweptSphereCapsuleOverlap` against the moving pole capsule (normal from the pole
///   axis toward the sphere centre). Patch: substepped like that function (samples t = 0, 1/N,
///   ..., 1 with N = `chooseSweepSubstepCount(|relative displacement|, radius +
///   k_flag_patch_half_thickness_mm)`, the relative displacement being the sphere's minus the
///   base's), each sample a degenerate-capsule (`bottom == top ==` the sphere centre at t)
///   `capsuleBoxOverlap` against the patch of `flagHitVolume` at the interpolated base, stopping at
///   the first overlap (normal out of the patch face toward the sphere). Returns the part with the
///   smaller `hit_t`, the pole on a tie. Both parts are sampled, not solved analytically: `hit_t`
///   is the first sample fraction found overlapping, so the sphere at `hit_t` overlaps (never
///   merely touches) the part it hit. A stationary flag (`base_start == base_end`) is a static
///   obstacle; only the relative motion matters for whether a contact is found. A sphere passing
///   beside the pole below the patch farther than `k_flag_pole_radius_mm + radius` from the axis,
///   or beside the patch farther than `radius` from its faces, does not hit. Pure.
/// \todo ISSUE 26-09-26-09 Flag throw cooldown literal and rail slug vs flag slab
[[nodiscard]] std::optional<FlagContact> sweptSphereFlagHit(Vec3<Length> const& sphere_start,
                                                            Vec3<Length> const& sphere_end,
                                                            Length radius,
                                                            Vec3<Length> const& base_start,
                                                            Vec3<Length> const& base_end);

}  // namespace unbound
