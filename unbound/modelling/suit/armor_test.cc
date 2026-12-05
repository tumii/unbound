/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/modelling/suit/armor.hpp"

#include <gtest/gtest.h>

#include <cstddef>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"

// Test contract: armorLayout's static_asserted relations, checked at run time
// for every suit, and its use in a constant expression. No layout number is pinned.
namespace unbound {
namespace {

constexpr suit::SuitType k_suits[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                      suit::SuitType::k_heavy};

// Constant-expression use: the layout of a suit is usable at compile time.
constexpr ArmorLayout k_medium_layout = armorLayout(suit::SuitType::k_medium);
static_assert(k_medium_layout.plate_thickness > 0 * mm);

TEST(ArmorLayoutTest, IsTheTableEntryOfTheSuit) {
    for (suit::SuitType const s : k_suits) {
        EXPECT_EQ(armorLayout(s), k_armor_layouts[static_cast<std::size_t>(s)]);
    }
}

TEST(ArmorLayoutTest, EverySuitsLayoutKeepsThePerSuitRelations) {
    for (suit::SuitType const s : k_suits) {
        SCOPED_TRACE(static_cast<int>(s));
        ArmorLayout const a = armorLayout(s);
        EXPECT_GT(a.plate_thickness, 0 * mm);
        EXPECT_LE(a.chevron_overlap_percent, 50);
        for (U8 const span : {a.neck_chevron_span_percent, a.chest_chevron_span_percent,
                              a.abdomen_top_span_percent, a.abdomen_bottom_span_percent}) {
            EXPECT_GT(span, 0);
            EXPECT_LT(span, 100);
        }
        EXPECT_LE(a.neck_chevron_span_percent, a.chest_chevron_span_percent);
        EXPECT_LE(a.abdomen_bottom_span_percent, a.abdomen_top_span_percent);
        EXPECT_LE(a.abdomen_top_span_percent, a.chest_chevron_span_percent);
        if (a.abdomen_chevrons > 0) EXPECT_GT(a.chest_chevrons, 0);
        EXPECT_GE(a.shoulder_chevrons, 1);
        EXPECT_GE(a.eyes_per_side, 3);
        EXPECT_LE(a.eyes_per_side, 5);
        EXPECT_GE(a.shin_chevrons, 1);
        EXPECT_TRUE(detail::armorLayoutValid(a));
    }
}

TEST(ArmorLayoutTest, ASpanIsValidExactlyStrictlyBetweenZeroAndAHundred) {
    EXPECT_FALSE(detail::spanValid(0));
    EXPECT_TRUE(detail::spanValid(1));
    EXPECT_TRUE(detail::spanValid(99));
    EXPECT_FALSE(detail::spanValid(100));
    EXPECT_FALSE(detail::spanValid(255));
}

TEST(ArmorLayoutTest, ALayoutBreakingAPerSuitClauseIsNotValid) {
    ArmorLayout const medium = armorLayout(suit::SuitType::k_medium);
    ArmorLayout a = medium;
    a.eyes_per_side = 6;
    EXPECT_FALSE(detail::armorLayoutValid(a));
    a = medium;
    a.shin_chevrons = 0;
    EXPECT_FALSE(detail::armorLayoutValid(a));
    a = medium;
    a.chest_chevrons = 0;
    a.abdomen_chevrons = 1;
    EXPECT_FALSE(detail::armorLayoutValid(a));
    a = medium;
    a.neck_chevron_span_percent = static_cast<U8>(a.chest_chevron_span_percent + 1);
    EXPECT_FALSE(detail::armorLayoutValid(a));
    a = medium;
    a.eyes_per_side = 6;
    EXPECT_FALSE(detail::armorLayoutValid(a));
}

TEST(ArmorLayoutTest, UpToFourUpperArmChevronsAreValidAndFiveAreNot) {
    ArmorLayout a = armorLayout(suit::SuitType::k_medium);
    a.upper_arm_chevrons = 0;
    EXPECT_TRUE(detail::armorLayoutValid(a));
    a.upper_arm_chevrons = 4;
    EXPECT_TRUE(detail::armorLayoutValid(a));
    a.upper_arm_chevrons = 5;
    EXPECT_FALSE(detail::armorLayoutValid(a));
}

TEST(ArmorLayoutTest, UpToFourPelvisTassetAndThighChevronsAreValidAndFiveAreNot) {
    ArmorLayout const medium = armorLayout(suit::SuitType::k_medium);
    ASSERT_GT(medium.abdomen_chevrons, 0);
    for (U8 ArmorLayout::* field :
         {&ArmorLayout::pelvis_chevrons, &ArmorLayout::hip_tasset_chevrons,
          &ArmorLayout::thigh_chevrons}) {
        ArmorLayout a = medium;
        a.*field = 0;
        EXPECT_TRUE(detail::armorLayoutValid(a));
        a.*field = 4;
        EXPECT_TRUE(detail::armorLayoutValid(a));
        a.*field = 5;
        EXPECT_FALSE(detail::armorLayoutValid(a));
    }
}

TEST(ArmorLayoutTest, PelvisChevronsAreValidOnlyWithAnAbdomenCascadeToContinue) {
    ArmorLayout a = armorLayout(suit::SuitType::k_medium);
    a.abdomen_chevrons = 0;
    a.pelvis_chevrons = 1;
    EXPECT_FALSE(detail::armorLayoutValid(a));
    a.pelvis_chevrons = 0;
    EXPECT_TRUE(detail::armorLayoutValid(a));
    // The tassets and the thigh chevrons do not continue the cascade.
    a.hip_tasset_chevrons = 2;
    a.thigh_chevrons = 2;
    EXPECT_TRUE(detail::armorLayoutValid(a));
    a.abdomen_chevrons = 1;
    a.pelvis_chevrons = 1;
    EXPECT_TRUE(detail::armorLayoutValid(a));
}

TEST(ArmorLayoutTest, ATassetRearShareIsValidFromOneToAHundred) {
    ArmorLayout a = armorLayout(suit::SuitType::k_medium);
    a.hip_tasset_chevrons = 2;
    a.hip_tasset_rear_percent = 0;
    EXPECT_FALSE(detail::armorLayoutValid(a)) << "0 with a tasset";
    a.hip_tasset_rear_percent = 1;
    EXPECT_TRUE(detail::armorLayoutValid(a));
    a.hip_tasset_rear_percent = 100;
    EXPECT_TRUE(detail::armorLayoutValid(a));
    a.hip_tasset_rear_percent = 101;
    EXPECT_FALSE(detail::armorLayoutValid(a));
}

TEST(ArmorLayoutTest, ARearShareOfZeroIsValidOnlyWithoutATasset) {
    ArmorLayout a = armorLayout(suit::SuitType::k_medium);
    a.hip_tasset_chevrons = 0;
    a.hip_tasset_rear_percent = 0;
    EXPECT_TRUE(detail::armorLayoutValid(a));
    a.hip_tasset_rear_percent = 101;
    EXPECT_FALSE(detail::armorLayoutValid(a)) << "the upper bound holds without a tasset";
}

TEST(ArmorLayoutTest, TheMediumsTassetReachesLessFarBehindThanAhead) {
    ArmorLayout const medium = armorLayout(suit::SuitType::k_medium);
    ASSERT_GT(medium.hip_tasset_chevrons, 0);
    EXPECT_LT(medium.hip_tasset_rear_percent, 70) << "the front half is 70 %";
}

TEST(ArmorLayoutTest, TheLightWearsNoScaleMailNoTorsoChevronsAndFewerShoulderChevrons) {
    ArmorLayout const light = armorLayout(suit::SuitType::k_light);
    EXPECT_FALSE(light.scale_mail);
    EXPECT_EQ(light.chest_chevrons, 0);
    EXPECT_EQ(light.abdomen_chevrons, 0);
    EXPECT_LT(light.shoulder_chevrons, armorLayout(suit::SuitType::k_medium).shoulder_chevrons);
}

TEST(ArmorLayoutTest, TheMediumHasMoreShinChevronsAndMoreOpticsThanTheLight) {
    ArmorLayout const light = armorLayout(suit::SuitType::k_light);
    ArmorLayout const medium = armorLayout(suit::SuitType::k_medium);
    EXPECT_GT(medium.shin_chevrons, light.shin_chevrons);
    EXPECT_GT(medium.eyes_per_side, light.eyes_per_side);
}

TEST(ArmorLayoutTest, EveryHeavierSuitExtendsEveryLighterOne) {
    EXPECT_TRUE(detail::armorLayoutExtends(armorLayout(suit::SuitType::k_light),
                                           armorLayout(suit::SuitType::k_medium)));
    EXPECT_TRUE(detail::armorLayoutExtends(armorLayout(suit::SuitType::k_medium),
                                           armorLayout(suit::SuitType::k_heavy)));
}

TEST(ArmorLayoutExtendsTest, FailsWhenAnyComparedFieldOfTheHeavierFallsBelowTheLighter) {
    ArmorLayout const lighter = armorLayout(suit::SuitType::k_heavy);
    ArmorLayout heavier = lighter;
    ASSERT_TRUE(detail::armorLayoutExtends(lighter, heavier));
    heavier = lighter;
    heavier.plate_thickness = lighter.plate_thickness - 1 * mm;
    EXPECT_FALSE(detail::armorLayoutExtends(lighter, heavier));
    heavier = lighter;
    heavier.scale_mail = false;
    EXPECT_FALSE(detail::armorLayoutExtends(lighter, heavier));
    heavier = lighter;
    heavier.chest_chevrons = static_cast<U8>(lighter.chest_chevrons - 1);
    EXPECT_FALSE(detail::armorLayoutExtends(lighter, heavier));
    heavier = lighter;
    heavier.abdomen_chevrons = static_cast<U8>(lighter.abdomen_chevrons - 1);
    EXPECT_FALSE(detail::armorLayoutExtends(lighter, heavier));
    heavier = lighter;
    heavier.shoulder_chevrons = static_cast<U8>(lighter.shoulder_chevrons - 1);
    EXPECT_FALSE(detail::armorLayoutExtends(lighter, heavier));
    heavier = lighter;
    heavier.shin_chevrons = static_cast<U8>(lighter.shin_chevrons - 1);
    EXPECT_FALSE(detail::armorLayoutExtends(lighter, heavier));
    heavier = lighter;
    heavier.eyes_per_side = static_cast<U8>(lighter.eyes_per_side - 1);
    EXPECT_FALSE(detail::armorLayoutExtends(lighter, heavier));
    heavier = lighter;
    heavier.upper_arm_chevrons = static_cast<U8>(lighter.upper_arm_chevrons - 1);
    EXPECT_FALSE(detail::armorLayoutExtends(lighter, heavier));
    heavier = lighter;
    heavier.shoulder_shell = false;
    EXPECT_FALSE(detail::armorLayoutExtends(lighter, heavier));
}

TEST(ArmorLayoutExtendsTest, FailsWhenTheHeavierHasFewerPelvisTassetOrThighChevrons) {
    ArmorLayout const lighter = armorLayout(suit::SuitType::k_heavy);
    for (U8 ArmorLayout::* field :
         {&ArmorLayout::pelvis_chevrons, &ArmorLayout::hip_tasset_chevrons,
          &ArmorLayout::thigh_chevrons}) {
        ASSERT_GT(lighter.*field, 0);
        ArmorLayout heavier = lighter;
        heavier.*field = static_cast<U8>(lighter.*field - 1);
        EXPECT_FALSE(detail::armorLayoutExtends(lighter, heavier));
        // More on the heavier still extends.
        ArmorLayout less = lighter;
        less.*field = static_cast<U8>(lighter.*field - 1);
        EXPECT_TRUE(detail::armorLayoutExtends(less, lighter));
    }
}

TEST(ArmorReachTest, PelvisPlatesCountWithEitherTheCascadeOrTheTassetsAndThighPlatesWithChevrons) {
    ArmorLayout a = armorLayout(suit::SuitType::k_medium);
    MilliMeterI32 const cast = k_plate_seat_gap + (3 * a.plate_thickness);
    a.pelvis_chevrons = 0;
    a.hip_tasset_chevrons = 0;
    a.thigh_chevrons = 0;
    EXPECT_EQ(armorReach(a, BodyPartKind::k_pelvis), 0 * mm);
    EXPECT_EQ(armorReach(a, BodyPartKind::k_thigh), 0 * mm);
    a.pelvis_chevrons = 1;
    EXPECT_EQ(armorReach(a, BodyPartKind::k_pelvis), cast);
    a.pelvis_chevrons = 0;
    a.hip_tasset_chevrons = 1;
    EXPECT_EQ(armorReach(a, BodyPartKind::k_pelvis), cast);
    EXPECT_EQ(armorReach(a, BodyPartKind::k_thigh), 0 * mm);
    a.thigh_chevrons = 1;
    EXPECT_EQ(armorReach(a, BodyPartKind::k_thigh), cast);
    // The thigh chevrons do not reach the pelvis, nor the tassets the thigh.
    a.hip_tasset_chevrons = 0;
    EXPECT_EQ(armorReach(a, BodyPartKind::k_pelvis), 0 * mm);
}

TEST(ArmorLayoutExtendsTest, AShoulderShellOrMoreUpperArmChevronsOnTheHeavierStillExtend) {
    ArmorLayout lighter = armorLayout(suit::SuitType::k_heavy);
    lighter.shoulder_shell = false;
    lighter.upper_arm_chevrons = 0;
    EXPECT_TRUE(detail::armorLayoutExtends(lighter, armorLayout(suit::SuitType::k_heavy)));
}

TEST(ArmorLayoutExtendsTest, IgnoresSpans) {
    ArmorLayout const lighter = armorLayout(suit::SuitType::k_medium);
    ArmorLayout heavier = lighter;
    heavier.chest_chevron_span_percent = 80;
    EXPECT_TRUE(detail::armorLayoutExtends(lighter, heavier));
}

TEST(ArmorLayoutExtendsTest, IgnoresSpansAndOverlapsEvenWhenTheHeavierHasLess) {
    ArmorLayout const lighter = armorLayout(suit::SuitType::k_medium);
    ArmorLayout heavier = lighter;
    heavier.neck_chevron_span_percent = static_cast<U8>(lighter.neck_chevron_span_percent - 1);
    heavier.chest_chevron_span_percent = static_cast<U8>(lighter.chest_chevron_span_percent - 1);
    heavier.abdomen_top_span_percent = static_cast<U8>(lighter.abdomen_top_span_percent - 1);
    heavier.abdomen_bottom_span_percent = static_cast<U8>(lighter.abdomen_bottom_span_percent - 1);
    heavier.chevron_overlap_percent = static_cast<U8>(lighter.chevron_overlap_percent - 1);
    EXPECT_TRUE(detail::armorLayoutExtends(lighter, heavier));
}

TEST(ArmorLayoutExtendsTest, ALayoutExtendsItself) {
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        EXPECT_TRUE(detail::armorLayoutExtends(armorLayout(t), armorLayout(t)));
    }
}

TEST(ArmorLayoutExtendsTest, ALighterSuitDoesNotExtendAHeavierOneWithMoreEyes) {
    EXPECT_FALSE(detail::armorLayoutExtends(armorLayout(suit::SuitType::k_heavy),
                                            armorLayout(suit::SuitType::k_light)));
}

// --- scaleMailCovers / armorReach ---

constexpr BodyPartKind k_all_kinds[] = {
    BodyPartKind::k_head,       BodyPartKind::k_jaw,         BodyPartKind::k_neck,
    BodyPartKind::k_yoke,       BodyPartKind::k_chest,       BodyPartKind::k_abdomen,
    BodyPartKind::k_pelvis,     BodyPartKind::k_backpack,    BodyPartKind::k_shoulder_joint,
    BodyPartKind::k_upper_arm,  BodyPartKind::k_elbow_joint, BodyPartKind::k_forearm,
    BodyPartKind::k_hand,       BodyPartKind::k_hip_joint,   BodyPartKind::k_thigh,
    BodyPartKind::k_knee_joint, BodyPartKind::k_shin,        BodyPartKind::k_ankle_joint,
    BodyPartKind::k_foot};

bool isScaleKind(BodyPartKind k) {
    return k == BodyPartKind::k_neck || k == BodyPartKind::k_yoke || k == BodyPartKind::k_chest ||
           k == BodyPartKind::k_pelvis || k == BodyPartKind::k_abdomen ||
           k == BodyPartKind::k_upper_arm || k == BodyPartKind::k_forearm ||
           k == BodyPartKind::k_thigh || k == BodyPartKind::k_shin;
}

TEST(ScaleMailCoversTest, IsTrueForExactlyTheNineNeckTorsoAndLimbKinds) {
    for (BodyPartKind const k : k_all_kinds) {
        EXPECT_EQ(scaleMailCovers(k), isScaleKind(k)) << static_cast<int>(k);
    }
}

// The documented formula, rebuilt from the layout's fields.
MilliMeterI32 expectedReach(ArmorLayout const& a, BodyPartKind k) {
    MilliMeterI32 plate = 0 * mm;
    if (k == BodyPartKind::k_shin) {
        plate = 4 * a.plate_thickness;
        if (a.shin_shell) plate += (2 * a.plate_thickness) + k_shell_gap + k_shell_layer_gap;
    }
    if (k == BodyPartKind::k_chest) {
        plate = k_plate_seat_gap + a.plate_thickness;
        if (a.chest_chevrons > 0) plate += 3 * a.plate_thickness;
        if (a.chest_shell) plate += k_shell_gap + k_shell_layer_gap + (2 * k_chest_shell_layer);
    }
    if (k == BodyPartKind::k_abdomen && a.abdomen_chevrons > 0) {
        plate = k_plate_seat_gap + (3 * a.plate_thickness);
    }
    if (k == BodyPartKind::k_yoke) plate = k_plate_seat_gap + (2 * a.plate_thickness);
    if (k == BodyPartKind::k_shoulder_joint && a.shoulder_chevrons > 0) {
        plate = k_plate_seat_gap + (3 * a.plate_thickness);
        if (a.shoulder_shell) plate += k_shell_gap + k_shell_layer_gap + (2 * a.plate_thickness);
    }
    if (k == BodyPartKind::k_upper_arm && a.upper_arm_chevrons > 0) {
        plate = k_plate_seat_gap + (3 * a.plate_thickness);
    }
    if (k == BodyPartKind::k_forearm) plate = a.plate_thickness;
    if (k == BodyPartKind::k_pelvis && (a.pelvis_chevrons > 0 || a.hip_tasset_chevrons > 0)) {
        plate = k_plate_seat_gap + (3 * a.plate_thickness);
    }
    if (k == BodyPartKind::k_thigh && a.thigh_chevrons > 0) {
        plate = k_plate_seat_gap + (3 * a.plate_thickness);
    }
    return plate;
}

TEST(ArmorReachTest, EqualsTheDocumentedFormulaForEverySuitAndKind) {
    for (suit::SuitType const s : k_suits) {
        for (BodyPartKind const k : k_all_kinds) {
            EXPECT_EQ(armorReach(armorLayout(s), k), expectedReach(armorLayout(s), k))
                << static_cast<int>(s) << " " << static_cast<int>(k);
        }
    }
}

TEST(ArmorReachTest, UpperArmPlatesCountOnlyWithChevrons) {
    ArmorLayout none = armorLayout(suit::SuitType::k_medium);
    none.upper_arm_chevrons = 0;
    ArmorLayout some = none;
    some.upper_arm_chevrons = 1;
    EXPECT_EQ(armorReach(none, BodyPartKind::k_upper_arm), 0 * mm);
    EXPECT_EQ(armorReach(some, BodyPartKind::k_upper_arm),
              k_plate_seat_gap + (3 * some.plate_thickness));
    some.upper_arm_chevrons = 4;
    EXPECT_EQ(armorReach(some, BodyPartKind::k_upper_arm),
              k_plate_seat_gap + (3 * some.plate_thickness));
}

TEST(ArmorReachTest, TheShoulderShellAddsItsGapsAndTwoLayersOverThePauldron) {
    ArmorLayout without = armorLayout(suit::SuitType::k_heavy);
    without.shoulder_shell = false;
    ArmorLayout with = without;
    with.shoulder_shell = true;
    EXPECT_EQ(armorReach(with, BodyPartKind::k_shoulder_joint),
              armorReach(without, BodyPartKind::k_shoulder_joint) + k_shell_gap +
                  k_shell_layer_gap + (2 * with.plate_thickness));
    // Without a pauldron the shell adds nothing.
    with.shoulder_chevrons = 0;
    EXPECT_EQ(armorReach(with, BodyPartKind::k_shoulder_joint), 0 * mm);
}

TEST(ArmorReachTest, TheForearmHullReachesOnePlateThickness) {
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        ArmorLayout const a = armorLayout(t);
        EXPECT_EQ(armorReach(a, BodyPartKind::k_forearm), a.plate_thickness);
    }
}

