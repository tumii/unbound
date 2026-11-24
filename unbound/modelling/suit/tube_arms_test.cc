// modelling/suit/tube_arms.hpp: which suits have which tubes, the shared and mirrored switch keys,
// the documented key directions and the relations between the keys, and the attach points.
#include "unbound/modelling/suit/tube_arms.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <utility>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

namespace unbound {
namespace {

constexpr std::array k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                             suit::SuitType::k_heavy};
constexpr std::array k_slots{StowSlot::k_small, StowSlot::k_medium};
constexpr std::array k_sides{TubeSide::k_right, TubeSide::k_left};
// A gun both stow slots hold.
constexpr weapon::WeaponType k_gun = weapon::WeaponType::k_pistol;

std::string label(suit::SuitType suit, StowSlot slot) {
    return "suit " + std::to_string(static_cast<int>(suit)) + " slot " +
           std::to_string(static_cast<int>(slot));
}

bool isLightMedium(suit::SuitType suit, StowSlot slot) {
    return suit == suit::SuitType::k_light && slot == StowSlot::k_medium;
}

double lengthOf(DirectionMilli d) {
    return std::sqrt(double(d.right) * d.right + double(d.forward) * d.forward +
                     double(d.up) * d.up);
}

double dotOf(DirectionMilli a, DirectionMilli b) {
    return double(a.right) * b.right + double(a.forward) * b.forward + double(a.up) * b.up;
}

void expectUnitAndOrthogonal(GunKey const& key, char const* name) {
    EXPECT_NEAR(lengthOf(key.forward), 1000.0, 1.0) << name;
    EXPECT_NEAR(lengthOf(key.up), 1000.0, 1.0) << name;
    EXPECT_NEAR(dotOf(key.forward, key.up), 0.0, 1000.0) << name;  // within 1/1000 of 1000^2
}

TEST(TubeArmTest, IsNulloptExactlyForTheLightsMediumSlot) {
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            SCOPED_TRACE(label(suit, slot));
            for (TubeSide const side : k_sides) {
                EXPECT_EQ(tubeArm(suit, slot, side).has_value(), !isLightMedium(suit, slot));
            }
            EXPECT_EQ(tubeSwitchKeys(suit, slot, k_gun).has_value(), !isLightMedium(suit, slot));
        }
    }
}

TEST(TubeArmTest, TheLeftTubeIsTheRightTubesMirrorImage) {
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            if (isLightMedium(suit, slot)) continue;
            SCOPED_TRACE(label(suit, slot));
            TubeArmGeometry const r = *tubeArm(suit, slot, TubeSide::k_right);
            TubeArmGeometry const l = *tubeArm(suit, slot, TubeSide::k_left);
            EXPECT_EQ(l.base, mirroredAcrossRight(r.base));
            EXPECT_EQ(l.rest_end, mirroredAcrossRight(r.rest_end));
            EXPECT_EQ(l.base_tangent, mirroredDirection(r.base_tangent));
            EXPECT_EQ(l.radius, r.radius);
            EXPECT_EQ(l.base_flatten, r.base_flatten);
            EXPECT_GT(r.radius, 0 * mm);
            EXPECT_GT(r.base.right, 0 * mm) << "the right tube roots right of the spine";
            EXPECT_NEAR(lengthOf(r.base_tangent), 1000.0, 1.0);
        }
    }
}

// Every weapon type (`k_none` excluded): the stow rule holds for every weapon type.
template <typename F>
void forEveryWeapon(F const& f) {
    for (int i = static_cast<int>(weapon::WeaponType::k_none) + 1;
         i < static_cast<int>(weapon::WeaponType::k_count); ++i) {
        SCOPED_TRACE(i);
        f(static_cast<weapon::WeaponType>(i));
    }
}

void expectEqualButHeight(TubeArmGeometry const& got, TubeArmGeometry const& row) {
    EXPECT_EQ(got.base.right, row.base.right);
    EXPECT_EQ(got.base.forward, row.base.forward);
    EXPECT_EQ(got.rest_end.right, row.rest_end.right);
    EXPECT_EQ(got.rest_end.forward, row.rest_end.forward);
    EXPECT_EQ(got.base_tangent, row.base_tangent);
    EXPECT_EQ(got.radius, row.radius);
    EXPECT_EQ(got.base_flatten, row.base_flatten);
}

