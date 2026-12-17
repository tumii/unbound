/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

#include "unbound/common/enum.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// The female body of every suit as data: proportions derived from the male rows, and the core and
// drawn part tables built from them. Presentation only: the skeleton, and so every hitbox, hold
// table and simulation value, is the male one.
namespace unbound {
inline namespace modelling {

/// \brief The share (per mille) of a male radius a female limb keeps: neck, upper arm and forearm
///   (both ends), the thigh's knee end, the shin (both ends) and the ankle ball.
inline constexpr I32 k_female_limb_permille = 900;
/// \brief The share (per mille) of the male shoulder ball, yoke half width (top and bottom) and
///   chest top half width a female body keeps: the narrower shoulder.
inline constexpr I32 k_female_shoulder_permille = 920;
/// \todo ISSUE 26-12-17-14 Female underbust ledge
/// \brief The share (per mille) of the male chest bottom and abdomen top half widths a female body
///   keeps: the upper waist.
inline constexpr I32 k_female_chest_waist_permille = 916;
/// \brief The share (per mille) of the male abdomen bottom and pelvis top half widths a female body
///   keeps: the waist.
inline constexpr I32 k_female_waist_permille = 860;

namespace female_body_detail {

[[nodiscard]] constexpr MilliMeterI32 femaleScaled(MilliMeterI32 male, I32 permille) {
    return (((male.numerical_value_in(mm) * permille) + 500) / 1000) * mm;
}

}  // namespace female_body_detail

/// \brief The female proportions of a suit's male row `male`: every field equal to `male`'s except
///   the narrowed ones. With `s(v, k) = (v * k + 500) / 1000` on the mm value (integer division):
///   `neck_radius`, `upper_arm_radius` (both ends), `forearm_radius` (both ends),
///   `thigh_radius.end`, `shin_radius` (both ends), `ankle_joint_radius` = `s(male, 900)`;
///   `shoulder_joint_radius`, `yoke_half.right`, `yoke_bottom_half_right`, `chest.top_half_right`
///   = `s(male, 920)`; `chest.bottom_half_right`, `abdomen.top_half_right` = `s(male, 916)`;
///   `abdomen.bottom_half_right`, `pelvis.top_half_right` = `s(male, 860)`; `elbow_joint_radius =
///   max(upper_arm_radius.end, forearm_radius.start) + 6` and `knee_joint_radius =
///   max(thigh_radius.end, shin_radius.start) + 6` on the female values. Pure, constexpr.
/// \pre every field of `male` that is scaled is > 0 mm.
/// \detail Keeps every height, length and `shoulder_half_width`/`hip_half_width`, so
///   `buildSkeleton(femaleProportions(m)) == buildSkeleton(m)`; keeps `thigh_radius.start` and
///   `hip_joint_radius`.
[[nodiscard]] constexpr BodyProportions femaleProportions(BodyProportions const& male) {
    using female_body_detail::femaleScaled;
    BodyProportions f = male;
    f.neck_radius = femaleScaled(male.neck_radius, k_female_limb_permille);
    f.upper_arm_radius = {
        .start = femaleScaled(male.upper_arm_radius.start, k_female_limb_permille),
        .end = femaleScaled(male.upper_arm_radius.end, k_female_limb_permille)};
    f.forearm_radius = {.start = femaleScaled(male.forearm_radius.start, k_female_limb_permille),
                        .end = femaleScaled(male.forearm_radius.end, k_female_limb_permille)};
    f.thigh_radius.end = femaleScaled(male.thigh_radius.end, k_female_limb_permille);
    f.shin_radius = {.start = femaleScaled(male.shin_radius.start, k_female_limb_permille),
                     .end = femaleScaled(male.shin_radius.end, k_female_limb_permille)};
    f.ankle_joint_radius = femaleScaled(male.ankle_joint_radius, k_female_limb_permille);
    f.shoulder_joint_radius = femaleScaled(male.shoulder_joint_radius, k_female_shoulder_permille);
    f.yoke_half.right = femaleScaled(male.yoke_half.right, k_female_shoulder_permille);
    f.yoke_bottom_half_right =
        femaleScaled(male.yoke_bottom_half_right, k_female_shoulder_permille);
    f.chest.top_half_right = femaleScaled(male.chest.top_half_right, k_female_shoulder_permille);
    f.chest.bottom_half_right =
        femaleScaled(male.chest.bottom_half_right, k_female_chest_waist_permille);
    f.abdomen.top_half_right =
        femaleScaled(male.abdomen.top_half_right, k_female_chest_waist_permille);
    f.abdomen.bottom_half_right =
        femaleScaled(male.abdomen.bottom_half_right, k_female_waist_permille);
    f.pelvis.top_half_right = femaleScaled(male.pelvis.top_half_right, k_female_waist_permille);
    f.elbow_joint_radius = std::max(f.upper_arm_radius.end, f.forearm_radius.start) + (6 * mm);
    f.knee_joint_radius = std::max(f.thigh_radius.end, f.shin_radius.start) + (6 * mm);
    return f;
}

namespace female_body_detail {

struct FemaleSuitBody {
    BodyProportions proportions;
    std::array<BodyPart, k_body_part_max> core;
    std::array<BodyPart, k_body_part_max> drawn;
};

[[nodiscard]] constexpr FemaleSuitBody makeFemaleSuitBody(suit::SuitType t) {
    FemaleSuitBody out{};
    out.proportions = femaleProportions(suitGeometry(t).body_proportions);
    out.core = buildCoreBody(out.proportions);
    out.drawn = buildBody(out.proportions);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (out.core[i].kind == BodyPartKind::k_hand) {
            out.core[i] = suitCoreBody(t)[i];
            out.drawn[i] = suitBody(t)[i];
        }
    }
    return out;
}

inline constexpr std::array<FemaleSuitBody, 3> k_female_suit_bodies = {
    makeFemaleSuitBody(suit::SuitType::k_light),
    makeFemaleSuitBody(suit::SuitType::k_medium),
    makeFemaleSuitBody(suit::SuitType::k_heavy),
};

[[nodiscard]] constexpr FemaleSuitBody const& femaleSuitBody(suit::SuitType t) {
    return k_female_suit_bodies[toUnderlying(t)];
}

[[nodiscard]] constexpr bool femaleRowHolds(suit::SuitType t) {
    BodyProportions const& m = suitGeometry(t).body_proportions;
    BodyProportions const& f = femaleSuitBody(t).proportions;
    BodySilhouette const sm = bodySilhouette(m);
    BodySilhouette const sf = bodySilhouette(f);
    I32 const fw = sf.waist.numerical_value_in(mm);
    I32 const fc = sf.chest.numerical_value_in(mm);
    I32 const mw = sm.waist.numerical_value_in(mm);
    I32 const mc = sm.chest.numerical_value_in(mm);
    return buildSkeleton(f) == suitSkeleton(t) &&
           f.chest.top_half_right > f.chest.bottom_half_right &&
           f.chest.bottom_half_right >= f.abdomen.top_half_right &&
           f.abdomen.top_half_right >= f.abdomen.bottom_half_right &&
           f.abdomen.bottom_half_right >= f.pelvis.top_half_right &&
           f.pelvis.top_half_right > f.pelvis.bottom_half_right &&
           f.upper_arm_radius.end <= f.upper_arm_radius.start &&
           f.forearm_radius.end <= f.forearm_radius.start &&
           f.thigh_radius.end <= f.thigh_radius.start && f.shin_radius.end <= f.shin_radius.start &&
           f.elbow_joint_radius ==
               std::max(f.upper_arm_radius.end, f.forearm_radius.start) + (6 * mm) &&
           f.knee_joint_radius == std::max(f.thigh_radius.end, f.shin_radius.start) + (6 * mm) &&
           f.hip_joint_radius == f.thigh_radius.start - (6 * mm) &&
           2 * (f.hip_half_width - f.thigh_radius.start) >= 20 * mm && sf.shoulder < sm.shoulder &&
           sf.chest < sm.chest && sf.waist < sm.waist && sf.hip == sm.hip && fw * mc < mw * fc;
}

}  // namespace female_body_detail

static_assert(female_body_detail::femaleRowHolds(suit::SuitType::k_light));
static_assert(female_body_detail::femaleRowHolds(suit::SuitType::k_medium));
static_assert(female_body_detail::femaleRowHolds(suit::SuitType::k_heavy));
static_assert(
    female_body_detail::femaleSuitBody(suit::SuitType::k_light).proportions.chest.top_half_right <
        female_body_detail::femaleSuitBody(suit::SuitType::k_medium)
            .proportions.chest.top_half_right &&
    female_body_detail::femaleSuitBody(suit::SuitType::k_medium).proportions.chest.top_half_right <
        female_body_detail::femaleSuitBody(suit::SuitType::k_heavy)
            .proportions.chest.top_half_right);
static_assert(
    female_body_detail::femaleSuitBody(suit::SuitType::k_light).proportions.neck_radius <
        female_body_detail::femaleSuitBody(suit::SuitType::k_medium).proportions.neck_radius &&
    female_body_detail::femaleSuitBody(suit::SuitType::k_medium).proportions.neck_radius <
        female_body_detail::femaleSuitBody(suit::SuitType::k_heavy).proportions.neck_radius);

/// \brief The proportions a body of `gender` on suit `suit` is drawn with:
///   `suitGeometry(suit).body_proportions` for `k_male`, `femaleProportions` of it for
///   `k_female`.
/// \pre `suit` is light, medium or heavy; `gender` a declared enumerator.
/// \detail For each suit, static_asserted on the female row:
///   - same skeleton: `buildSkeleton(female) == suitSkeleton(suit)`;
///   - the torso narrows downward (P1): `chest.top_half_right > chest.bottom_half_right >=
///     abdomen.top_half_right >= abdomen.bottom_half_right >= pelvis.top_half_right >
///     pelvis.bottom_half_right`;
///   - each capsule's end radius is at most its start radius (upper arm, forearm, thigh, shin);
///   - the elbow ring and P7 as in the rule; P6 `hip_joint_radius == thigh_radius.start - 6`;
///     the inner thigh gap `2 * (hip_half_width - thigh_radius.start) >= 20`;
///   - against the male row's `bodySilhouette`: female `shoulder`, `chest` and `waist` strictly
///     smaller, `hip` equal, and the waist share `waist / chest` strictly smaller (cross
///     products);
///   - across suits light, medium, heavy: female `chest.top_half_right` and `neck_radius`
///     strictly increasing.
[[nodiscard]] constexpr BodyProportions const& genderProportions(suit::SuitType suit,
                                                                 Gender gender) {
    if (gender == Gender::k_female) return female_body_detail::femaleSuitBody(suit).proportions;
    return suitGeometry(suit).body_proportions;
}

/// \brief The un-inflated body of `gender` on `suit`, in `suitCoreBody` order (`k_body_part_max`
///   parts): `suitCoreBody(suit)` for `k_male`; for `k_female`, `buildCoreBody(
///   genderProportions(suit, k_female))` with both `k_hand` parts replaced by
///   `suitCoreBody(suit)`'s at the same index (the hands stay male: grips and hand meshes are the
///   male ones).
/// \pre as `genderProportions`.
/// \detail Female and male parts agree in `kind`, `side` and `shape` part by part; the female
///   `k_head`, `k_jaw`, `k_backpack`, `k_hand` and `k_foot` parts equal the male ones exactly.
[[nodiscard]] constexpr std::span<BodyPart const> genderCoreBody(suit::SuitType suit,
                                                                 Gender gender) {
    if (gender == Gender::k_female)
        return std::span<BodyPart const>(female_body_detail::femaleSuitBody(suit).core);
    return suitCoreBody(suit);
}

/// \brief The drawn body of `gender` on `suit`, in `suitBody` order: `suitBody(suit)` for
///   `k_male`; for `k_female`, `buildBody(genderProportions(suit, k_female))` with both `k_hand`
///   parts replaced by `suitBody(suit)`'s at the same index.
/// \pre as `genderProportions`.
/// \detail Same kind/side/shape agreement and the same five equal kinds as `genderCoreBody`.
[[nodiscard]] constexpr std::span<BodyPart const> genderBody(suit::SuitType suit, Gender gender) {
    if (gender == Gender::k_female)
        return std::span<BodyPart const>(female_body_detail::femaleSuitBody(suit).drawn);
    return suitBody(suit);
}

}  // namespace modelling
}  // namespace unbound