TEST(ArmorReachTest, ScaleMailAddsNoLayerOnAnyKind) {
    ArmorLayout with = armorLayout(suit::SuitType::k_medium);
    ArmorLayout without = with;
    with.scale_mail = true;
    without.scale_mail = false;
    for (BodyPartKind const k : k_all_kinds) {
        EXPECT_EQ(armorReach(with, k), armorReach(without, k)) << static_cast<int>(k);
    }
}

TEST(ArmorReachTest, AbdomenAndShoulderPlatesCountOnlyWithChevrons) {
    ArmorLayout none = armorLayout(suit::SuitType::k_medium);
    none.scale_mail = false;
    none.abdomen_chevrons = 0;
    none.shoulder_chevrons = 0;
    none.shoulder_shell = false;
    ArmorLayout some = none;
    some.abdomen_chevrons = 1;
    some.shoulder_chevrons = 1;
    EXPECT_EQ(armorReach(none, BodyPartKind::k_abdomen), 0 * mm);
    EXPECT_EQ(armorReach(none, BodyPartKind::k_shoulder_joint), 0 * mm);
    EXPECT_EQ(armorReach(some, BodyPartKind::k_abdomen),
              k_plate_seat_gap + (3 * some.plate_thickness));
    EXPECT_EQ(armorReach(some, BodyPartKind::k_shoulder_joint),
              k_plate_seat_gap + (3 * some.plate_thickness));
    // The real tables: the light has no abdomen chevrons and no scale mail, the medium both.
    EXPECT_LT(armorReach(armorLayout(suit::SuitType::k_light), BodyPartKind::k_abdomen),
              armorReach(armorLayout(suit::SuitType::k_medium), BodyPartKind::k_abdomen));
}