TEST(TubeArmForTest, WithNoStowedGunIsTubeArmAndNulloptExactlyWhereTubeArmIs) {
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            SCOPED_TRACE(label(suit, slot));
            for (TubeSide const side : k_sides) {
                EXPECT_EQ(tubeArmFor(suit, slot, side, weapon::WeaponType::k_none),
                          tubeArm(suit, slot, side));
                forEveryWeapon([&](weapon::WeaponType gun) {
                    EXPECT_EQ(tubeArmFor(suit, slot, side, gun).has_value(),
                              !isLightMedium(suit, slot));
                });
            }
        }
    }
}

TEST(TubeArmForTest, TheSlimmestGunGivesTubeArmOnEveryRow) {
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            if (isLightMedium(suit, slot)) continue;
            SCOPED_TRACE(label(suit, slot));
            for (TubeSide const side : k_sides) {
                EXPECT_EQ(tubeArmFor(suit, slot, side, weapon::WeaponType::k_grenade_launcher_s),
                          tubeArm(suit, slot, side));
            }
        }
    }
}

// Medium slot: root and rest end at the gun's stowed centre; small slot: at the larger of that
// centre and the row's height (the row is a floor). Every other field is the row's.
TEST(TubeArmForTest, RootsAtTheStowedCentreAndOnSmallSlotsNeverBelowTheRow) {
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            if (isLightMedium(suit, slot)) continue;
            SCOPED_TRACE(label(suit, slot));
            for (TubeSide const side : k_sides) {
                TubeArmGeometry const row = *tubeArm(suit, slot, side);
                forEveryWeapon([&](weapon::WeaponType gun) {
                    TubeArmGeometry const g = *tubeArmFor(suit, slot, side, gun);
                    MilliMeterI32 const centre = tubeStowKey(suit, slot, gun)->anchor.up;
                    expectEqualButHeight(g, row);
                    EXPECT_EQ(g.rest_end.up, g.base.up);
                    if (slot == StowSlot::k_medium) {
                        EXPECT_EQ(g.base.up, centre);
                    } else {
                        EXPECT_GE(g.base.up, centre);
                        EXPECT_GE(g.base.up, row.base.up);
                        EXPECT_TRUE(g.base.up == centre || g.base.up == row.base.up);
                    }
                });
            }
        }
    }
}

// Both small-slot classes exist: a gun stowed above the row roots at its centre, and the heavy
// small row lifts `grenade_launcher_s` (its centre below the row) to the row.
TEST(TubeArmForTest, OnSmallSlotsAGunAboveTheRowRootsAtItsCentreOneBelowAtTheRow) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(label(suit, StowSlot::k_small));
        MilliMeterI32 const row = tubeArm(suit, StowSlot::k_small, TubeSide::k_right)->base.up;
        bool some_above = false;
        forEveryWeapon([&](weapon::WeaponType gun) {
            MilliMeterI32 const centre = tubeStowKey(suit, StowSlot::k_small, gun)->anchor.up;
            if (centre <= row) return;
            some_above = true;
            EXPECT_EQ(tubeArmFor(suit, StowSlot::k_small, TubeSide::k_right, gun)->base.up, centre);
        });
        EXPECT_TRUE(some_above);
    }
    constexpr weapon::WeaponType k_slim = weapon::WeaponType::k_grenade_launcher_s;
    MilliMeterI32 const row =
        tubeArm(suit::SuitType::k_heavy, StowSlot::k_small, TubeSide::k_right)->base.up;
    MilliMeterI32 const centre =
        tubeStowKey(suit::SuitType::k_heavy, StowSlot::k_small, k_slim)->anchor.up;
    EXPECT_LT(centre, row);
    EXPECT_EQ(
        tubeArmFor(suit::SuitType::k_heavy, StowSlot::k_small, TubeSide::k_right, k_slim)->base.up,
        row);
}

TEST(TubeArmForTest, TheLeftTubeMirrorsTheRightForEveryGun) {
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            if (isLightMedium(suit, slot)) continue;
            SCOPED_TRACE(label(suit, slot));
            forEveryWeapon([&](weapon::WeaponType gun) {
                TubeArmGeometry const r = *tubeArmFor(suit, slot, TubeSide::k_right, gun);
                TubeArmGeometry const l = *tubeArmFor(suit, slot, TubeSide::k_left, gun);
                EXPECT_EQ(l.base, mirroredAcrossRight(r.base));
                EXPECT_EQ(l.rest_end, mirroredAcrossRight(r.rest_end));
                EXPECT_EQ(l.base_tangent, mirroredDirection(r.base_tangent));
            });
        }
    }
}

