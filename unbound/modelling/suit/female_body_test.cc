/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// female_body.hpp against its Doxygen, for each suit: the narrowing rule of femaleProportions
// (computed from the male row and the shares, plus a synthetic half-way rounding row), the kept
// skeleton, genderProportions / genderCoreBody / genderBody per gender, the silhouette relations,
// the thinner limbs, and every female part well formed for bodyPartOutsideMm.
// female_body.hpp comes after body_solid.hpp: its `modelling::detail` hides `unbound::detail`
// from body_solid.hpp otherwise (ISSUE reported to the coder).
#include "unbound/modelling/suit/female_body.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {
namespace {

using suit::SuitType;

constexpr std::array<SuitType, 3> k_suits = {SuitType::k_light, SuitType::k_medium,
                                             SuitType::k_heavy};

/// `s(v, k) = (v * k + 500) / 1000` on the mm value, as the Doxygen states it.
MilliMeterI32 s(MilliMeterI32 v, I32 k) {
    return ((v.numerical_value_in(mm) * k + 500) / 1000) * mm;
}

void expectSameTorso(TorsoBlock const& a, TorsoBlock const& b) { EXPECT_TRUE(a == b); }

/// Every field of two rows equal (BodyProportions has no operator==).
void expectSameProportions(BodyProportions const& a, BodyProportions const& b) {
    EXPECT_EQ(a.inflation, b.inflation);
    EXPECT_EQ(a.stature, b.stature);
    EXPECT_EQ(a.eye_up, b.eye_up);
    EXPECT_EQ(a.chin_up, b.chin_up);
    EXPECT_EQ(a.head_joint_up, b.head_joint_up);
    EXPECT_EQ(a.neck_up, b.neck_up);
    EXPECT_EQ(a.shoulder_up, b.shoulder_up);
    EXPECT_EQ(a.chest_joint_up, b.chest_joint_up);
    EXPECT_EQ(a.abdomen_joint_up, b.abdomen_joint_up);
    EXPECT_EQ(a.hip_up, b.hip_up);
    EXPECT_EQ(a.crotch_up, b.crotch_up);
    EXPECT_EQ(a.knee_up, b.knee_up);
    EXPECT_EQ(a.ankle_up, b.ankle_up);
    EXPECT_EQ(a.shoulder_half_width, b.shoulder_half_width);
    EXPECT_EQ(a.hip_half_width, b.hip_half_width);
    EXPECT_EQ(a.upper_arm_length, b.upper_arm_length);
    EXPECT_EQ(a.forearm_length, b.forearm_length);
    EXPECT_TRUE(a.helmet_half == b.helmet_half);
    EXPECT_EQ(a.helmet_forward, b.helmet_forward);
    EXPECT_TRUE(a.jaw_half == b.jaw_half);
    EXPECT_EQ(a.jaw_bottom_half_right, b.jaw_bottom_half_right);
    EXPECT_EQ(a.jaw_forward, b.jaw_forward);
    EXPECT_EQ(a.jaw_rounding, b.jaw_rounding);
    EXPECT_EQ(a.neck_radius, b.neck_radius);
    EXPECT_TRUE(a.yoke_half == b.yoke_half);
    EXPECT_EQ(a.yoke_bottom_half_right, b.yoke_bottom_half_right);
    EXPECT_EQ(a.yoke_bottom_up, b.yoke_bottom_up);
    EXPECT_EQ(a.yoke_forward, b.yoke_forward);
    EXPECT_EQ(a.yoke_rounding, b.yoke_rounding);
    expectSameTorso(a.chest, b.chest);
    expectSameTorso(a.abdomen, b.abdomen);
    expectSameTorso(a.pelvis, b.pelvis);
    EXPECT_EQ(a.shoulder_joint_radius, b.shoulder_joint_radius);
    EXPECT_EQ(a.elbow_joint_radius, b.elbow_joint_radius);
    EXPECT_TRUE(a.upper_arm_radius == b.upper_arm_radius);
    EXPECT_TRUE(a.forearm_radius == b.forearm_radius);
    EXPECT_TRUE(a.hand_half == b.hand_half);
    EXPECT_EQ(a.hip_joint_radius, b.hip_joint_radius);
    EXPECT_EQ(a.knee_joint_radius, b.knee_joint_radius);
    EXPECT_EQ(a.ankle_joint_radius, b.ankle_joint_radius);
    EXPECT_TRUE(a.thigh_radius == b.thigh_radius);
    EXPECT_TRUE(a.shin_radius == b.shin_radius);
    EXPECT_TRUE(a.foot_half == b.foot_half);
    EXPECT_EQ(a.foot_forward, b.foot_forward);
    EXPECT_EQ(a.foot_rounding, b.foot_rounding);
    EXPECT_EQ(a.backpack_bottom_up, b.backpack_bottom_up);
    EXPECT_EQ(a.backpack_bottom_half_right, b.backpack_bottom_half_right);
    EXPECT_EQ(a.backpack_half_forward, b.backpack_half_forward);
    EXPECT_EQ(a.backpack_top_half_right, b.backpack_top_half_right);
    EXPECT_EQ(a.backpack_rounding, b.backpack_rounding);
}

/// The female row the Doxygen rule gives for `m`, built independently field by field.
BodyProportions expectedFemale(BodyProportions const& m) {
    BodyProportions f = m;
    I32 const limb = k_female_limb_permille;
    I32 const shoulder = k_female_shoulder_permille;
    I32 const chest_waist = k_female_chest_waist_permille;
    I32 const waist = k_female_waist_permille;
    f.neck_radius = s(m.neck_radius, limb);
    f.upper_arm_radius.start = s(m.upper_arm_radius.start, limb);
    f.upper_arm_radius.end = s(m.upper_arm_radius.end, limb);
    f.forearm_radius.start = s(m.forearm_radius.start, limb);
    f.forearm_radius.end = s(m.forearm_radius.end, limb);
    f.thigh_radius.end = s(m.thigh_radius.end, limb);
    f.shin_radius.start = s(m.shin_radius.start, limb);
    f.shin_radius.end = s(m.shin_radius.end, limb);
    f.ankle_joint_radius = s(m.ankle_joint_radius, limb);
    f.shoulder_joint_radius = s(m.shoulder_joint_radius, shoulder);
    f.yoke_half.right = s(m.yoke_half.right, shoulder);
    f.yoke_bottom_half_right = s(m.yoke_bottom_half_right, shoulder);
    f.chest.top_half_right = s(m.chest.top_half_right, shoulder);
    f.chest.bottom_half_right = s(m.chest.bottom_half_right, chest_waist);
    f.abdomen.top_half_right = s(m.abdomen.top_half_right, chest_waist);
    f.abdomen.bottom_half_right = s(m.abdomen.bottom_half_right, waist);
    f.pelvis.top_half_right = s(m.pelvis.top_half_right, waist);
    f.elbow_joint_radius = std::max(f.upper_arm_radius.end, f.forearm_radius.start) + 6 * mm;
    f.knee_joint_radius = std::max(f.thigh_radius.end, f.shin_radius.start) + 6 * mm;
    return f;
}

BodyProportions const& maleRow(SuitType t) { return suitGeometry(t).body_proportions; }

bool equalsMaleKind(BodyPartKind k) {
    return k == BodyPartKind::k_head || k == BodyPartKind::k_jaw || k == BodyPartKind::k_backpack ||
           k == BodyPartKind::k_hand || k == BodyPartKind::k_foot;
}

TEST(FemaleProportions, FollowsTheDocumentedRuleForEverySuit) {
    for (SuitType t : k_suits) {
        SCOPED_TRACE(static_cast<int>(t));
        expectSameProportions(femaleProportions(maleRow(t)), expectedFemale(maleRow(t)));
    }
}

TEST(FemaleProportions, ElbowAndKneeAreTheWidestFemaleCapsuleEndPlusSix) {
    for (SuitType t : k_suits) {
        SCOPED_TRACE(static_cast<int>(t));
        BodyProportions const f = femaleProportions(maleRow(t));
        EXPECT_EQ(f.elbow_joint_radius,
                  std::max(f.upper_arm_radius.end, f.forearm_radius.start) + 6 * mm);
        EXPECT_EQ(f.knee_joint_radius, std::max(f.thigh_radius.end, f.shin_radius.start) + 6 * mm);
    }
}

TEST(FemaleProportions, KeepsThighStartAndHipBall) {
    for (SuitType t : k_suits) {
        SCOPED_TRACE(static_cast<int>(t));
        BodyProportions const f = femaleProportions(maleRow(t));
        EXPECT_EQ(f.thigh_radius.start, maleRow(t).thigh_radius.start);
        EXPECT_EQ(f.hip_joint_radius, maleRow(t).hip_joint_radius);
    }
}

TEST(FemaleProportions, HalfwayValueRoundsUp) {
    // 55 * 900 / 1000 = 49.5 lands exactly half way: the documented rule rounds it to 50.
    BodyProportions synthetic = maleRow(SuitType::k_medium);
    synthetic.neck_radius = 55 * mm;
    BodyProportions const f = femaleProportions(synthetic);
    EXPECT_EQ(f.neck_radius, s(55 * mm, k_female_limb_permille));
    EXPECT_EQ(s(55 * mm, 900), 50 * mm);  // the rule itself, as written in the Doxygen
    expectSameProportions(f, expectedFemale(synthetic));
}

TEST(FemaleProportions, KeepsTheSkeleton) {
    for (SuitType t : k_suits) {
        SCOPED_TRACE(static_cast<int>(t));
        EXPECT_TRUE(buildSkeleton(femaleProportions(maleRow(t))) == suitSkeleton(t));
        EXPECT_TRUE(buildSkeleton(genderProportions(t, Gender::k_female)) == suitSkeleton(t));
    }
}

TEST(GenderProportions, MaleIsTheSuitTableRowItself) {
    for (SuitType t : k_suits) {
        EXPECT_EQ(&genderProportions(t, Gender::k_male), &maleRow(t));
    }
}

TEST(GenderProportions, FemaleIsFemaleProportionsOfTheMaleRow) {
    for (SuitType t : k_suits) {
        SCOPED_TRACE(static_cast<int>(t));
        expectSameProportions(genderProportions(t, Gender::k_female),
                              femaleProportions(maleRow(t)));
    }
}

TEST(GenderProportions, FemaleRowKeepsTheDocumentedRelations) {
    for (SuitType t : k_suits) {
        SCOPED_TRACE(static_cast<int>(t));
        BodyProportions const& f = genderProportions(t, Gender::k_female);
        EXPECT_GT(f.chest.top_half_right, f.chest.bottom_half_right);
        EXPECT_GE(f.chest.bottom_half_right, f.abdomen.top_half_right);
        EXPECT_GE(f.abdomen.top_half_right, f.abdomen.bottom_half_right);
        EXPECT_GE(f.abdomen.bottom_half_right, f.pelvis.top_half_right);
        EXPECT_GT(f.pelvis.top_half_right, f.pelvis.bottom_half_right);
        EXPECT_LE(f.upper_arm_radius.end, f.upper_arm_radius.start);
        EXPECT_LE(f.forearm_radius.end, f.forearm_radius.start);
        EXPECT_LE(f.thigh_radius.end, f.thigh_radius.start);
        EXPECT_LE(f.shin_radius.end, f.shin_radius.start);
        EXPECT_EQ(f.hip_joint_radius, f.thigh_radius.start - 6 * mm);
        EXPECT_GE(2 * (f.hip_half_width - f.thigh_radius.start), 20 * mm);
    }
}

TEST(GenderProportions, FemaleChestTopAndNeckGrowWithTheSuit) {
    for (std::size_t i = 1; i < k_suits.size(); ++i) {
        BodyProportions const& lighter = genderProportions(k_suits[i - 1], Gender::k_female);
        BodyProportions const& heavier = genderProportions(k_suits[i], Gender::k_female);
        EXPECT_LT(lighter.chest.top_half_right, heavier.chest.top_half_right);
        EXPECT_LT(lighter.neck_radius, heavier.neck_radius);
    }
}

TEST(GenderProportions, FemaleSilhouetteIsNarrowerAboveTheHip) {
    for (SuitType t : k_suits) {
        SCOPED_TRACE(static_cast<int>(t));
        BodySilhouette const m = bodySilhouette(maleRow(t));
        BodySilhouette const f = bodySilhouette(genderProportions(t, Gender::k_female));
        EXPECT_LT(f.shoulder, m.shoulder);
        EXPECT_LT(f.chest, m.chest);
        EXPECT_LT(f.waist, m.waist);
        EXPECT_EQ(f.hip, m.hip);
        // waist / chest strictly smaller, as cross products.
        EXPECT_LT(f.waist.numerical_value_in(mm) * m.chest.numerical_value_in(mm),
                  m.waist.numerical_value_in(mm) * f.chest.numerical_value_in(mm));
    }
}

/// The plan's recomputed female rows (light, medium, heavy), in its column order.
struct FemaleRowMm {
    int neck, shoulder_ball, yoke_right, yoke_bottom, chest_top, chest_bottom, abdomen_top,
        abdomen_bottom, pelvis_top, upper_arm_start, upper_arm_end, forearm_start, forearm_end,
        elbow, thigh_start, thigh_end, shin_start, shin_end, knee, ankle;
};

TEST(GenderProportions, FemaleRowsMatchThePlanTable) {
    constexpr std::array<FemaleRowMm, 3> k_rows = {{
        {50, 50, 74, 161, 161, 119, 119, 99, 99, 43, 36, 36, 25, 42, 74, 50, 50, 32, 56, 37},
        {59, 61, 87, 198, 198, 151, 151, 120, 120, 54, 41, 41, 29, 47, 86, 56, 56, 36, 62, 41},
        {77, 75, 110, 239, 239, 183, 174, 163, 163, 68, 52, 52, 34, 58, 108, 81, 81, 52, 87, 58},
    }};
    for (std::size_t i = 0; i < k_suits.size(); ++i) {
        SCOPED_TRACE(i);
        BodyProportions const& f = genderProportions(k_suits[i], Gender::k_female);
        FemaleRowMm const& r = k_rows[i];
        EXPECT_EQ(f.neck_radius, r.neck * mm);
        EXPECT_EQ(f.shoulder_joint_radius, r.shoulder_ball * mm);
        EXPECT_EQ(f.yoke_half.right, r.yoke_right * mm);
        EXPECT_EQ(f.yoke_bottom_half_right, r.yoke_bottom * mm);
        EXPECT_EQ(f.chest.top_half_right, r.chest_top * mm);
        EXPECT_EQ(f.chest.bottom_half_right, r.chest_bottom * mm);
        EXPECT_EQ(f.abdomen.top_half_right, r.abdomen_top * mm);
        EXPECT_EQ(f.abdomen.bottom_half_right, r.abdomen_bottom * mm);
        EXPECT_EQ(f.pelvis.top_half_right, r.pelvis_top * mm);
        EXPECT_EQ(f.upper_arm_radius.start, r.upper_arm_start * mm);
        EXPECT_EQ(f.upper_arm_radius.end, r.upper_arm_end * mm);
        EXPECT_EQ(f.forearm_radius.start, r.forearm_start * mm);
        EXPECT_EQ(f.forearm_radius.end, r.forearm_end * mm);
        EXPECT_EQ(f.elbow_joint_radius, r.elbow * mm);
        EXPECT_EQ(f.thigh_radius.start, r.thigh_start * mm);
        EXPECT_EQ(f.thigh_radius.end, r.thigh_end * mm);
        EXPECT_EQ(f.shin_radius.start, r.shin_start * mm);
        EXPECT_EQ(f.shin_radius.end, r.shin_end * mm);
        EXPECT_EQ(f.knee_joint_radius, r.knee * mm);
        EXPECT_EQ(f.ankle_joint_radius, r.ankle * mm);
    }
}

void expectFemaleTable(std::span<BodyPart const> female, std::span<BodyPart const> male,
                       std::array<BodyPart, k_body_part_max> const& built) {
    ASSERT_EQ(female.size(), k_body_part_max);
    ASSERT_EQ(male.size(), k_body_part_max);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(female[i].kind, male[i].kind);
        EXPECT_EQ(female[i].side, male[i].side);
        EXPECT_EQ(female[i].shape, male[i].shape);
        if (female[i].kind == BodyPartKind::k_hand) {
            EXPECT_TRUE(female[i] == male[i]);
        } else {
            EXPECT_TRUE(female[i] == built[i]);
        }
        if (equalsMaleKind(female[i].kind)) EXPECT_TRUE(female[i] == male[i]);
    }
}