TEST(ArmorReachTest, ShinCarriesALappedPlateChestABreastplateAndTheForearmOnePlate) {
    for (suit::SuitType const s : k_suits) {
        ArmorLayout a = armorLayout(s);
        a.scale_mail = false;
        a.shin_shell = false;
        a.chest_chevrons = 0;
        a.abdomen_chevrons = 0;
        a.chest_shell = false;
        EXPECT_EQ(armorReach(a, BodyPartKind::k_shin), 4 * a.plate_thickness);
        EXPECT_EQ(armorReach(a, BodyPartKind::k_chest), k_plate_seat_gap + a.plate_thickness);
        EXPECT_EQ(armorReach(a, BodyPartKind::k_yoke), k_plate_seat_gap + (2 * a.plate_thickness));
        EXPECT_EQ(armorReach(a, BodyPartKind::k_forearm), a.plate_thickness);
        EXPECT_EQ(armorReach(a, BodyPartKind::k_head), 0 * mm);
        EXPECT_EQ(armorReach(a, BodyPartKind::k_foot), 0 * mm);
    }
}

TEST(ArmorLayoutExtendsTest, FailsWhenTheHeavierDropsAShellPlateTheLighterHas) {
    ArmorLayout lighter = armorLayout(suit::SuitType::k_medium);
    lighter.shin_shell = true;
    lighter.boot_shell = true;
    ArmorLayout heavier = lighter;
    ASSERT_TRUE(detail::armorLayoutExtends(lighter, heavier));
    heavier.shin_shell = false;
    EXPECT_FALSE(detail::armorLayoutExtends(lighter, heavier));
    heavier = lighter;
    heavier.boot_shell = false;
    EXPECT_FALSE(detail::armorLayoutExtends(lighter, heavier));
    lighter.chest_shell = true;
    heavier = lighter;
    ASSERT_TRUE(detail::armorLayoutExtends(lighter, heavier));
    heavier.chest_shell = false;
    EXPECT_FALSE(detail::armorLayoutExtends(lighter, heavier));
    lighter.chest_shell = false;
    // A shell the lighter lacks is no requirement on the heavier.
    lighter.shin_shell = false;
    lighter.boot_shell = false;
    heavier = lighter;
    heavier.shin_shell = true;
    heavier.boot_shell = true;
    EXPECT_TRUE(detail::armorLayoutExtends(lighter, heavier));
}

TEST(ArmorReachTest, TheShinShellAddsTwoPlatesAndBothShellGapsToTheShinOnly) {
    for (suit::SuitType const s : k_suits) {
        SCOPED_TRACE(static_cast<int>(s));
        ArmorLayout without = armorLayout(s);
        without.shin_shell = false;
        ArmorLayout with = without;
        with.shin_shell = true;
        EXPECT_EQ(
            armorReach(with, BodyPartKind::k_shin) - armorReach(without, BodyPartKind::k_shin),
            (2 * without.plate_thickness) + k_shell_gap + k_shell_layer_gap);
        for (BodyPartKind const k : {BodyPartKind::k_thigh, BodyPartKind::k_foot,
                                     BodyPartKind::k_forearm, BodyPartKind::k_chest}) {
            EXPECT_EQ(armorReach(with, k), armorReach(without, k));
        }
    }
}

// Constant-expression use.
static_assert(armorReach(armorLayout(suit::SuitType::k_heavy), BodyPartKind::k_shin) > 0 * mm);

}  // namespace
}  // namespace unbound