// The drawn torso's half width at `up` per `TubeArmGeometry`'s rule: the outermost `right` (any
// `forward`) inside a yoke, chest, abdomen or pelvis part, plus `inflation / 2`. Sampled on a
// 0.25 mm `right` and 1 mm `forward` grid, so at or below the exact value by at most a step.
double drawnTorsoHalfWidthMm(suit::SuitType suit, double up) {
    double best = 0.0;
    for (BodyPart const& part : suitCoreBody(suit)) {
        if (part.kind != BodyPartKind::k_yoke && part.kind != BodyPartKind::k_chest &&
            part.kind != BodyPartKind::k_abdomen && part.kind != BodyPartKind::k_pelvis) {
            continue;
        }
        for (double f = -600.0; f <= 600.0; f += 1.0) {
            for (double r = 600.0; r > best; r -= 0.25) {
                if (bodyPartOutsideMm(part, r, f, up) <= 0.0) {
                    best = r;
                    break;
                }
            }
        }
    }
    return best + (suitGeometry(suit).body_proportions.inflation / 2).numerical_value_in(mm);
}

// The free tube's rest end: the root moved straight out to its side (same forward and up), to the
// drawn torso's half width less the radius: the chest silhouette on the medium slots, the largest
// multiple of 5 within the drawn waist parts on the small slots.
TEST(TubeArmTest, TheRestEndIsTheRootMovedOutToTheDrawnTorsosEdgeLessTheRadius) {
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            if (isLightMedium(suit, slot)) continue;
            SCOPED_TRACE(label(suit, slot));
            TubeArmGeometry const g = *tubeArm(suit, slot, TubeSide::k_right);
            EXPECT_EQ(g.rest_end.forward, g.base.forward);
            EXPECT_EQ(g.rest_end.up, g.base.up);
            EXPECT_GT(g.rest_end.right, g.base.right) << "out along the root tangent";
            if (slot == StowSlot::k_medium) {
                EXPECT_EQ(g.rest_end.right,
                          bodySilhouette(suitGeometry(suit).body_proportions).chest - g.radius);
                continue;
            }
            double const w = drawnTorsoHalfWidthMm(suit, g.base.up.numerical_value_in(mm));
            double const tip = (g.rest_end.right + g.radius).numerical_value_in(mm);
            EXPECT_EQ(g.rest_end.right.numerical_value_in(mm) % 5, 0);
            EXPECT_LE(tip, w + 0.25) << "inside the drawn outline";
            EXPECT_GT(tip + 5.0, w) << "the largest multiple of 5";
        }
    }
}

// Criterion 8: both slots of a suit share the hand-over and take-over keys.
TEST(TubeSwitchKeysTest, BothSlotsOfASuitShareTheHandOverAndTakeOverKeys) {
    for (suit::SuitType const suit : {suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        TubeSwitchKeys const small = *tubeSwitchKeys(suit, StowSlot::k_small, k_gun);
        TubeSwitchKeys const medium = *tubeSwitchKeys(suit, StowSlot::k_medium, k_gun);
        EXPECT_EQ(small.hand_over, medium.hand_over);
        EXPECT_EQ(small.take_over, medium.take_over);
        EXPECT_EQ(small.hand_back, medium.hand_back);
    }
}

TEST(TubeSwitchKeysTest, EqualTubeSwitchKeysOfTheSuitsRow) {
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            if (isLightMedium(suit, slot)) continue;
            EXPECT_EQ(
                *tubeSwitchKeys(suit, slot, k_gun),
                tubeSwitchKeysOf(k_tube_rows[static_cast<std::size_t>(suit)], suit, slot, k_gun))
                << label(suit, slot);
        }
    }
}

// Criterion 8: hand_back is hand_over mirrored with the barrel up and the grip still back.
TEST(TubeSwitchKeysTest, HandBackMirrorsHandOverWithTheBarrelUp) {
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            if (isLightMedium(suit, slot)) continue;
            SCOPED_TRACE(label(suit, slot));
            TubeSwitchKeys const k = *tubeSwitchKeys(suit, slot, k_gun);
            EXPECT_EQ(k.hand_back.forward,
                      reversedDirection(mirroredDirection(k.hand_over.forward)));
            EXPECT_EQ(k.hand_back.up, mirroredDirection(k.hand_over.up));
            EXPECT_GT(k.hand_back.forward.up, 0) << "barrel up";
            EXPECT_LT(k.hand_over.forward.up, 0) << "barrel down";
            EXPECT_LT(k.hand_back.anchor.right, 0 * mm) << "beside the left hip";
        }
    }
}