void expectSameSpan(std::span<BodyPart const> a, std::span<BodyPart const> b) {
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) EXPECT_TRUE(a[i] == b[i]) << i;
}

TEST(GenderCoreBody, MaleIsTheSuitCoreBody) {
    for (SuitType t : k_suits) {
        EXPECT_EQ(genderCoreBody(t, Gender::k_male).size(), k_body_part_max);
        expectSameSpan(genderCoreBody(t, Gender::k_male), suitCoreBody(t));
    }
}

TEST(GenderCoreBody, FemaleIsBuiltFromTheFemaleRowWithMaleHands) {
    for (SuitType t : k_suits) {
        SCOPED_TRACE(static_cast<int>(t));
        expectFemaleTable(genderCoreBody(t, Gender::k_female), suitCoreBody(t),
                          buildCoreBody(genderProportions(t, Gender::k_female)));
    }
}

TEST(GenderBody, MaleIsTheSuitBody) {
    for (SuitType t : k_suits) {
        EXPECT_EQ(genderBody(t, Gender::k_male).size(), k_body_part_max);
        expectSameSpan(genderBody(t, Gender::k_male), suitBody(t));
    }
}

TEST(GenderBody, FemaleIsBuiltFromTheFemaleRowWithMaleHands) {
    for (SuitType t : k_suits) {
        SCOPED_TRACE(static_cast<int>(t));
        expectFemaleTable(genderBody(t, Gender::k_female), suitBody(t),
                          buildBody(genderProportions(t, Gender::k_female)));
    }
}

