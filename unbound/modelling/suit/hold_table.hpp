#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/modelling/frame_offset.hpp"

// Where every gun is held at every aim: per suit and carrier class, seven keys over the aim
// elevation give the holder's contact point on the gun (`weaponGripPoint`), the gun's barrel axis
// and the holding limb's elbow pole, in the hold frame (origin the shoulder pivot on the capsule
// axis, axes the aim heading's right, horizontal forward and world up). The simulation fires from
// the muzzle of the gun held this way and every renderer draws the gun and its holder from the
// same rows. The rows are hand-seeded and refined by `tools/arm_layout` (`search --hold`), whose
// output is pasted here; `k_hold_cover_residuals` lists the view-cover samples that search
// accepted above the cover limit or below the visibility floor. Constexpr data plus the
// interpolation; nothing is searched at run time.
namespace unbound {
inline namespace modelling {

/// \brief Which hold curve a gun uses: one per carrier class that holds a gun.
enum class HoldClass : U8 { k_side_arm, k_small, k_medium, k_large, k_arm, k_count };

/// \brief The number of hold classes (`HoldClass::k_count`).
inline constexpr std::size_t k_hold_class_count = static_cast<std::size_t>(HoldClass::k_count);

/// \brief The hold class of `carrier` (what `carrierClass` in unbound/game/loadout.hpp returns):
///   `k_side_arm`, `k_small`, `k_medium`, `k_large` and `k_arm` map to the hold class of the same
///   name; `k_none`, `k_melee` and `k_count` give `nullopt` (no gun to hold). Pure.
[[nodiscard]] constexpr std::optional<HoldClass> holdClass(weapon::WeaponCategoryType carrier) {
    switch (carrier) {
        case weapon::WeaponCategoryType::k_side_arm:
            return HoldClass::k_side_arm;
        case weapon::WeaponCategoryType::k_small:
            return HoldClass::k_small;
        case weapon::WeaponCategoryType::k_medium:
            return HoldClass::k_medium;
        case weapon::WeaponCategoryType::k_large:
            return HoldClass::k_large;
        case weapon::WeaponCategoryType::k_arm:
            return HoldClass::k_arm;
        default:
            break;
    }
    return std::nullopt;
}

/// \brief The number of keys of every hold curve.
inline constexpr std::size_t k_hold_key_count = 7;

/// \brief Pitches (aim elevation, whole degrees) of the hold keys, ascending, both ends at the aim
///   frame's elevation cap (`k_aim_frame_max_elevation`, 89 degrees).
inline constexpr std::array<std::int16_t, k_hold_key_count> k_hold_key_pitches_deg{-89, -60, -30, 0,
                                                                                   30,  60,  89};

/// \brief A unit direction stored as three components in thousandths of the hold frame's axes
///   (`right`, horizontal `forward`, world `up`); its length lies within 1 of 1000 on every
///   shipped row (normalised at use, `holdAt`).
struct DirectionMilli {
    std::int16_t right;
    std::int16_t forward;
    std::int16_t up;
    constexpr bool operator==(DirectionMilli const&) const = default;
};

/// \brief One hold key, in the hold frame (origin the shoulder pivot `feet + (0, 0,
///   shoulder_up)`, axes the aim heading's right, horizontal forward and world up): `grip` the
///   world point the gun's holder contact point (`weaponGripPoint`) sits on, `barrel` the gun's
///   forward axis, `elbow_hint` the pole point the holding limb's elbow bends toward (the human
///   right arm for `k_side_arm`, `k_small` and `k_medium`; the utility arm's weapon arm for
///   `k_arm`; the heavy's large arm for `k_large`).
struct HoldKey {
    FrameOffsetMm grip;
    DirectionMilli barrel;
    FrameOffsetMm elbow_hint;
    constexpr bool operator==(HoldKey const&) const = default;
};

/// \brief One hold curve: a key per entry of `k_hold_key_pitches_deg`, in that order.
using HoldCurve = std::array<HoldKey, k_hold_key_count>;

/// \brief The hold curves, indexed by `SuitType` then `HoldClass`. Hand-seeded from the anatomy
///   (the holding arm turns about the shoulder with the pitch, the barrel along the view) and
///   refined by `bazel run //tools/arm_layout:search -- --hold`, whose rows are pasted here. A
///   suit without a carrier of a class keeps the row of the next smaller class it has (never read:
///   `carrierClass` never returns a class the suit lacks). Every `barrel` has `|up| <= sin 89
///   degrees` of its length; the `k_small` and `k_medium` grips of one suit lie within 60 mm of
///   each other at every key.
inline constexpr std::array<std::array<HoldCurve, k_hold_class_count>, 3> k_hold_curves{{
    std::array<HoldCurve, k_hold_class_count>{{
        HoldCurve{{
            {.grip = {.right = 80 * mm, .forward = 31 * mm, .up = -309 * mm},
             .barrel = {0, 18, -1000},
             .elbow_hint = {.right = 425 * mm, .forward = -211 * mm, .up = -143 * mm}},
            {.grip = {.right = 80 * mm, .forward = 178 * mm, .up = -255 * mm},
             .barrel = {0, 500, -866},
             .elbow_hint = {.right = 425 * mm, .forward = -168 * mm, .up = -192 * mm}},
            {.grip = {.right = 80 * mm, .forward = 281 * mm, .up = -132 * mm},
             .barrel = {0, 866, -500},
             .elbow_hint = {.right = 425 * mm, .forward = -113 * mm, .up = -229 * mm}},
            {.grip = {.right = 80 * mm, .forward = 310 * mm, .up = 26 * mm},
             .barrel = {0, 1000, 0},
             .elbow_hint = {.right = 425 * mm, .forward = -50 * mm, .up = -250 * mm}},
            {.grip = {.right = 80 * mm, .forward = 255 * mm, .up = 178 * mm},
             .barrel = {0, 866, 500},
             .elbow_hint = {.right = 425 * mm, .forward = 16 * mm, .up = -254 * mm}},
            {.grip = {.right = 80 * mm, .forward = 132 * mm, .up = 281 * mm},
             .barrel = {0, 500, 866},
             .elbow_hint = {.right = 425 * mm, .forward = 82 * mm, .up = -242 * mm}},
            {.grip = {.right = 80 * mm, .forward = -21 * mm, .up = 310 * mm},
             .barrel = {0, 18, 1000},
             .elbow_hint = {.right = 425 * mm, .forward = 140 * mm, .up = -213 * mm}},
        }},
        HoldCurve{{
            {.grip = {.right = 120 * mm, .forward = -46 * mm, .up = -241 * mm},
             .barrel = {0, 18, -1000},
             .elbow_hint = {.right = 425 * mm, .forward = -211 * mm, .up = -143 * mm}},
            {.grip = {.right = 120 * mm, .forward = 77 * mm, .up = -233 * mm},
             .barrel = {0, 500, -866},
             .elbow_hint = {.right = 425 * mm, .forward = -168 * mm, .up = -192 * mm}},
            {.grip = {.right = 120 * mm, .forward = 183 * mm, .up = -163 * mm},
             .barrel = {0, 866, -500},
             .elbow_hint = {.right = 425 * mm, .forward = -113 * mm, .up = -229 * mm}},
            {.grip = {.right = 120 * mm, .forward = 240 * mm, .up = -50 * mm},
             .barrel = {0, 1000, 0},
             .elbow_hint = {.right = 425 * mm, .forward = -50 * mm, .up = -250 * mm}},
            {.grip = {.right = 120 * mm, .forward = 233 * mm, .up = 77 * mm},
             .barrel = {0, 866, 500},
             .elbow_hint = {.right = 425 * mm, .forward = 16 * mm, .up = -254 * mm}},
            {.grip = {.right = 120 * mm, .forward = 163 * mm, .up = 183 * mm},
             .barrel = {0, 500, 866},
             .elbow_hint = {.right = 425 * mm, .forward = 82 * mm, .up = -242 * mm}},
            {.grip = {.right = 120 * mm, .forward = 54 * mm, .up = 239 * mm},
             .barrel = {0, 18, 1000},
             .elbow_hint = {.right = 425 * mm, .forward = 140 * mm, .up = -213 * mm}},
        }},
        HoldCurve{{
            {.grip = {.right = 120 * mm, .forward = -46 * mm, .up = -241 * mm},
             .barrel = {0, 18, -1000},
             .elbow_hint = {.right = 425 * mm, .forward = -211 * mm, .up = -143 * mm}},
            {.grip = {.right = 120 * mm, .forward = 77 * mm, .up = -233 * mm},
             .barrel = {0, 500, -866},
             .elbow_hint = {.right = 425 * mm, .forward = -168 * mm, .up = -192 * mm}},
            {.grip = {.right = 120 * mm, .forward = 183 * mm, .up = -163 * mm},
             .barrel = {0, 866, -500},
             .elbow_hint = {.right = 425 * mm, .forward = -113 * mm, .up = -229 * mm}},
            {.grip = {.right = 120 * mm, .forward = 240 * mm, .up = -50 * mm},
             .barrel = {0, 1000, 0},
             .elbow_hint = {.right = 425 * mm, .forward = -50 * mm, .up = -250 * mm}},
            {.grip = {.right = 120 * mm, .forward = 233 * mm, .up = 77 * mm},
             .barrel = {0, 866, 500},
             .elbow_hint = {.right = 425 * mm, .forward = 16 * mm, .up = -254 * mm}},
            {.grip = {.right = 120 * mm, .forward = 163 * mm, .up = 183 * mm},
             .barrel = {0, 500, 866},
             .elbow_hint = {.right = 425 * mm, .forward = 82 * mm, .up = -242 * mm}},
            {.grip = {.right = 120 * mm, .forward = 54 * mm, .up = 239 * mm},
             .barrel = {0, 18, 1000},
             .elbow_hint = {.right = 425 * mm, .forward = 140 * mm, .up = -213 * mm}},
        }},
        HoldCurve{{
            {.grip = {.right = -200 * mm, .forward = 201 * mm, .up = -57 * mm},
             .barrel = {0, 18, -1000},
             .elbow_hint = {.right = -425 * mm, .forward = -211 * mm, .up = -143 * mm}},
            {.grip = {.right = -200 * mm, .forward = 203 * mm, .up = 48 * mm},
             .barrel = {0, 500, -866},
             .elbow_hint = {.right = -425 * mm, .forward = -168 * mm, .up = -192 * mm}},
            {.grip = {.right = -200 * mm, .forward = 152 * mm, .up = 143 * mm},
             .barrel = {0, 866, -500},
             .elbow_hint = {.right = -425 * mm, .forward = -113 * mm, .up = -229 * mm}},
            {.grip = {.right = -200 * mm, .forward = 60 * mm, .up = 200 * mm},
             .barrel = {0, 1000, 0},
             .elbow_hint = {.right = -425 * mm, .forward = -50 * mm, .up = -250 * mm}},
            {.grip = {.right = -200 * mm, .forward = -48 * mm, .up = 203 * mm},
             .barrel = {0, 866, 500},
             .elbow_hint = {.right = -425 * mm, .forward = 16 * mm, .up = -254 * mm}},
            {.grip = {.right = -200 * mm, .forward = -143 * mm, .up = 152 * mm},
             .barrel = {0, 500, 866},
             .elbow_hint = {.right = -425 * mm, .forward = 82 * mm, .up = -242 * mm}},
            {.grip = {.right = -200 * mm, .forward = -199 * mm, .up = 63 * mm},
             .barrel = {0, 18, 1000},
             .elbow_hint = {.right = -425 * mm, .forward = 140 * mm, .up = -213 * mm}},
        }},
        HoldCurve{{
            {.grip = {.right = 220 * mm, .forward = 230 * mm, .up = 4 * mm},
             .barrel = {0, 18, -1000},
             .elbow_hint = {.right = 425 * mm, .forward = -211 * mm, .up = -143 * mm}},
            {.grip = {.right = 220 * mm, .forward = 199 * mm, .up = 115 * mm},
             .barrel = {0, 500, -866},
             .elbow_hint = {.right = 425 * mm, .forward = -168 * mm, .up = -192 * mm}},
            {.grip = {.right = 220 * mm, .forward = 115 * mm, .up = 199 * mm},
             .barrel = {0, 866, -500},
             .elbow_hint = {.right = 425 * mm, .forward = -113 * mm, .up = -229 * mm}},
            {.grip = {.right = 220 * mm, .forward = 0 * mm, .up = 230 * mm},
             .barrel = {0, 1000, 0},
             .elbow_hint = {.right = 425 * mm, .forward = -50 * mm, .up = -250 * mm}},
            {.grip = {.right = 220 * mm, .forward = -115 * mm, .up = 199 * mm},
             .barrel = {0, 866, 500},
             .elbow_hint = {.right = 425 * mm, .forward = 16 * mm, .up = -254 * mm}},
            {.grip = {.right = 220 * mm, .forward = -199 * mm, .up = 115 * mm},
             .barrel = {0, 500, 866},
             .elbow_hint = {.right = 425 * mm, .forward = 82 * mm, .up = -242 * mm}},
            {.grip = {.right = 220 * mm, .forward = -230 * mm, .up = 4 * mm},
             .barrel = {0, 18, 1000},
             .elbow_hint = {.right = 425 * mm, .forward = 140 * mm, .up = -213 * mm}},
        }},
    }},
    std::array<HoldCurve, k_hold_class_count>{{
        HoldCurve{{
            {.grip = {.right = 130 * mm, .forward = 6 * mm, .up = -320 * mm},
             .barrel = {0, 18, -1000},
             .elbow_hint = {.right = 485 * mm, .forward = -211 * mm, .up = -143 * mm}},
            {.grip = {.right = 130 * mm, .forward = 160 * mm, .up = -277 * mm},
             .barrel = {0, 500, -866},
             .elbow_hint = {.right = 485 * mm, .forward = -168 * mm, .up = -192 * mm}},
            {.grip = {.right = 130 * mm, .forward = 277 * mm, .up = -160 * mm},
             .barrel = {0, 866, -500},
             .elbow_hint = {.right = 485 * mm, .forward = -113 * mm, .up = -229 * mm}},
            {.grip = {.right = 130 * mm, .forward = 320 * mm, .up = 0 * mm},
             .barrel = {0, 1000, 0},
             .elbow_hint = {.right = 485 * mm, .forward = -50 * mm, .up = -250 * mm}},
            {.grip = {.right = 130 * mm, .forward = 277 * mm, .up = 160 * mm},
             .barrel = {0, 866, 500},
             .elbow_hint = {.right = 485 * mm, .forward = 16 * mm, .up = -254 * mm}},
            {.grip = {.right = 130 * mm, .forward = 160 * mm, .up = 277 * mm},
             .barrel = {0, 500, 866},
             .elbow_hint = {.right = 485 * mm, .forward = 82 * mm, .up = -242 * mm}},
            {.grip = {.right = 130 * mm, .forward = 6 * mm, .up = 320 * mm},
             .barrel = {0, 18, 1000},
             .elbow_hint = {.right = 485 * mm, .forward = 140 * mm, .up = -213 * mm}},
        }},
        HoldCurve{{
            {.grip = {.right = 140 * mm, .forward = -56 * mm, .up = -251 * mm},
             .barrel = {0, 18, -1000},
             .elbow_hint = {.right = 485 * mm, .forward = -211 * mm, .up = -143 * mm}},
            {.grip = {.right = 140 * mm, .forward = 73 * mm, .up = -247 * mm},
             .barrel = {0, 500, -866},
             .elbow_hint = {.right = 485 * mm, .forward = -168 * mm, .up = -192 * mm}},
            {.grip = {.right = 140 * mm, .forward = 187 * mm, .up = -177 * mm},
             .barrel = {0, 866, -500},
             .elbow_hint = {.right = 485 * mm, .forward = -113 * mm, .up = -229 * mm}},
            {.grip = {.right = 140 * mm, .forward = 250 * mm, .up = -60 * mm},
             .barrel = {0, 1000, 0},
             .elbow_hint = {.right = 485 * mm, .forward = -50 * mm, .up = -250 * mm}},
            {.grip = {.right = 140 * mm, .forward = 247 * mm, .up = 73 * mm},
             .barrel = {0, 866, 500},
             .elbow_hint = {.right = 485 * mm, .forward = 16 * mm, .up = -254 * mm}},
            {.grip = {.right = 140 * mm, .forward = 177 * mm, .up = 187 * mm},
             .barrel = {0, 500, 866},
             .elbow_hint = {.right = 485 * mm, .forward = 82 * mm, .up = -242 * mm}},
            {.grip = {.right = 140 * mm, .forward = 64 * mm, .up = 249 * mm},
             .barrel = {0, 18, 1000},
             .elbow_hint = {.right = 485 * mm, .forward = 140 * mm, .up = -213 * mm}},
        }},
        HoldCurve{{
            {.grip = {.right = 140 * mm, .forward = -56 * mm, .up = -221 * mm},
             .barrel = {0, 18, -1000},
             .elbow_hint = {.right = 485 * mm, .forward = -211 * mm, .up = -143 * mm}},
            {.grip = {.right = 140 * mm, .forward = 58 * mm, .up = -221 * mm},
             .barrel = {0, 500, -866},
             .elbow_hint = {.right = 485 * mm, .forward = -168 * mm, .up = -192 * mm}},
            {.grip = {.right = 140 * mm, .forward = 161 * mm, .up = -162 * mm},
             .barrel = {0, 866, -500},
             .elbow_hint = {.right = 485 * mm, .forward = -113 * mm, .up = -229 * mm}},
            {.grip = {.right = 140 * mm, .forward = 220 * mm, .up = -60 * mm},
             .barrel = {0, 1000, 0},
             .elbow_hint = {.right = 485 * mm, .forward = -50 * mm, .up = -250 * mm}},
            {.grip = {.right = 140 * mm, .forward = 221 * mm, .up = 58 * mm},
             .barrel = {0, 866, 500},
             .elbow_hint = {.right = 485 * mm, .forward = 16 * mm, .up = -254 * mm}},
            {.grip = {.right = 140 * mm, .forward = 162 * mm, .up = 161 * mm},
             .barrel = {0, 500, 866},
             .elbow_hint = {.right = 485 * mm, .forward = 82 * mm, .up = -242 * mm}},
            {.grip = {.right = 140 * mm, .forward = 64 * mm, .up = 219 * mm},
             .barrel = {0, 18, 1000},
             .elbow_hint = {.right = 485 * mm, .forward = 140 * mm, .up = -213 * mm}},
        }},
        HoldCurve{{
            {.grip = {.right = -260 * mm, .forward = 221 * mm, .up = -56 * mm},
             .barrel = {0, 18, -1000},
             .elbow_hint = {.right = -485 * mm, .forward = -211 * mm, .up = -143 * mm}},
            {.grip = {.right = -260 * mm, .forward = 221 * mm, .up = 58 * mm},
             .barrel = {0, 500, -866},
             .elbow_hint = {.right = -485 * mm, .forward = -168 * mm, .up = -192 * mm}},
            {.grip = {.right = -260 * mm, .forward = 162 * mm, .up = 161 * mm},
             .barrel = {0, 866, -500},
             .elbow_hint = {.right = -485 * mm, .forward = -113 * mm, .up = -229 * mm}},
            {.grip = {.right = -260 * mm, .forward = 60 * mm, .up = 220 * mm},
             .barrel = {0, 1000, 0},
             .elbow_hint = {.right = -485 * mm, .forward = -50 * mm, .up = -250 * mm}},
            {.grip = {.right = -260 * mm, .forward = -58 * mm, .up = 221 * mm},
             .barrel = {0, 866, 500},
             .elbow_hint = {.right = -485 * mm, .forward = 16 * mm, .up = -254 * mm}},
            {.grip = {.right = -260 * mm, .forward = -161 * mm, .up = 162 * mm},
             .barrel = {0, 500, 866},
             .elbow_hint = {.right = -485 * mm, .forward = 82 * mm, .up = -242 * mm}},
            {.grip = {.right = -260 * mm, .forward = -219 * mm, .up = 64 * mm},
             .barrel = {0, 18, 1000},
             .elbow_hint = {.right = -485 * mm, .forward = 140 * mm, .up = -213 * mm}},
        }},
        HoldCurve{{
            {.grip = {.right = 250 * mm, .forward = 240 * mm, .up = 4 * mm},
             .barrel = {0, 18, -1000},
             .elbow_hint = {.right = 485 * mm, .forward = -211 * mm, .up = -143 * mm}},
            {.grip = {.right = 250 * mm, .forward = 208 * mm, .up = 120 * mm},
             .barrel = {0, 500, -866},
             .elbow_hint = {.right = 485 * mm, .forward = -168 * mm, .up = -192 * mm}},
            {.grip = {.right = 250 * mm, .forward = 120 * mm, .up = 208 * mm},
             .barrel = {0, 866, -500},
             .elbow_hint = {.right = 485 * mm, .forward = -113 * mm, .up = -229 * mm}},
            {.grip = {.right = 250 * mm, .forward = 0 * mm, .up = 240 * mm},
             .barrel = {0, 1000, 0},
             .elbow_hint = {.right = 485 * mm, .forward = -50 * mm, .up = -250 * mm}},
            {.grip = {.right = 250 * mm, .forward = -120 * mm, .up = 208 * mm},
             .barrel = {0, 866, 500},
             .elbow_hint = {.right = 485 * mm, .forward = 16 * mm, .up = -254 * mm}},
            {.grip = {.right = 250 * mm, .forward = -208 * mm, .up = 120 * mm},
             .barrel = {0, 500, 866},
             .elbow_hint = {.right = 485 * mm, .forward = 82 * mm, .up = -242 * mm}},
            {.grip = {.right = 250 * mm, .forward = -240 * mm, .up = 4 * mm},
             .barrel = {0, 18, 1000},
             .elbow_hint = {.right = 485 * mm, .forward = 140 * mm, .up = -213 * mm}},
        }},
    }},
    std::array<HoldCurve, k_hold_class_count>{{
        HoldCurve{{
            {.grip = {.right = 150 * mm, .forward = -9 * mm, .up = -345 * mm},
             .barrel = {0, 18, -1000},
             .elbow_hint = {.right = 510 * mm, .forward = -211 * mm, .up = -143 * mm}},
            {.grip = {.right = 150 * mm, .forward = 160 * mm, .up = -306 * mm},
             .barrel = {0, 500, -866},
             .elbow_hint = {.right = 510 * mm, .forward = -168 * mm, .up = -192 * mm}},
            {.grip = {.right = 150 * mm, .forward = 291 * mm, .up = -185 * mm},
             .barrel = {0, 866, -500},
             .elbow_hint = {.right = 510 * mm, .forward = -113 * mm, .up = -229 * mm}},
            {.grip = {.right = 150 * mm, .forward = 345 * mm, .up = -15 * mm},
             .barrel = {0, 1000, 0},
             .elbow_hint = {.right = 510 * mm, .forward = -50 * mm, .up = -250 * mm}},
            {.grip = {.right = 150 * mm, .forward = 306 * mm, .up = 160 * mm},
             .barrel = {0, 866, 500},
             .elbow_hint = {.right = 510 * mm, .forward = 16 * mm, .up = -254 * mm}},
            {.grip = {.right = 150 * mm, .forward = 185 * mm, .up = 291 * mm},
             .barrel = {0, 500, 866},
             .elbow_hint = {.right = 510 * mm, .forward = 82 * mm, .up = -242 * mm}},
            {.grip = {.right = 150 * mm, .forward = 21 * mm, .up = 345 * mm},
             .barrel = {0, 18, 1000},
             .elbow_hint = {.right = 510 * mm, .forward = 140 * mm, .up = -213 * mm}},
        }},
        HoldCurve{{
            {.grip = {.right = 170 * mm, .forward = -35 * mm, .up = -271 * mm},
             .barrel = {0, 18, -1000},
             .elbow_hint = {.right = 510 * mm, .forward = -211 * mm, .up = -143 * mm}},
            {.grip = {.right = 170 * mm, .forward = 100 * mm, .up = -254 * mm},
             .barrel = {0, 500, -866},
             .elbow_hint = {.right = 510 * mm, .forward = -168 * mm, .up = -192 * mm}},
            {.grip = {.right = 170 * mm, .forward = 214 * mm, .up = -170 * mm},
             .barrel = {0, 866, -500},
             .elbow_hint = {.right = 510 * mm, .forward = -113 * mm, .up = -229 * mm}},
            {.grip = {.right = 170 * mm, .forward = 270 * mm, .up = -40 * mm},
             .barrel = {0, 1000, 0},
             .elbow_hint = {.right = 510 * mm, .forward = -50 * mm, .up = -250 * mm}},
            {.grip = {.right = 170 * mm, .forward = 254 * mm, .up = 100 * mm},
             .barrel = {0, 866, 500},
             .elbow_hint = {.right = 510 * mm, .forward = 16 * mm, .up = -254 * mm}},
            {.grip = {.right = 170 * mm, .forward = 170 * mm, .up = 214 * mm},
             .barrel = {0, 500, 866},
             .elbow_hint = {.right = 510 * mm, .forward = 82 * mm, .up = -242 * mm}},
            {.grip = {.right = 170 * mm, .forward = 45 * mm, .up = 269 * mm},
             .barrel = {0, 18, 1000},
             .elbow_hint = {.right = 510 * mm, .forward = 140 * mm, .up = -213 * mm}},
        }},
        HoldCurve{{
            {.grip = {.right = 170 * mm, .forward = -36 * mm, .up = -241 * mm},
             .barrel = {0, 18, -1000},
             .elbow_hint = {.right = 510 * mm, .forward = -211 * mm, .up = -143 * mm}},
            {.grip = {.right = 170 * mm, .forward = 85 * mm, .up = -228 * mm},
             .barrel = {0, 500, -866},
             .elbow_hint = {.right = 510 * mm, .forward = -168 * mm, .up = -192 * mm}},
            {.grip = {.right = 170 * mm, .forward = 188 * mm, .up = -155 * mm},
             .barrel = {0, 866, -500},
             .elbow_hint = {.right = 510 * mm, .forward = -113 * mm, .up = -229 * mm}},
            {.grip = {.right = 170 * mm, .forward = 240 * mm, .up = -40 * mm},
             .barrel = {0, 1000, 0},
             .elbow_hint = {.right = 510 * mm, .forward = -50 * mm, .up = -250 * mm}},
            {.grip = {.right = 170 * mm, .forward = 228 * mm, .up = 85 * mm},
             .barrel = {0, 866, 500},
             .elbow_hint = {.right = 510 * mm, .forward = 16 * mm, .up = -254 * mm}},
            {.grip = {.right = 170 * mm, .forward = 155 * mm, .up = 188 * mm},
             .barrel = {0, 500, 866},
             .elbow_hint = {.right = 510 * mm, .forward = 82 * mm, .up = -242 * mm}},
            {.grip = {.right = 170 * mm, .forward = 44 * mm, .up = 239 * mm},
             .barrel = {0, 18, 1000},
             .elbow_hint = {.right = 510 * mm, .forward = 140 * mm, .up = -213 * mm}},
        }},
        HoldCurve{{
            {.grip = {.right = -300 * mm, .forward = 261 * mm, .up = -55 * mm},
             .barrel = {0, 18, -1000},
             .elbow_hint = {.right = -510 * mm, .forward = -211 * mm, .up = -143 * mm}},
            {.grip = {.right = -300 * mm, .forward = 255 * mm, .up = 78 * mm},
             .barrel = {0, 500, -866},
             .elbow_hint = {.right = -510 * mm, .forward = -168 * mm, .up = -192 * mm}},
            {.grip = {.right = -300 * mm, .forward = 182 * mm, .up = 195 * mm},
             .barrel = {0, 866, -500},
             .elbow_hint = {.right = -510 * mm, .forward = -113 * mm, .up = -229 * mm}},
            {.grip = {.right = -300 * mm, .forward = 60 * mm, .up = 260 * mm},
             .barrel = {0, 1000, 0},
             .elbow_hint = {.right = -510 * mm, .forward = -50 * mm, .up = -250 * mm}},
            {.grip = {.right = -300 * mm, .forward = -78 * mm, .up = 255 * mm},
             .barrel = {0, 866, 500},
             .elbow_hint = {.right = -510 * mm, .forward = 16 * mm, .up = -254 * mm}},
            {.grip = {.right = -300 * mm, .forward = -195 * mm, .up = 182 * mm},
             .barrel = {0, 500, 866},
             .elbow_hint = {.right = -510 * mm, .forward = 82 * mm, .up = -242 * mm}},
            {.grip = {.right = -300 * mm, .forward = -259 * mm, .up = 65 * mm},
             .barrel = {0, 18, 1000},
             .elbow_hint = {.right = -510 * mm, .forward = 140 * mm, .up = -213 * mm}},
        }},
        HoldCurve{{
            {.grip = {.right = 300 * mm, .forward = 260 * mm, .up = 5 * mm},
             .barrel = {0, 18, -1000},
             .elbow_hint = {.right = 510 * mm, .forward = -211 * mm, .up = -143 * mm}},
            {.grip = {.right = 300 * mm, .forward = 225 * mm, .up = 130 * mm},
             .barrel = {0, 500, -866},
             .elbow_hint = {.right = 510 * mm, .forward = -168 * mm, .up = -192 * mm}},
            {.grip = {.right = 300 * mm, .forward = 130 * mm, .up = 225 * mm},
             .barrel = {0, 866, -500},
             .elbow_hint = {.right = 510 * mm, .forward = -113 * mm, .up = -229 * mm}},
            {.grip = {.right = 300 * mm, .forward = 0 * mm, .up = 260 * mm},
             .barrel = {0, 1000, 0},
             .elbow_hint = {.right = 510 * mm, .forward = -50 * mm, .up = -250 * mm}},
            {.grip = {.right = 300 * mm, .forward = -130 * mm, .up = 225 * mm},
             .barrel = {0, 866, 500},
             .elbow_hint = {.right = 510 * mm, .forward = 16 * mm, .up = -254 * mm}},
            {.grip = {.right = 300 * mm, .forward = -225 * mm, .up = 130 * mm},
             .barrel = {0, 500, 866},
             .elbow_hint = {.right = 510 * mm, .forward = 82 * mm, .up = -242 * mm}},
            {.grip = {.right = 300 * mm, .forward = -260 * mm, .up = 5 * mm},
             .barrel = {0, 18, 1000},
             .elbow_hint = {.right = 510 * mm, .forward = 140 * mm, .up = -213 * mm}},
        }},
    }},
}};

/// \brief The keys of `suit`'s curve for `cls`: `k_hold_curves[suit][cls]`, one key per
///   `k_hold_key_pitches_deg` entry. Pure.
/// \pre `suit` valid; `cls != HoldClass::k_count`.
[[nodiscard]] constexpr HoldCurve const& holdCurve(suit::SuitType suit, HoldClass cls) {
    return k_hold_curves[static_cast<std::size_t>(suit)][static_cast<std::size_t>(cls)];
}

/// \brief One interpolated hold in the hold frame: `grip_mm` and `elbow_hint_mm` in mm, `barrel`
///   a unit vector, each as `(right, forward, up)` in `x`, `y`, `z`.
struct HoldSample {
    Vec3<double> grip_mm;
    Vec3<double> barrel;
    Vec3<double> elbow_hint_mm;
};

/// \brief The hold of `curve` at aim elevation `pitch_deg` (degrees).
/// \detail With `p = clamp(pitch_deg, -89, 89)` and `i` the largest key index below the last with
///   `k_hold_key_pitches_deg[i] <= p`, `t = (p - P_i) / (P_{i+1} - P_i)` (`P` the key pitches):
///   `grip_mm = (1 - t) * g_i + t * g_{i+1}` and `elbow_hint_mm` the same (exactly the key's values
///   at a key pitch, `t` 0 or 1), `barrel` the normalised `(1 - t) * b_i + t * b_{i+1}` of the
///   stored thousandths (so the key's own direction normalised at a key pitch, and unit
///   everywhere). Continuous in `pitch_deg`; constant below -89 and above +89. Pure.
/// \pre no two consecutive keys' barrels point in opposite directions (their blend never
///   vanishes; true of every shipped row).
[[nodiscard]] inline HoldSample holdAt(HoldCurve const& curve, double pitch_deg) {
    double const p = std::clamp(pitch_deg, static_cast<double>(k_hold_key_pitches_deg.front()),
                                static_cast<double>(k_hold_key_pitches_deg.back()));
    std::size_t i = 0;
    while (i + 2 < k_hold_key_count && static_cast<double>(k_hold_key_pitches_deg[i + 1]) <= p) {
        ++i;
    }
    double const low = static_cast<double>(k_hold_key_pitches_deg[i]);
    double const high = static_cast<double>(k_hold_key_pitches_deg[i + 1]);
    double const t = (p - low) / (high - low);
    auto const offset = [](FrameOffsetMm o) {
        return Vec3<double>{static_cast<double>(o.right.numerical_value_in(mm)),
                            static_cast<double>(o.forward.numerical_value_in(mm)),
                            static_cast<double>(o.up.numerical_value_in(mm))};
    };
    auto const direction = [](DirectionMilli d) {
        return Vec3<double>{static_cast<double>(d.right), static_cast<double>(d.forward),
                            static_cast<double>(d.up)};
    };
    HoldKey const& a = curve[i];
    HoldKey const& b = curve[i + 1];
    Vec3<double> const barrel = direction(a.barrel) * (1.0 - t) + direction(b.barrel) * t;
    return HoldSample{.grip_mm = offset(a.grip) * (1.0 - t) + offset(b.grip) * t,
                      .barrel = barrel * (1.0 / magnitude(barrel)),
                      .elbow_hint_mm = offset(a.elbow_hint) * (1.0 - t) + offset(b.elbow_hint) * t};
}

/// \brief The hold of `suit`/`cls` at aim elevation `pitch_deg` (degrees): `holdAt(holdCurve(suit,
///   cls), pitch_deg)`, so it depends on `suit` and `cls` only through `holdCurve`. Pure.
/// \pre `suit` valid; `cls != HoldClass::k_count`.
[[nodiscard]] inline HoldSample holdAt(suit::SuitType suit, HoldClass cls, double pitch_deg) {
    return holdAt(holdCurve(suit, cls), pitch_deg);
}

/// \brief Which view rule a residual relaxes: `k_cover` the cover above 0.30, `k_gun` the gun's
///   share below 0.01.
enum class HoldResidualKind : U8 { k_cover, k_gun };

/// \brief One accepted view-cover residual: `suit`, hold class `cls`, gun `weapon` at view pitch
///   `pitch_deg` (whole degrees) breaks `kind`'s rule; `value` the measured cover or gun share
///   (`viewCover` of animation/view_cover.hpp) of that sample.
struct HoldCoverResidual {
    suit::SuitType suit;
    HoldClass cls;
    weapon::WeaponType weapon;
    std::int16_t pitch_deg;
    HoldResidualKind kind;
    double value;
};

/// \brief The residuals `search --hold` could not remove within its budget, outside the strict
///   bands (hand-held guns' cover at view pitches below -30 or above +30 and their gun share below
///   -30; the shoulder guns' cover outside -10..+10). Every other sample of the matrix keeps cover
///   <= 0.30 and, inside its band, gun share >= 0.01.
inline constexpr std::array<HoldCoverResidual, 0> k_hold_cover_residuals{};

}  // namespace modelling
}  // namespace unbound