// The shortest and the longest folded gun (by h.forward) the tubes stow in either slot; the keys
// depend on the weapon only through `h`, so both are asked of every slot (the guns of one slot may
// all fold to one length).
std::pair<weapon::WeaponType, weapon::WeaponType> shortAndLongGunOf(StowSlot /*slot*/) {
    std::optional<weapon::WeaponType> lo;
    std::optional<weapon::WeaponType> hi;
    for (int i = 0; i < static_cast<int>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (!tubeStowSlot(weapon::category(w)).has_value()) continue;
        MilliMeterI32 const f = weaponFoldedHalfExtents(w).forward;
        if (!lo || f < weaponFoldedHalfExtents(*lo).forward) lo = w;
        if (!hi || f > weaponFoldedHalfExtents(*hi).forward) hi = w;
    }
    return {*lo, *hi};
}

FrameOffsetMm handBackMuzzleOf(TubeSwitchKeys const& k, weapon::WeaponType gun) {
    FrameOffsetMm muzzle = k.hand_back.anchor;
    muzzle.up = muzzle.up + (2 * weaponFoldedHalfExtents(gun).forward);
    return muzzle;
}

// The hand_back anchor is the mirrored hand_over anchor moved by (-k_tube_hand_back_out, 0,
// -2 h.forward): its muzzle face centre at the hand_over anchor's height, further left.
TEST(TubeSwitchKeysTest, HandBackHangsBelowItsMuzzleFurtherOutThanTheMirroredHandOver) {
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            if (isLightMedium(suit, slot)) continue;
            auto const [short_gun, long_gun] = shortAndLongGunOf(slot);
            for (weapon::WeaponType const gun : {short_gun, long_gun}) {
                SCOPED_TRACE(label(suit, slot) + " gun " + std::to_string(static_cast<int>(gun)));
                TubeSwitchKeys const k = *tubeSwitchKeys(suit, slot, gun);
                FrameOffsetMm const mirrored = mirroredAcrossRight(k.hand_over.anchor);
                MilliMeterI32 const hf = weaponFoldedHalfExtents(gun).forward;
                EXPECT_EQ(k.hand_back.anchor.right, mirrored.right - k_tube_hand_back_out);
                EXPECT_EQ(k.hand_back.anchor.forward, mirrored.forward);
                EXPECT_EQ(k.hand_back.anchor.up, mirrored.up - (2 * hf));
                EXPECT_EQ(handBackMuzzleOf(k, gun).up, k.hand_over.anchor.up);
                EXPECT_LT(k.hand_back.anchor.right, mirrored.right) << "further left";
                EXPECT_GT(k.hand_back.forward.up, 0) << "barrel up";
                EXPECT_EQ(k.hand_back.up, mirroredDirection(k.hand_over.up));
            }
        }
    }
}

// Two guns of different folded length in one slot share the hand_back muzzle face centre; their
// anchors differ only in height, by twice the difference of h.forward.
TEST(TubeSwitchKeysTest, HandBackMuzzleIsTheSameForAShortAndALongGun) {
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            if (isLightMedium(suit, slot)) continue;
            SCOPED_TRACE(label(suit, slot));
            auto const [short_gun, long_gun] = shortAndLongGunOf(slot);
            MilliMeterI32 const d = weaponFoldedHalfExtents(long_gun).forward -
                                    weaponFoldedHalfExtents(short_gun).forward;
            ASSERT_GT(d, 0 * mm) << "the slot holds guns of different folded length";
            TubeSwitchKeys const s = *tubeSwitchKeys(suit, slot, short_gun);
            TubeSwitchKeys const l = *tubeSwitchKeys(suit, slot, long_gun);
            EXPECT_EQ(handBackMuzzleOf(s, short_gun), handBackMuzzleOf(l, long_gun));
            EXPECT_EQ(s.hand_back.anchor.right, l.hand_back.anchor.right);
            EXPECT_EQ(s.hand_back.anchor.forward, l.hand_back.anchor.forward);
            EXPECT_EQ(s.hand_back.anchor.up - l.hand_back.anchor.up, 2 * d);
        }
    }
}