TEST(GenderBody, FemaleLimbCapsulesAreThinner) {
    for (SuitType t : k_suits) {
        SCOPED_TRACE(static_cast<int>(t));
        for (auto body : {&genderCoreBody, &genderBody}) {
            std::span<BodyPart const> const f = body(t, Gender::k_female);
            std::span<BodyPart const> const m = body(t, Gender::k_male);
            for (std::size_t i = 0; i < k_body_part_max; ++i) {
                BodyPartKind const k = f[i].kind;
                if (k != BodyPartKind::k_upper_arm && k != BodyPartKind::k_forearm &&
                    k != BodyPartKind::k_shin) {
                    continue;
                }
                EXPECT_LT(f[i].radius, m[i].radius) << i;
                EXPECT_LT(f[i].end_radius, m[i].end_radius) << i;
            }
        }
    }
}

TEST(GenderBody, SmokeEveryPartIsSolidAtItsCentre) {
    for (SuitType t : k_suits) {
        for (Gender g : {Gender::k_male, Gender::k_female}) {
            for (BodyPart const& part : genderBody(t, g)) {
                EXPECT_LT(bodyPartOutsideMm(part, part.a.right.numerical_value_in(mm),
                                            part.a.forward.numerical_value_in(mm),
                                            part.a.up.numerical_value_in(mm)),
                          0.0)
                    << static_cast<int>(t) << " " << static_cast<int>(g) << " "
                    << static_cast<int>(part.kind);
            }
        }
    }
}

}  // namespace
}  // namespace unbound