// The same weapon on a suit with both slots gets one hand_back.
TEST(TubeSwitchKeysTest, BothSlotsGiveTheSameHandBackForOneWeapon) {
    for (suit::SuitType const suit : {suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        for (StowSlot const slot : k_slots) {
            auto const [short_gun, long_gun] = shortAndLongGunOf(slot);
            for (weapon::WeaponType const gun : {short_gun, long_gun}) {
                SCOPED_TRACE(label(suit, slot) + " gun " + std::to_string(static_cast<int>(gun)));
                EXPECT_EQ(tubeSwitchKeys(suit, StowSlot::k_small, gun)->hand_back,
                          tubeSwitchKeys(suit, StowSlot::k_medium, gun)->hand_back);
            }
        }
    }
}

TEST(TubeSwitchKeysTest, SwingBackHoldsItsMuzzleOnTheMirroredSwingAnchor) {
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            if (isLightMedium(suit, slot)) continue;
            SCOPED_TRACE(label(suit, slot));
            TubeSwitchKeys const k = *tubeSwitchKeys(suit, slot, k_gun);
            FrameOffsetMm muzzle = k.swing_back.anchor;
            muzzle.forward = muzzle.forward + (2 * weaponFoldedHalfExtents(k_gun).forward);
            EXPECT_EQ(muzzle, mirroredAcrossRight(k.swing.anchor));
            EXPECT_EQ(k.swing_back.forward, (DirectionMilli{0, 1000, 0})) << "barrel forward";
            EXPECT_EQ(k.swing_back.up, (DirectionMilli{0, 0, -1000})) << "grip up";
        }
    }
}

TEST(TubeSwitchKeysTest, EveryKeyDirectionIsUnitWithinAThousandthAndOrthogonal) {
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            if (isLightMedium(suit, slot)) continue;
            SCOPED_TRACE(label(suit, slot));
            TubeSwitchKeys const k = *tubeSwitchKeys(suit, slot, k_gun);
            expectUnitAndOrthogonal(k.stow, "stow");
            expectUnitAndOrthogonal(k.swing, "swing");
            expectUnitAndOrthogonal(k.hand_over, "hand_over");
            expectUnitAndOrthogonal(k.take_over, "take_over");
            expectUnitAndOrthogonal(k.hand_back, "hand_back");
            expectUnitAndOrthogonal(k.swing_back, "swing_back");
        }
    }
}

// The key directions tubeSwitchKeys' \detail states for every row.
TEST(TubeSwitchKeysTest, KeysPointAsDocumented) {
    constexpr DirectionMilli k_back{0, -1000, 0};
    constexpr DirectionMilli k_down{0, 0, -1000};
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            if (isLightMedium(suit, slot)) continue;
            SCOPED_TRACE(label(suit, slot));
            TubeSwitchKeys const k = *tubeSwitchKeys(suit, slot, k_gun);
            EXPECT_EQ(k.stow.forward, (DirectionMilli{-1000, 0, 0})) << "stow barrel left";
            EXPECT_EQ(k.stow.up, (DirectionMilli{0, 1000, 0})) << "grip back";
            EXPECT_EQ(k.swing.forward, k_back);
            EXPECT_EQ(k.swing.up, k_down) << "grip up";
            EXPECT_EQ(k.hand_over.forward, k_down);
            EXPECT_EQ(k.hand_over.up, (DirectionMilli{0, 1000, 0})) << "grip back";
            EXPECT_EQ(k.take_over.forward, (DirectionMilli{-1000, 0, 0})) << "points left";
            EXPECT_EQ(k.take_over.up, (DirectionMilli{0, 0, 1000})) << "grip down";
        }
    }
}

// Where the keys sit relative to each other and the body (k_tube_rows' \detail).
TEST(TubeSwitchKeysTest, KeysSitWhereTheRowsSay) {
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            if (isLightMedium(suit, slot)) continue;
            SCOPED_TRACE(label(suit, slot));
            TubeSwitchKeys const k = *tubeSwitchKeys(suit, slot, k_gun);
            EXPECT_LT(k.stow.anchor.forward, 0 * mm) << "stow behind the body";
            EXPECT_GT(k.swing.anchor.right, k.stow.anchor.right) << "beside the stow's right end";
            EXPECT_GT(k.hand_over.anchor.right, 0 * mm) << "beside the right hip";
            EXPECT_GT(k.take_over.anchor.forward, k.stow.anchor.forward) << "in front of the chest";
            EXPECT_GT(k.take_over.anchor.forward, 0 * mm);
        }
    }
    for (suit::SuitType const suit : {suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        EXPECT_GT(tubeSwitchKeys(suit, StowSlot::k_medium, k_gun)->stow.anchor.up,
                  tubeSwitchKeys(suit, StowSlot::k_small, k_gun)->stow.anchor.up)
            << "medium stows on the upper pack, small on the lower";
    }
}

TEST(TubeStowSlotTest, OnlyTheSmallAndMediumCarriersAreTubeStowed) {
    using C = weapon::WeaponCategoryType;
    EXPECT_EQ(tubeStowSlot(C::k_small), StowSlot::k_small);
    EXPECT_EQ(tubeStowSlot(C::k_medium), StowSlot::k_medium);
    for (C const c : {C::k_none, C::k_side_arm, C::k_large, C::k_arm, C::k_melee}) {
        EXPECT_FALSE(tubeStowSlot(c).has_value()) << static_cast<int>(c);
    }
}

TEST(TubeAttachTest, RearAttachIsTheRearFaceCentreAndFrontAttachIsOnTheTopFace) {
    for (int i = static_cast<int>(weapon::WeaponType::k_pistol);
         i <= static_cast<int>(weapon::WeaponType::k_mortar); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        SCOPED_TRACE(i);
        FrameOffsetMm const h = weaponFoldedHalfExtents(type);
        FrameOffsetMm const rear = tubeRearAttach(type);
        EXPECT_EQ(rear, (FrameOffsetMm{.right = 0 * mm, .forward = -h.forward, .up = 0 * mm}));
        FrameOffsetMm const front = tubeFrontAttach(type);
        EXPECT_EQ(front.right, 0 * mm);
        EXPECT_EQ(front.up, h.up);
        MilliMeterI32 const setback =
            h.forward < k_tube_front_attach_setback ? h.forward : k_tube_front_attach_setback;
        EXPECT_EQ(front.forward, h.forward - setback);
        EXPECT_GE(front.forward, 0 * mm) << "never behind the envelope's centre";
        EXPECT_LE(front.forward, h.forward) << "never past the front face";
    }
}

TEST(TubeStowKeyTest, IsNulloptExactlyForTheLightsMediumSlotAtEveryFloor) {
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            SCOPED_TRACE(label(suit, slot));
            MilliMeterI32 const floor = suitGeometry(suit).stow_floor_up;
            EXPECT_EQ(tubeStowKey(suit, slot, k_gun).has_value(), !isLightMedium(suit, slot));
            EXPECT_EQ(tubeStowKeyAt(suit, slot, k_gun, floor + 40 * mm).has_value(),
                      !isLightMedium(suit, slot));
        }
    }
}

// The vertical and the forward extent of a key's box about its envelope centre, per mille: the sum
// over the box's three axes of |axis component| times the half extent along it.
struct KeyExtent {
    std::int64_t up_milli;
    std::int64_t forward_milli;
};

std::int64_t mmOf(MilliMeterI32 v) { return v.numerical_value_in(mm); }

KeyExtent keyExtent(GunKey const& key, FrameOffsetMm const& h) {
    std::int64_t const fr = key.forward.right, ff = key.forward.forward, fu = key.forward.up;
    std::int64_t const ur = key.up.right, uf = key.up.forward, uu = key.up.up;
    std::int64_t const rf = (fu * ur - fr * uu) / 1000;
    std::int64_t const ru = (fr * uf - ff * ur) / 1000;
    return {std::llabs(ru) * mmOf(h.right) + std::llabs(uu) * mmOf(h.up) +
                std::llabs(fu) * mmOf(h.forward),
            std::llabs(rf) * mmOf(h.right) + std::llabs(uf) * mmOf(h.up) +
                std::llabs(ff) * mmOf(h.forward)};
}

// Barrel left; the face against the pack turned forward and down for a flat launcher; the most
// forward corner k_stow_gap behind the pack's rear; a small stow's lowest corner k_stow_gap above
// the stow floor, each within 1 mm.
TEST(TubeStowKeyTest, LiesAcrossThePackBarrelLeftAndTiltedExactlyWhenFlatWithItsCornersInBand) {
    for (suit::SuitType const suit : k_suits) {
        BodyLandmarks const land = bodyLandmarks(suitGeometry(suit).body_proportions);
        for (StowSlot const slot : k_slots) {
            if (isLightMedium(suit, slot)) continue;
            SCOPED_TRACE(label(suit, slot));
            forEveryWeapon([&](weapon::WeaponType type) {
                GunKey const key = *tubeStowKey(suit, slot, type);
                EXPECT_EQ(key.forward, (DirectionMilli{-1000, 0, 0}));
                if (isFlatStow(type)) {
                    EXPECT_EQ(key.up,
                              (DirectionMilli{0, k_flat_stow_tilt_cos, -k_flat_stow_tilt_sin}));
                } else {
                    EXPECT_EQ(key.up, (DirectionMilli{0, 1000, 0}));
                }
                FrameOffsetMm const h = weaponFoldedHalfExtents(type);
                KeyExtent const e = keyExtent(key, h);
                std::int64_t const front_gap =
                    mmOf(land.backpack_rear - k_stow_gap) -
                    (mmOf(key.anchor.forward) * 1000 + e.forward_milli) / 1000;
                EXPECT_GE(front_gap, 0);
                EXPECT_LE(front_gap, 1);
                EXPECT_EQ(key.anchor.right - h.forward, k_tube_rows[static_cast<std::size_t>(suit)]
                                                            .slots[static_cast<std::size_t>(slot)]
                                                            ->stow_right)
                    << "envelope centre on the row's stow_right";
                if (slot == StowSlot::k_small) {
                    std::int64_t const lowest_milli = mmOf(key.anchor.up) * 1000 - e.up_milli;
                    std::int64_t const above =
                        lowest_milli - mmOf(suitGeometry(suit).stow_floor_up + k_stow_gap) * 1000;
                    EXPECT_GE(above, 0);
                    EXPECT_LE(above, 1000);
                }
            });
        }
    }
}

TEST(TubeStowKeyTest, EveryMediumStowsHighestCornerIsTheLowerOfThePackTopAndTheArmRootBound) {
    for (suit::SuitType const suit : k_suits) {
        if (!tubeStowKey(suit, StowSlot::k_medium, k_gun).has_value()) continue;
        SuitGeometry const& g = suitGeometry(suit);
        BodyLandmarks const land = bodyLandmarks(g.body_proportions);
        MilliMeterI32 const pack_top = land.backpack_top - k_stow_gap;
        MilliMeterI32 const root_low = g.arm.root.up - g.arm.segment_radius - k_stow_arm_root_gap;
        MilliMeterI32 const top = pack_top < root_low ? pack_top : root_low;
        forEveryWeapon([&](weapon::WeaponType type) {
            GunKey const key = *tubeStowKey(suit, StowSlot::k_medium, type);
            std::int64_t const highest_milli =
                mmOf(key.anchor.up) * 1000 + keyExtent(key, weaponFoldedHalfExtents(type)).up_milli;
            std::int64_t const below = mmOf(top) * 1000 - highest_milli;
            EXPECT_GE(below, 0) << "suit " << static_cast<int>(suit);
            EXPECT_LE(below, 1000) << "suit " << static_cast<int>(suit);
        });
    }
}

TEST(IsFlatStowTest, IsTrueForEveryDiscAndShurikenLauncher) {
    using enum weapon::WeaponType;
    for (weapon::WeaponType const w :
         {k_disc_launcher_s, k_disc_launcher_m, k_disc_launcher_l, k_shuriken_launcher_s,
          k_shuriken_launcher_m, k_shuriken_launcher_l}) {
        EXPECT_TRUE(isFlatStow(w)) << static_cast<int>(w);
    }
}

TEST(IsFlatStowTest, IsFalseForOtherKindsAndNone) {
    using enum weapon::WeaponType;
    for (weapon::WeaponType const w :
         {k_chaingun_m, k_grenade_launcher_s, k_impaler_m, k_pistol, k_sword, k_none}) {
        EXPECT_FALSE(isFlatStow(w)) << static_cast<int>(w);
    }
}

// Untilted: the folded half extents; flat: the per-mille tilted extent rounded up to whole mm.
TEST(StowHalfExtentTest, IsTheFoldedExtentUntiltedAndTheTiltedCornerRoundedUpWhenFlat) {
    forEveryWeapon([&](weapon::WeaponType type) {
        SCOPED_TRACE(static_cast<int>(type));
        FrameOffsetMm const h = weaponFoldedHalfExtents(type);
        if (!isFlatStow(type)) {
            EXPECT_EQ(stowHalfHeight(type), h.right);
            EXPECT_EQ(stowHalfDepth(type), h.up);
            return;
        }
        std::int64_t const height_milli =
            mmOf(h.right) * k_flat_stow_tilt_cos + mmOf(h.up) * k_flat_stow_tilt_sin;
        std::int64_t const depth_milli =
            mmOf(h.right) * k_flat_stow_tilt_sin + mmOf(h.up) * k_flat_stow_tilt_cos;
        EXPECT_GE(mmOf(stowHalfHeight(type)) * 1000, height_milli);
        EXPECT_LT(mmOf(stowHalfHeight(type)) * 1000, height_milli + 1000);
        EXPECT_GE(mmOf(stowHalfDepth(type)) * 1000, depth_milli);
        EXPECT_LT(mmOf(stowHalfDepth(type)) * 1000, depth_milli + 1000);
    });
}

TEST(TubeStowKeyTest, EveryWeaponsStowDirectionsAreUnitWithinAThousandthAndOrthogonal) {
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            if (isLightMedium(suit, slot)) continue;
            SCOPED_TRACE(label(suit, slot));
            forEveryWeapon([&](weapon::WeaponType type) {
                SCOPED_TRACE(static_cast<int>(type));
                expectUnitAndOrthogonal(*tubeStowKey(suit, slot, type), "stow");
            });
        }
    }
}

TEST(TubeStowKeyAtTest, AtTheSuitsFloorEqualsTubeStowKeyAndARaisedFloorMovesOnlySmallStowsUp) {
    MilliMeterI32 const d = 37 * mm;
    for (suit::SuitType const suit : k_suits) {
        MilliMeterI32 const floor = suitGeometry(suit).stow_floor_up;
        for (StowSlot const slot : k_slots) {
            if (isLightMedium(suit, slot)) continue;
            SCOPED_TRACE(label(suit, slot));
            forEveryWeapon([&](weapon::WeaponType type) {
                GunKey const base = *tubeStowKey(suit, slot, type);
                EXPECT_EQ(*tubeStowKeyAt(suit, slot, type, floor), base);
                GunKey want = base;
                if (slot == StowSlot::k_small) want.anchor.up = want.anchor.up + d;
                EXPECT_EQ(*tubeStowKeyAt(suit, slot, type, floor + d), want);
            });
        }
    }
}

TEST(TubeSwitchKeysTest, StowIsTubeStowKeyForEveryWeapon) {
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            if (isLightMedium(suit, slot)) continue;
            SCOPED_TRACE(label(suit, slot));
            forEveryWeapon([&](weapon::WeaponType type) {
                EXPECT_EQ(tubeSwitchKeys(suit, slot, type)->stow, *tubeStowKey(suit, slot, type));
            });
        }
    }
}

TEST(TubeAttachTest, MuzzleAttachIsTheMuzzleFaceCentreTheRearAttachsMirror) {
    forEveryWeapon([](weapon::WeaponType type) {
        FrameOffsetMm const h = weaponFoldedHalfExtents(type);
        EXPECT_EQ(tubeMuzzleAttach(type),
                  (FrameOffsetMm{.right = 0 * mm, .forward = h.forward, .up = 0 * mm}));
        EXPECT_EQ(tubeMuzzleAttach(type).forward, -tubeRearAttach(type).forward);
    });
}

// The grip: on the end face at the vertical centre, the ball's rim flush with the top face, for a
// radius below the gun's half depth and one at or above it (the rule still holds).
TEST(TubeGraspOffsetTest, SitsOnTheEndFaceItsRimFlushWithTheTopForAnyRadius) {
    forEveryWeapon([](weapon::WeaponType type) {
        FrameOffsetMm const h = weaponFoldedHalfExtents(type);
        for (MilliMeterI32 const r : {1 * mm, h.up, h.up + 50 * mm}) {
            FrameOffsetMm const right = tubeGraspOffset(type, TubeSide::k_right, r);
            FrameOffsetMm const left = tubeGraspOffset(type, TubeSide::k_left, r);
            EXPECT_EQ(right,
                      (FrameOffsetMm{.right = 0 * mm, .forward = -h.forward, .up = h.up - r}));
            EXPECT_EQ(left, (FrameOffsetMm{
                                .right = right.right, .forward = -right.forward, .up = right.up}))
                << "left is right with forward negated";
        }
    });
}

TEST(TubeGraspOffsetTest, UpFallsOneForOneWithTheRadius) {
    forEveryWeapon([](weapon::WeaponType type) {
        for (TubeSide const side : k_sides) {
            FrameOffsetMm const a = tubeGraspOffset(type, side, 10 * mm);
            FrameOffsetMm const b = tubeGraspOffset(type, side, 27 * mm);
            EXPECT_EQ(a.up - b.up, 17 * mm);
            EXPECT_EQ(a.forward, b.forward);
            EXPECT_EQ(a.right, b.right);
        }
    });
}

}  // namespace
}  // namespace unbound
