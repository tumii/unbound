// animation/skeleton_pose.hpp (bonePoint, restSkeletonPose,
// posedSkeleton), body_pose.hpp's bodyPartPosesOn, and the stepWorld smoke of a weapon switch and
// one shot per suit.
#include "src/unbound/animation/skeleton_pose.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/animation/body_frame.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/agent_action.hpp"
#include "src/unbound/physics/agent_input.hpp"
#include "src/unbound/physics/events.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/physics/wrist_laser.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/magazine.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr double k_deg = std::numbers::pi / 180.0;
constexpr double k_unit_tol = 1e-9;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

// One side's arm bones.
struct ArmBones {
    Bone upper_arm;
    Bone forearm;
    Bone hand;
};
constexpr ArmBones k_left_arm{Bone::k_left_upper_arm, Bone::k_left_forearm, Bone::k_left_hand};
constexpr ArmBones k_right_arm{Bone::k_right_upper_arm, Bone::k_right_forearm, Bone::k_right_hand};

bool isArmBone(Bone bone) {
    for (ArmBones const& arm : {k_left_arm, k_right_arm}) {
        if (bone == arm.upper_arm || bone == arm.forearm || bone == arm.hand) return true;
    }
    return false;
}

BoneFrame const& frameOf(SkeletonPose const& pose, Bone bone) {
    return pose.bones[static_cast<std::size_t>(bone)];
}

FrameOffsetMm jointOf(suit::SuitType suit, Bone bone) {
    return suitSkeleton(suit).joint[static_cast<std::size_t>(bone)];
}

void expectVecNear(Vec3<Length> const& expected, Vec3<Length> const& actual, Length tolerance) {
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, tolerance);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, tolerance);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, tolerance);
}

void expectVecEq(Vec3<Length> const& expected, Vec3<Length> const& actual) {
    EXPECT_QUANTITY_EQ(expected.x, actual.x);
    EXPECT_QUANTITY_EQ(expected.y, actual.y);
    EXPECT_QUANTITY_EQ(expected.z, actual.z);
}

void expectDirNear(Vec3<double> const& expected, Vec3<double> const& actual, double tolerance) {
    EXPECT_NEAR(expected.x, actual.x, tolerance);
    EXPECT_NEAR(expected.y, actual.y, tolerance);
    EXPECT_NEAR(expected.z, actual.z, tolerance);
}

void expectDirEq(Vec3<double> const& expected, Vec3<double> const& actual) {
    EXPECT_EQ(expected.x, actual.x);
    EXPECT_EQ(expected.y, actual.y);
    EXPECT_EQ(expected.z, actual.z);
}

void expectSameAxes(BoneFrame const& expected, BoneFrame const& actual) {
    expectDirEq(expected.right, actual.right);
    expectDirEq(expected.forward, actual.forward);
    expectDirEq(expected.up, actual.up);
}

void expectSameFrame(BoneFrame const& expected, BoneFrame const& actual) {
    expectVecEq(expected.origin, actual.origin);
    expectSameAxes(expected, actual);
}

// Unit, mutually orthogonal, `cross(right, forward) == up`.
void expectOrthonormal(BoneFrame const& frame) {
    EXPECT_NEAR(magnitude(frame.right), 1.0, k_unit_tol);
    EXPECT_NEAR(magnitude(frame.forward), 1.0, k_unit_tol);
    EXPECT_NEAR(magnitude(frame.up), 1.0, k_unit_tol);
    EXPECT_NEAR(dot(frame.right, frame.forward), 0.0, k_unit_tol);
    EXPECT_NEAR(dot(frame.right, frame.up), 0.0, k_unit_tol);
    EXPECT_NEAR(dot(frame.forward, frame.up), 0.0, k_unit_tol);
    expectDirNear(frame.up, cross(frame.right, frame.forward), k_unit_tol);
}

Vec3<Length> feetOf(PlayerState const& state) {
    return Vec3<Length>{state.live.body.position.x, state.live.body.position.y,
                        state.live.body.position.z};
}

PlayerState standing(suit::SuitType suit, Vec3Point<ExactLength> const& feet) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = feet;
    state.live.body.prev_position = state.live.body.position;
    return state;
}

Vec3Point<ExactLength> const k_origin_feet{0 * mm, 0 * mm, 0 * mm};
Vec3Point<ExactLength> const k_moved_feet{1200 * mm, -700 * mm, 300 * mm};

// An orthonormal right-handed frame turned about the vertical, off every world axis.
BoneFrame turnedFrame(Vec3<Length> const& origin) {
    return BoneFrame{.origin = origin,
                     .right = Vec3<double>{0.6, 0.8, 0.0},
                     .forward = Vec3<double>{-0.8, 0.6, 0.0},
                     .up = Vec3<double>{0.0, 0.0, 1.0}};
}

// --- bonePoint ---

TEST(BonePointTest, TheZeroOffsetIsTheOriginExactly) {
    BoneFrame const frame = turnedFrame(Vec3<Length>{123.25 * mm, -45.5 * mm, 678.125 * mm});
    expectVecEq(frame.origin, bonePoint(frame, FrameOffsetMm{}));
}

TEST(BonePointTest, AnOffsetAlongOneAxisMovesAlongThatAxisByThatLength) {
    BoneFrame const frame = turnedFrame(Vec3<Length>{100.0 * mm, 200.0 * mm, 300.0 * mm});
    Length const tol = 1e-9 * mm;
    Length const step = 250.0 * mm;
    expectVecNear(frame.origin + frame.right * step,
                  bonePoint(frame, {.right = 250 * mm, .forward = 0 * mm, .up = 0 * mm}), tol);
    expectVecNear(frame.origin + frame.forward * step,
                  bonePoint(frame, {.right = 0 * mm, .forward = 250 * mm, .up = 0 * mm}), tol);
    expectVecNear(frame.origin + frame.up * step,
                  bonePoint(frame, {.right = 0 * mm, .forward = 0 * mm, .up = 250 * mm}), tol);
    expectVecNear(frame.origin - frame.right * step,
                  bonePoint(frame, {.right = -250 * mm, .forward = 0 * mm, .up = 0 * mm}), tol);
}

TEST(BonePointTest, IsLinearInTheOffset) {
    BoneFrame const frame = turnedFrame(Vec3<Length>{-40.0 * mm, 70.0 * mm, 900.0 * mm});
    Length const tol = 1e-9 * mm;
    FrameOffsetMm const p{.right = 30 * mm, .forward = -110 * mm, .up = 45 * mm};
    FrameOffsetMm const q{.right = -75 * mm, .forward = 20 * mm, .up = 260 * mm};
    FrameOffsetMm const sum{
        .right = p.right + q.right, .forward = p.forward + q.forward, .up = p.up + q.up};
    FrameOffsetMm const doubled{.right = 2 * p.right, .forward = 2 * p.forward, .up = 2 * p.up};
    Vec3<Length> const dp = bonePoint(frame, p) - frame.origin;
    Vec3<Length> const dq = bonePoint(frame, q) - frame.origin;
    expectVecNear(frame.origin + dp + dq, bonePoint(frame, sum), tol);
    expectVecNear(frame.origin + dp * 2.0, bonePoint(frame, doubled), tol);
}

// --- restSkeletonPose ---

TEST(RestSkeletonPoseTest, FacingEastEveryBoneSitsOnItsJointWithTheBodyFramesAxes) {
    Vec3<double> const east{1.0, 0.0, 0.0};
    for (suit::SuitType const suit : k_suits) {
        for (Vec3Point<ExactLength> const& feet_point : {k_origin_feet, k_moved_feet}) {
            PlayerState const state = standing(suit, feet_point);
            Vec3<Length> const feet = feetOf(state);
            SkeletonPose const pose = restSkeletonPose(state, east);
            for (std::size_t i = 0; i < k_bone_count; ++i) {
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
                FrameOffsetMm const j = suitSkeleton(suit).joint[i];
                expectDirNear(Vec3<double>{0.0, -1.0, 0.0}, pose.bones[i].right, 1e-12);
                expectDirNear(Vec3<double>{1.0, 0.0, 0.0}, pose.bones[i].forward, 1e-12);
                expectDirNear(Vec3<double>{0.0, 0.0, 1.0}, pose.bones[i].up, 1e-12);
                expectVecNear(feet + Vec3<Length>{MilliMeterF64{j.forward}, -MilliMeterF64{j.right},
                                                  MilliMeterF64{j.up}},
                              pose.bones[i].origin, 1e-9 * mm);
            }
        }
    }
}

TEST(RestSkeletonPoseTest, EveryBoneIsItsJointPlacedThroughBodyPointAtTheHeading) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit, k_moved_feet);
        for (double const yaw_deg : {0.0, 90.0, 225.0}) {
            Vec3<double> const aim = aimDirFromYawPitch(yaw_deg * k_deg, 20.0 * k_deg);
            detail::HeadingBasis const heading = detail::headingBasis(aim);
            SkeletonPose const pose = restSkeletonPose(state, aim);
            for (std::size_t i = 0; i < k_bone_count; ++i) {
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
                expectVecNear(detail::bodyPoint(state, heading, suitSkeleton(suit).joint[i]),
                              pose.bones[i].origin, 1e-9 * mm);
                expectDirNear(heading.right, pose.bones[i].right, 1e-12);
                expectDirNear(heading.horizontal, pose.bones[i].forward, 1e-12);
                expectDirNear(Vec3<double>{0.0, 0.0, 1.0}, pose.bones[i].up, 1e-12);
                expectOrthonormal(pose.bones[i]);
            }
        }
    }
}

TEST(RestSkeletonPoseTest, PitchDoesNotMoveTheSkeleton) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit, k_moved_feet);
        for (double const yaw_deg : {0.0, 90.0, 225.0}) {
            SkeletonPose const level =
                restSkeletonPose(state, aimDirFromYawPitch(yaw_deg * k_deg, 0.0));
            for (double const pitch_deg : {60.0, -60.0}) {
                SkeletonPose const pitched =
                    restSkeletonPose(state, aimDirFromYawPitch(yaw_deg * k_deg, pitch_deg * k_deg));
                for (std::size_t i = 0; i < k_bone_count; ++i) {
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
                    expectVecNear(level.bones[i].origin, pitched.bones[i].origin, 1e-9 * mm);
                    expectDirNear(level.bones[i].right, pitched.bones[i].right, 1e-12);
                    expectDirNear(level.bones[i].forward, pitched.bones[i].forward, 1e-12);
                    expectDirNear(level.bones[i].up, pitched.bones[i].up, 1e-12);
                }
            }
        }
    }
}

TEST(RestSkeletonPoseTest, AVerticalAimStaysFiniteAndOrthonormal) {
    for (suit::SuitType const suit : k_suits) {
        for (Vec3<double> const& aim :
             {Vec3<double>{0.0, 0.0, 1.0}, Vec3<double>{0.0, 0.0, -1.0}}) {
            SkeletonPose const pose = restSkeletonPose(standing(suit, k_moved_feet), aim);
            for (std::size_t i = 0; i < k_bone_count; ++i) {
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
                BoneFrame const& f = pose.bones[i];
                EXPECT_TRUE(std::isfinite(f.origin.x.numerical_value_in(mm)) &&
                            std::isfinite(f.origin.y.numerical_value_in(mm)) &&
                            std::isfinite(f.origin.z.numerical_value_in(mm)));
                for (Vec3<double> const& axis : {f.right, f.forward, f.up}) {
                    EXPECT_TRUE(std::isfinite(axis.x) && std::isfinite(axis.y) &&
                                std::isfinite(axis.z));
                }
                expectOrthonormal(f);
            }
        }
    }
}

TEST(RestSkeletonPoseTest, MovingTheFeetTranslatesEveryOriginAndNoAxis) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const at_origin = standing(suit, k_origin_feet);
        PlayerState const moved = standing(suit, k_moved_feet);
        Vec3<Length> const shift = feetOf(moved) - feetOf(at_origin);
        for (double const yaw_deg : {0.0, 90.0, 225.0}) {
            Vec3<double> const aim = aimDirFromYawPitch(yaw_deg * k_deg, -30.0 * k_deg);
            SkeletonPose const a = restSkeletonPose(at_origin, aim);
            SkeletonPose const b = restSkeletonPose(moved, aim);
            for (std::size_t i = 0; i < k_bone_count; ++i) {
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
                expectVecNear(a.bones[i].origin + shift, b.bones[i].origin, 1e-9 * mm);
                expectSameAxes(a.bones[i], b.bones[i]);
            }
        }
    }
}

TEST(RestSkeletonPoseTest, TurningTheHeadingRotatesOriginsAndAxesAboutTheVerticalThroughTheFeet) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit, k_moved_feet);
        Vec3<Length> const feet = feetOf(state);
        SkeletonPose const base = restSkeletonPose(state, aimDirFromYawPitch(0.0, 0.0));
        for (double const turn_deg : {90.0, 225.0}) {
            double const c = std::cos(turn_deg * k_deg);
            double const s = std::sin(turn_deg * k_deg);
            auto const rotated_point = [&](Vec3<Length> const& p) {
                Vec3<Length> const d = p - feet;
                return feet + Vec3<Length>{d.x * c - d.y * s, d.x * s + d.y * c, d.z};
            };
            auto const rotated_dir = [&](Vec3<double> const& v) {
                return Vec3<double>{v.x * c - v.y * s, v.x * s + v.y * c, v.z};
            };
            SkeletonPose const turned =
                restSkeletonPose(state, aimDirFromYawPitch(turn_deg * k_deg, 0.0));
            for (std::size_t i = 0; i < k_bone_count; ++i) {
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
                expectVecNear(rotated_point(base.bones[i].origin), turned.bones[i].origin,
                              1e-6 * mm);
                expectDirNear(rotated_dir(base.bones[i].right), turned.bones[i].right, 1e-9);
                expectDirNear(rotated_dir(base.bones[i].forward), turned.bones[i].forward, 1e-9);
                expectDirNear(rotated_dir(base.bones[i].up), turned.bones[i].up, 1e-9);
            }
        }
    }
}

// --- posedSkeleton ---

PlayerState holding(suit::SuitType suit, SlotWeapons const& weapons, InventorySlot current) {
    PlayerState state = standing(suit, k_moved_feet);
    state.spawn.loadout.weapons = weapons;
    state.live.slots.current = static_cast<std::uint8_t>(current);
    state.live.slots.previous = state.live.slots.current;
    state.live.look.laser_warmup_ns = k_laser_warmup_ns;
    if (current == InventorySlot::k_arm) state.live.arm.item = ArmItem::k_weapon;
    return state;
}

// The aim along `view` from `state`'s eye, target 10 m out.
WeaponAim aimAlong(PlayerState const& state, Vec3<double> const& view) {
    return weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
}

struct PosedCase {
    std::string name;
    PlayerState state;
};

// States covering every HandHold: each slot of the default loadout settled (ready, grip, steady,
// laser), the same slots half-way through their switch, a melee swing half run, a pistol reload
// half run.
std::vector<PosedCase> posedCases() {
    std::vector<PosedCase> cases;
    for (suit::SuitType const suit : k_suits) {
        std::string const suit_name{suit::name(suit)};
        SlotWeapons const weapons = defaultLoadout(suit).weapons;
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            auto const slot = static_cast<InventorySlot>(i);
            if (!suitHasSlot(suit, slot)) continue;
            PlayerState const settled = holding(suit, weapons, slot);
            cases.push_back({suit_name + " settled slot " + std::to_string(i), settled});
            if (weapons[i] == weapon::WeaponType::k_none) continue;
            PlayerState switching = settled;
            switching.live.slots.previous = static_cast<std::uint8_t>(InventorySlot::k_melee);
            switching.live.slots.switched_at =
                k_now - (slotSwitchDuration(suit, weapons, slot) / 2);
            cases.push_back({suit_name + " mid-switch slot " + std::to_string(i), switching});
        }
        PlayerState swinging = holding(suit, weapons, InventorySlot::k_weapon_1);
        swinging.live.melee.swing_yaw = yawToQuantum(50.0 * k_deg);
        swinging.live.melee.swing_pitch = pitchToQuantum(10.0 * k_deg);
        weapon::WeaponType const blade = weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
        swinging.live.melee.cooldown_remaining = meleeCooldown(blade) - (meleeOf(blade).swing / 2);
        cases.push_back({suit_name + " melee mid-swing", swinging});

        SlotWeapons with_pistol = weapons;
        auto const first = static_cast<std::size_t>(InventorySlot::k_weapon_1);
        with_pistol[first] = weapon::WeaponType::k_pistol;
        PlayerState reloading = holding(suit, with_pistol, InventorySlot::k_weapon_1);
        reloading.live.slots.magazine_reload_remaining[first] =
            magazineReload(weapon::WeaponType::k_pistol) / 2;
        cases.push_back({suit_name + " pistol reload", reloading});
    }
    return cases;
}

std::vector<Vec3<double>> posedAims() {
    return {aimDirFromYawPitch(0.0, 0.0), aimDirFromYawPitch(50.0 * k_deg, 0.0),
            aimDirFromYawPitch(125.0 * k_deg, 30.0 * k_deg),
            aimDirFromYawPitch(250.0 * k_deg, -30.0 * k_deg)};
}

// Runs `check(state, aim)` over every posed case and aim.
template <typename Check>
void forEveryPosedCase(Check const& check) {
    for (PosedCase const& pc : posedCases()) {
        for (Vec3<double> const& view : posedAims()) {
            SCOPED_TRACE(::testing::Message()
                         << pc.name << " aim " << view.x << "," << view.y << "," << view.z);
            check(pc.state, aimAlong(pc.state, view));
        }
    }
}

TEST(PosedSkeletonTest, TheCasesCoverEveryHandHold) {
    std::set<HandHold> seen;
    forEveryPosedCase([&](PlayerState const& state, WeaponAim const& aim) {
        HumanArmPoses const arms = humanArmPoses(state, aim, k_now);
        seen.insert(arms.left.hold);
        seen.insert(arms.right.hold);
    });
    for (HandHold const hold : {HandHold::k_ready, HandHold::k_grip, HandHold::k_steady,
                                HandHold::k_laser, HandHold::k_melee, HandHold::k_reload}) {
        EXPECT_TRUE(seen.contains(hold)) << static_cast<int>(hold);
    }
}

TEST(PosedSkeletonTest, TorsoHeadAndLegBonesAreTheRestPoses) {
    forEveryPosedCase([](PlayerState const& state, WeaponAim const& aim) {
        SkeletonPose const rest = restSkeletonPose(state, aim.frame);
        SkeletonPose const posed = posedSkeleton(state, aim, k_now);
        for (std::size_t i = 0; i < k_bone_count; ++i) {
            if (isArmBone(static_cast<Bone>(i))) continue;
            SCOPED_TRACE(::testing::Message() << "bone " << i);
            expectSameFrame(rest.bones[i], posed.bones[i]);
        }
    });
}

TEST(PosedSkeletonTest, ArmBonesSitOnTheHumanArmPosesShoulderElbowAndWrist) {
    forEveryPosedCase([](PlayerState const& state, WeaponAim const& aim) {
        SkeletonPose const posed = posedSkeleton(state, aim, k_now);
        HumanArmPoses const arms = humanArmPoses(state, aim, k_now);
        for (auto const& [bones, arm] :
             {std::pair{k_left_arm, arms.left}, std::pair{k_right_arm, arms.right}}) {
            expectVecEq(arm.shoulder, frameOf(posed, bones.upper_arm).origin);
            expectVecEq(arm.elbow, frameOf(posed, bones.forearm).origin);
            expectVecEq(arm.wrist, frameOf(posed, bones.hand).origin);
        }
    });
}

TEST(PosedSkeletonTest, EveryFrameIsOrthonormalAndRightHanded) {
    forEveryPosedCase([](PlayerState const& state, WeaponAim const& aim) {
        SkeletonPose const posed = posedSkeleton(state, aim, k_now);
        for (std::size_t i = 0; i < k_bone_count; ++i) {
            SCOPED_TRACE(::testing::Message() << "bone " << i);
            expectOrthonormal(posed.bones[i]);
        }
    });
}

// `direction` (world) expressed along `frame`'s axes, then rebuilt on `onto`'s axes.
Vec3<double> carried(Vec3<double> const& direction, BoneFrame const& frame, BoneFrame const& onto) {
    return onto.right * dot(direction, frame.right) + onto.forward * dot(direction, frame.forward) +
           onto.up * dot(direction, frame.up);
}

TEST(PosedSkeletonTest, EachArmSegmentsAxesCarryItsRestDirectionOntoItsPosedDirection) {
    forEveryPosedCase([](PlayerState const& state, WeaponAim const& aim) {
        SkeletonPose const rest = restSkeletonPose(state, aim.frame);
        SkeletonPose const posed = posedSkeleton(state, aim, k_now);
        for (ArmBones const& bones : {k_left_arm, k_right_arm}) {
            for (auto const& [bone, child] : {std::pair{bones.upper_arm, bones.forearm},
                                              std::pair{bones.forearm, bones.hand}}) {
                SCOPED_TRACE(::testing::Message() << "bone " << static_cast<int>(bone));
                Vec3<double> const rest_direction =
                    normalized(frameOf(rest, child).origin - frameOf(rest, bone).origin);
                Vec3<double> const posed_direction =
                    normalized(frameOf(posed, child).origin - frameOf(posed, bone).origin);
                expectDirNear(posed_direction,
                              carried(rest_direction, frameOf(rest, bone), frameOf(posed, bone)),
                              k_unit_tol);
            }
        }
    });
}

// for a bent arm, the rest hinge carried by each arm bone's posed axes
// (from the chest's rest axes) is one world hinge, perpendicular to both posed segments and equal
// to the geometric bend normal `unit(cross(d_a, d_b))` (no per-pose sign flip). Returns
// whether the arm was bent clearly enough to check (a near-straight arm only has to be
// orthonormal).
bool expectSharedArmHinge(SkeletonPose const& rest, SkeletonPose const& posed,
                          ArmBones const& bones) {
    BoneFrame const& rest_chest = frameOf(rest, Bone::k_chest);
    Vec3<double> const n0 = normalized(cross(
        normalized(frameOf(rest, bones.forearm).origin - frameOf(rest, bones.upper_arm).origin),
        normalized(frameOf(rest, bones.hand).origin - frameOf(rest, bones.forearm).origin)));
    Vec3<double> const d_a =
        normalized(frameOf(posed, bones.forearm).origin - frameOf(posed, bones.upper_arm).origin);
    Vec3<double> const d_b =
        normalized(frameOf(posed, bones.hand).origin - frameOf(posed, bones.forearm).origin);
    if (magnitude(cross(d_a, d_b)) < 2.0 * k_limb_straight_sine) return false;
    Vec3<double> const n = carried(n0, rest_chest, frameOf(posed, bones.upper_arm));
    expectDirNear(n, carried(n0, rest_chest, frameOf(posed, bones.forearm)), k_unit_tol);
    EXPECT_NEAR(dot(n, d_a), 0.0, k_unit_tol);
    EXPECT_NEAR(dot(n, d_b), 0.0, k_unit_tol);
    expectDirNear(normalized(cross(d_a, d_b)), n, k_unit_tol);
    return true;
}

TEST(PosedSkeletonTest, BothBonesOfABentArmShareOneHingePerpendicularToBothSegments) {
    int bent = 0;
    forEveryPosedCase([&](PlayerState const& state, WeaponAim const& aim) {
        SkeletonPose const rest = restSkeletonPose(state, aim.frame);
        SkeletonPose const posed = posedSkeleton(state, aim, k_now);
        for (ArmBones const& bones : {k_left_arm, k_right_arm}) {
            SCOPED_TRACE(::testing::Message() << "arm " << static_cast<int>(bones.upper_arm));
            if (expectSharedArmHinge(rest, posed, bones)) ++bent;
        }
    });
    EXPECT_GT(bent, 0);
}

// Melee swings of every suit with the swing turned across the whole range relative to the aim:
// the arm poses whose bend plane turns past the rest hinge's side.
std::vector<PosedCase> meleeSweepCases() {
    std::vector<PosedCase> cases;
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = defaultLoadout(suit).weapons;
        weapon::WeaponType const blade = weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
        for (double const yaw_deg : {-150.0, -90.0, -45.0, 0.0, 45.0, 90.0, 150.0}) {
            for (double const pitch_deg : {-30.0, 0.0, 30.0}) {
                for (int const part : {1, 2, 3}) {
                    PlayerState s = holding(suit, weapons, InventorySlot::k_weapon_1);
                    s.live.melee.swing_yaw = yawToQuantum(yaw_deg * k_deg);
                    s.live.melee.swing_pitch = pitchToQuantum(pitch_deg * k_deg);
                    s.live.melee.cooldown_remaining =
                        meleeCooldown(blade) - (meleeOf(blade).swing * part / 4);
                    cases.push_back({std::string{suit::name(suit)} + " melee yaw " +
                                         std::to_string(yaw_deg) + " pitch " +
                                         std::to_string(pitch_deg) + " part " +
                                         std::to_string(part),
                                     s});
                }
            }
        }
    }
    return cases;
}

// A direction on an arm bone with `dot(., n0) > 0` at rest
// (the outside of the upper arm: the right arm's `right`, the left arm's `-right`, whichever way
// `n0` points) keeps `dot(., cross(d_a, d_b)) > 0` with `d_a`, `d_b` measured on the posed
// joints, while the arm is bent. Covers every posed case and the melee sweep, including poses
// whose bend normal points away from the reference side.
TEST(PosedSkeletonTest, TheOutsideOfTheUpperArmStaysOutsideTheElbowsBendPlane) {
    int bent = 0;
    int against_reference = 0;
    auto const check = [&](PlayerState const& state, WeaponAim const& aim) {
        SkeletonPose const rest = restSkeletonPose(state, aim.frame);
        SkeletonPose const posed = posedSkeleton(state, aim, k_now);
        for (auto const& [bones, outside] :
             {std::pair{k_left_arm, -1.0}, std::pair{k_right_arm, 1.0}}) {
            SCOPED_TRACE(::testing::Message() << "arm " << static_cast<int>(bones.upper_arm));
            BoneFrame const& upper_rest = frameOf(rest, bones.upper_arm);
            Vec3<double> const n0 = normalized(
                cross(normalized(frameOf(rest, bones.forearm).origin - upper_rest.origin),
                      normalized(frameOf(rest, bones.hand).origin -
                                 frameOf(rest, bones.forearm).origin)));
            Vec3<double> const d_a = normalized(frameOf(posed, bones.forearm).origin -
                                                frameOf(posed, bones.upper_arm).origin);
            Vec3<double> const d_b = normalized(frameOf(posed, bones.hand).origin -
                                                frameOf(posed, bones.forearm).origin);
            Vec3<double> const bend_normal = cross(d_a, d_b);
            if (magnitude(bend_normal) < 2.0 * k_limb_straight_sine) continue;
            ++bent;
            Vec3<double> const r =
                carried(n0, frameOf(rest, Bone::k_chest), frameOf(posed, Bone::k_chest));
            if (dot(bend_normal, r) < 0.0) ++against_reference;
            double const rest_side = dot(upper_rest.right * outside, n0);
            ASSERT_GT(std::abs(rest_side), 0.1);
            for (Bone const b : {bones.upper_arm, bones.forearm}) {
                EXPECT_GT(dot(frameOf(posed, b).right * outside, bend_normal) * rest_side, 0.0)
                    << "bone " << static_cast<int>(b);
            }
        }
    };
    forEveryPosedCase(check);
    for (PosedCase const& pc : meleeSweepCases()) {
        for (Vec3<double> const& view : posedAims()) {
            SCOPED_TRACE(::testing::Message()
                         << pc.name << " aim " << view.x << "," << view.y << "," << view.z);
            check(pc.state, aimAlong(pc.state, view));
        }
    }
    EXPECT_GT(bent, 0);
    EXPECT_GT(against_reference, 0);
}

// the hand bone takes the arm's hand axes, `right = cross(hand_forward,
// hand_up)`.
TEST(PosedSkeletonTest, TheHandsAxesAreTheArmsHandAxes) {
    forEveryPosedCase([](PlayerState const& state, WeaponAim const& aim) {
        SkeletonPose const posed = posedSkeleton(state, aim, k_now);
        HumanArmPoses const arms = humanArmPoses(state, aim, k_now);
        for (auto const& [bones, arm] :
             {std::pair{k_left_arm, arms.left}, std::pair{k_right_arm, arms.right}}) {
            BoneFrame const& hand = frameOf(posed, bones.hand);
            expectDirNear(arm.hand_forward, hand.forward, k_unit_tol);
            expectDirNear(arm.hand_up, hand.up, k_unit_tol);
            expectDirNear(cross(arm.hand_forward, arm.hand_up), hand.right, k_unit_tol);
        }
    });
}

TEST(PosedSkeletonTest, AReadyArmIsTheRestPose) {
    int ready_arms = 0;
    forEveryPosedCase([&](PlayerState const& state, WeaponAim const& aim) {
        SkeletonPose const rest = restSkeletonPose(state, aim.frame);
        SkeletonPose const posed = posedSkeleton(state, aim, k_now);
        HumanArmPoses const arms = humanArmPoses(state, aim, k_now);
        for (auto const& [bones, arm] :
             {std::pair{k_left_arm, arms.left}, std::pair{k_right_arm, arms.right}}) {
            if (arm.hold != HandHold::k_ready) continue;
            ++ready_arms;
            for (Bone const bone : {bones.upper_arm, bones.forearm}) {
                SCOPED_TRACE(::testing::Message() << "bone " << static_cast<int>(bone));
                expectVecNear(frameOf(rest, bone).origin, frameOf(posed, bone).origin, 1e-9 * mm);
                expectSameAxes(frameOf(rest, bone), frameOf(posed, bone));
            }
            // The hand sits on the rest wrist with the ready hand's axes: forward along the
            // level rest forearm, up world up.
            BoneFrame const& hand = frameOf(posed, bones.hand);
            expectVecNear(frameOf(rest, bones.hand).origin, hand.origin, 1e-9 * mm);
            expectDirNear(
                normalized(frameOf(rest, bones.hand).origin - frameOf(rest, bones.forearm).origin),
                hand.forward, k_unit_tol);
            expectDirNear(Vec3<double>{0.0, 0.0, 1.0}, hand.up, k_unit_tol);
        }
    });
    EXPECT_GT(ready_arms, 0);
}

TEST(PosedSkeletonTest, MovingTheFeetTranslatesEveryOriginAndNoAxisTurns) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = defaultLoadout(suit).weapons;
        PlayerState moved = holding(suit, weapons, InventorySlot::k_weapon_1);
        PlayerState at_origin = moved;
        at_origin.live.body.position = k_origin_feet;
        at_origin.live.body.prev_position = at_origin.live.body.position;
        Vec3<Length> const shift = feetOf(moved) - feetOf(at_origin);
        Vec3<double> const view = aimDirFromYawPitch(70.0 * k_deg, 15.0 * k_deg);
        SkeletonPose const a = posedSkeleton(at_origin, aimAlong(at_origin, view), k_now);
        SkeletonPose const b = posedSkeleton(moved, aimAlong(moved, view), k_now);
        for (std::size_t i = 0; i < k_bone_count; ++i) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
            expectVecNear(a.bones[i].origin + shift, b.bones[i].origin, 1e-6 * mm);
            expectDirNear(a.bones[i].right, b.bones[i].right, 1e-9);
            expectDirNear(a.bones[i].forward, b.bones[i].forward, 1e-9);
            expectDirNear(a.bones[i].up, b.bones[i].up, 1e-9);
        }
    }
}

// posedSkeleton's heading clause: turning the aim, its target (about the vertical through the
// feet), the view yaw and the latched swing yaw by one angle turns the whole skeleton by it.
TEST(PosedSkeletonTest, TurningAimViewAndSwingYawTogetherRotatesTheSkeletonAboutTheFeet) {
    auto const base_yaw = yawToQuantum(0.0);
    auto const turned_yaw = yawToQuantum(90.0 * k_deg);
    double const turn = yawFromQuantum(turned_yaw) - yawFromQuantum(base_yaw);
    double const c = std::cos(turn);
    double const s = std::sin(turn);
    double const pitch = 20.0 * k_deg;
    for (PosedCase const& pc : posedCases()) {
        SCOPED_TRACE(pc.name);
        PlayerState base = pc.state;
        base.live.look.view_yaw = base_yaw;
        base.live.melee.swing_yaw = base_yaw;
        PlayerState turned = pc.state;
        turned.live.look.view_yaw = turned_yaw;
        turned.live.melee.swing_yaw = turned_yaw;
        Vec3<Length> const feet = feetOf(base);
        auto const rotated_dir = [&](Vec3<double> const& v) {
            return Vec3<double>{v.x * c - v.y * s, v.x * s + v.y * c, v.z};
        };
        auto const rotated_point = [&](Vec3<Length> const& p) {
            Vec3<Length> const d = p - feet;
            return feet + Vec3<Length>{d.x * c - d.y * s, d.x * s + d.y * c, d.z};
        };
        WeaponAim const base_aim =
            aimAlong(base, aimDirFromYawPitch(yawFromQuantum(base_yaw), pitch));
        Vec3<double> const turned_view = rotated_dir(base_aim.frame);
        Vec3<Length> const base_target = eyePoint(base) + base_aim.frame * (10'000.0 * mm);
        WeaponAim const turned_aim = weaponAim(turned, rotated_point(base_target), turned_view);
        SkeletonPose const a = posedSkeleton(base, base_aim, k_now);
        SkeletonPose const b = posedSkeleton(turned, turned_aim, k_now);
        for (std::size_t i = 0; i < k_bone_count; ++i) {
            SCOPED_TRACE(::testing::Message() << "bone " << i);
            expectVecNear(rotated_point(a.bones[i].origin), b.bones[i].origin, 1e-6 * mm);
            expectDirNear(rotated_dir(a.bones[i].right), b.bones[i].right, 1e-9);
            expectDirNear(rotated_dir(a.bones[i].forward), b.bones[i].forward, 1e-9);
            expectDirNear(rotated_dir(a.bones[i].up), b.bones[i].up, 1e-9);
        }
    }
}

// --- bodyPartPosesOn ---

bool isSegment(BodyPartShape shape) { return shape == BodyPartShape::k_capsule; }

void expectSamePartPose(BodyPartPose const& expected, BodyPartPose const& actual) {
    EXPECT_EQ(expected.kind, actual.kind);
    EXPECT_EQ(expected.side, actual.side);
    EXPECT_EQ(expected.shape, actual.shape);
    EXPECT_QUANTITY_EQ(expected.radius, actual.radius);
    EXPECT_QUANTITY_EQ(expected.taper_bottom_half_right, actual.taper_bottom_half_right);
    expectVecEq(expected.a, actual.a);
    expectVecEq(expected.b, actual.b);
    expectVecEq(expected.box.center, actual.box.center);
    expectVecEq(expected.box.half_extents, actual.box.half_extents);
    expectDirEq(expected.box.right, actual.box.right);
    expectDirEq(expected.box.forward, actual.box.forward);
    expectDirEq(expected.box.up, actual.box.up);
}

TEST(BodyPartPosesOnTest, OnTheRestPoseItIsBodyPartPoses) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit, k_moved_feet);
        for (Vec3<double> const& aim : posedAims()) {
            BodyPartPoses const expected = bodyPartPoses(state, aim);
            BodyPartPoses const on_rest = bodyPartPosesOn(state, restSkeletonPose(state, aim));
            ASSERT_EQ(on_rest.count, k_body_part_max);
            ASSERT_EQ(expected.count, on_rest.count);
            for (std::size_t i = 0; i < on_rest.count; ++i) {
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " part " << i);
                expectSamePartPose(expected.parts[i], on_rest.parts[i]);
            }
        }
    }
}

TEST(BodyPartPosesOnTest, OnThePosedSkeletonItIsPosedBodyPartPoses) {
    forEveryPosedCase([](PlayerState const& state, WeaponAim const& aim) {
        BodyPartPoses const expected = posedBodyPartPoses(state, aim, k_now);
        BodyPartPoses const on_posed = bodyPartPosesOn(state, posedSkeleton(state, aim, k_now));
        ASSERT_EQ(on_posed.count, k_body_part_max);
        ASSERT_EQ(expected.count, on_posed.count);
        for (std::size_t i = 0; i < on_posed.count; ++i) {
            SCOPED_TRACE(::testing::Message() << "part " << i);
            expectSamePartPose(expected.parts[i], on_posed.parts[i]);
        }
    });
}

TEST(BodyPartPosesOnTest, PartsKeepTheBodysOrderKindShapeAndRadius) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit, k_moved_feet);
        std::span<BodyPart const> const body = suitBody(suit);
        BodyPartPoses const poses =
            bodyPartPosesOn(state, restSkeletonPose(state, aimDirFromYawPitch(0.7, 0.0)));
        ASSERT_EQ(poses.count, body.size());
        for (std::size_t i = 0; i < poses.count; ++i) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " part " << i);
            EXPECT_EQ(poses.parts[i].kind, body[i].kind);
            EXPECT_EQ(poses.parts[i].side, body[i].side);
            EXPECT_EQ(poses.parts[i].shape, body[i].shape);
            EXPECT_QUANTITY_EQ(Length{MilliMeterF64{body[i].radius}}, poses.parts[i].radius);
            if (!isSegment(body[i].shape)) expectVecEq(feetOf(state), poses.parts[i].b);
        }
    }
}

TEST(BodyPartPosesOnTest, TranslatingOneBoneMovesExactlyThePointsThatBoneCarries) {
    Vec3<Length> const shift{37.0 * mm, -53.0 * mm, 91.0 * mm};
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit, k_moved_feet);
        std::span<BodyPart const> const body = suitBody(suit);
        SkeletonPose const rest = restSkeletonPose(state, aimDirFromYawPitch(0.7, 0.0));
        BodyPartPoses const base = bodyPartPosesOn(state, rest);
        for (std::size_t moved_bone = 0; moved_bone < k_bone_count; ++moved_bone) {
            SkeletonPose pose = rest;
            pose.bones[moved_bone].origin = pose.bones[moved_bone].origin + shift;
            BodyPartPoses const moved = bodyPartPosesOn(state, pose);
            ASSERT_EQ(moved.count, base.count);
            for (std::size_t i = 0; i < moved.count; ++i) {
                SCOPED_TRACE(::testing::Message()
                             << suit::name(suit) << " moved bone " << moved_bone << " part " << i);
                BodyPartBones const bones = bodyPartBones(body[i].kind, body[i].side);
                if (static_cast<std::size_t>(bones.bone) == moved_bone) {
                    expectVecNear(base.parts[i].a + shift, moved.parts[i].a, 1e-9 * mm);
                } else {
                    expectVecEq(base.parts[i].a, moved.parts[i].a);
                }
                if (isSegment(body[i].shape) &&
                    static_cast<std::size_t>(bones.end_bone) == moved_bone) {
                    expectVecNear(base.parts[i].b + shift, moved.parts[i].b, 1e-9 * mm);
                } else {
                    expectVecEq(base.parts[i].b, moved.parts[i].b);
                }
            }
        }
    }
}

TEST(BodyPartPosesOnTest, ASegmentEndsOnItsEndBonesJoint) {
    forEveryPosedCase([](PlayerState const& state, WeaponAim const& aim) {
        SkeletonPose const pose = posedSkeleton(state, aim, k_now);
        BodyPartPoses const poses = bodyPartPosesOn(state, pose);
        std::span<BodyPart const> const body = suitBody(state.spawn.suit_type);
        ASSERT_EQ(poses.count, body.size());
        for (std::size_t i = 0; i < poses.count; ++i) {
            if (!isSegment(body[i].shape)) continue;
            SCOPED_TRACE(::testing::Message() << "part " << i);
            BodyPartBones const bones = bodyPartBones(body[i].kind, body[i].side);
            expectVecNear(frameOf(pose, bones.bone).origin, poses.parts[i].a, 1e-9 * mm);
            expectVecNear(frameOf(pose, bones.end_bone).origin, poses.parts[i].b, 1e-9 * mm);
        }
    });
}

TEST(BodyPartPosesOnTest, ABoxOnATurnedBoneTakesThatBonesAxes) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit, k_moved_feet);
        std::span<BodyPart const> const body = suitBody(suit);
        SkeletonPose const rest = restSkeletonPose(state, Vec3<double>{1.0, 0.0, 0.0});
        BodyPartPoses const base = bodyPartPosesOn(state, rest);
        SkeletonPose pose = rest;
        BoneFrame const chest = turnedFrame(frameOf(rest, Bone::k_chest).origin);
        pose.bones[static_cast<std::size_t>(Bone::k_chest)] = chest;
        BodyPartPoses const poses = bodyPartPosesOn(state, pose);
        ASSERT_EQ(poses.count, body.size());
        int boxes_on_chest = 0;
        int other_boxes = 0;
        for (std::size_t i = 0; i < poses.count; ++i) {
            if (body[i].shape != BodyPartShape::k_box) continue;
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " part " << i);
            BodyPartPose const& part = poses.parts[i];
            BodyPartBones const bones = bodyPartBones(body[i].kind, body[i].side);
            expectVecEq(part.a, part.box.center);
            if (bones.bone != Bone::k_chest) {
                ++other_boxes;
                expectSamePartPose(base.parts[i], part);
                continue;
            }
            ++boxes_on_chest;
            expectDirEq(chest.right, part.box.right);
            expectDirEq(chest.forward, part.box.forward);
            expectDirEq(chest.up, part.box.up);
            FrameOffsetMm const joint = jointOf(suit, Bone::k_chest);
            FrameOffsetMm const local{.right = body[i].a.right - joint.right,
                                      .forward = body[i].a.forward - joint.forward,
                                      .up = body[i].a.up - joint.up};
            expectVecNear(bonePoint(chest, local), part.a, 1e-9 * mm);
            expectVecEq(base.parts[i].box.half_extents, part.box.half_extents);
            EXPECT_QUANTITY_EQ(base.parts[i].taper_bottom_half_right, part.taper_bottom_half_right);
        }
        EXPECT_GT(boxes_on_chest, 0);
        EXPECT_GT(other_boxes, 0);
    }
}

// bodyPartPosesOn uses frames as given: a scaled, sheared chest frame gives boxes with exactly
// those axes and centres that follow them.
TEST(BodyPartPosesOnTest, ANonOrthonormalFrameIsUsedAsGiven) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit, k_moved_feet);
        std::span<BodyPart const> const body = suitBody(suit);
        SkeletonPose pose = restSkeletonPose(state, Vec3<double>{1.0, 0.0, 0.0});
        BoneFrame const chest{.origin = frameOf(pose, Bone::k_chest).origin,
                              .right = Vec3<double>{0.0, -2.0, 0.0},
                              .forward = Vec3<double>{1.0, 0.5, 0.0},
                              .up = Vec3<double>{0.25, 0.0, 0.5}};
        pose.bones[static_cast<std::size_t>(Bone::k_chest)] = chest;
        BodyPartPoses const poses = bodyPartPosesOn(state, pose);
        ASSERT_EQ(poses.count, k_body_part_max);
        int on_chest = 0;
        for (std::size_t i = 0; i < poses.count; ++i) {
            BodyPartBones const bones = bodyPartBones(body[i].kind, body[i].side);
            if (bones.bone != Bone::k_chest) continue;
            ++on_chest;
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " part " << i);
            FrameOffsetMm const joint = jointOf(suit, Bone::k_chest);
            FrameOffsetMm const local{.right = body[i].a.right - joint.right,
                                      .forward = body[i].a.forward - joint.forward,
                                      .up = body[i].a.up - joint.up};
            expectVecNear(bonePoint(chest, local), poses.parts[i].a, 1e-9 * mm);
            if (body[i].shape != BodyPartShape::k_box) continue;
            expectDirEq(chest.right, poses.parts[i].box.right);
            expectDirEq(chest.forward, poses.parts[i].box.forward);
            expectDirEq(chest.up, poses.parts[i].box.up);
        }
        EXPECT_GT(on_chest, 0);
    }
}

// --- smoke ---

constexpr std::uint64_t k_shooter = 9;

// Per suit: one agent with its default loadout on the flat test map switches from the blade to its
// first gun and fires once, stepped by stepWorld as the app steps it. At every tick the posed body
// has every part, its arm parts sit on humanArmPoses' points, and the skeleton's frames are
// orthonormal.
TEST(SkeletonPoseSmokeTest, TheSkeletonFollowsASwitchAndAShotSteppedByStepWorld) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(::testing::Message() << suit::name(suit));
        PlayerState shooter;
        shooter.spawn.agent_id = k_shooter;
        shooter.spawn.suit_type = suit;
        shooter.live.vitals.energy = suit::describe(suit).energy;
        shooter.live.vitals.armor = suit::describe(suit).armor;
        shooter.live.body.grounded = true;
        shooter.spawn.loadout.weapons = defaultLoadout(suit).weapons;
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            shooter.live.slots.magazine_rounds[i] =
                magazineRounds(shooter.spawn.loadout.weapons[i]);
        }
        shooter.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
        shooter.live.slots.previous = shooter.live.slots.current;
        ASSERT_NE(
            shooter.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)],
            weapon::WeaponType::k_none);
        WorldState world;
        world.agents.push_back(shooter);

        auto const gun = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
        PlayerInputState in;
        in.controls.view_yaw = yawToQuantum(35.0 * k_deg);
        in.controls.view_pitch = pitchToQuantum(10.0 * k_deg);
        in.controls.fire_held = true;
        in.intents.select_slot = gun;

        bool fired = false;
        bool switching_seen = false;
        int bent_arm_ticks = 0;
        for (int t = 0; t < 400 && !fired; ++t) {
            in.controls.tick = world.tick + k_physics_tick_ns * ns;
            in.intents.fire_pressed = t > 0;
            WorldInput wi;
            wi.agent_inputs.push_back(AgentInput(in));
            WorldStepEvents events;
            world = stepWorld(world, wi, map, nullptr, &events);
            in.intents.select_slot.reset();
            PlayerState const* author = nullptr;
            for (PlayerState const& a : world.agents) {
                if (a.spawn.agent_id == k_shooter) author = &a;
            }
            ASSERT_NE(author, nullptr);
            for (AgentActionRecord const& r : events.actions) {
                if (r.agent_id == k_shooter && r.action.kind == ActionKind::k_fire) fired = true;
            }
            if (author->live.slots.current == gun &&
                slotSwitchProgress(*author, world.tick) < 1.0) {
                switching_seen = true;
            }

            WeaponAim const aim = weaponAimOf(*author);
            SkeletonPose const skeleton = posedSkeleton(*author, aim, world.tick);
            for (std::size_t i = 0; i < k_bone_count; ++i) {
                SCOPED_TRACE(::testing::Message() << "tick " << t << " bone " << i);
                expectOrthonormal(skeleton.bones[i]);
            }
            SkeletonPose const rest = restSkeletonPose(*author, aim.frame);
            for (ArmBones const& bones : {k_left_arm, k_right_arm}) {
                SCOPED_TRACE(::testing::Message()
                             << "tick " << t << " arm " << static_cast<int>(bones.upper_arm));
                if (expectSharedArmHinge(rest, skeleton, bones)) ++bent_arm_ticks;
            }
            HumanArmPoses const arms = humanArmPoses(*author, aim, world.tick);
            BodyPartPoses const body = posedBodyPartPoses(*author, aim, world.tick);
            ASSERT_EQ(body.count, k_body_part_max);
            for (std::size_t i = 0; i < body.count; ++i) {
                BodyPartPose const& p = body.parts[i];
                if (p.side == BodySide::k_center) continue;
                SCOPED_TRACE(::testing::Message() << "tick " << t << " part " << i);
                HumanArmPose const& arm = p.side == BodySide::k_left ? arms.left : arms.right;
                switch (p.kind) {
                    case BodyPartKind::k_shoulder_joint:
                        expectVecEq(arm.shoulder, p.a);
                        break;
                    case BodyPartKind::k_upper_arm:
                        expectVecEq(arm.shoulder, p.a);
                        expectVecEq(arm.elbow, p.b);
                        break;
                    case BodyPartKind::k_elbow_joint:
                        expectVecEq(arm.elbow, p.a);
                        break;
                    case BodyPartKind::k_forearm:
                        expectVecEq(arm.elbow, p.a);
                        expectVecEq(arm.wrist, p.b);
                        break;
                    case BodyPartKind::k_hand:
                        expectVecNear(palmCenter(author->spawn.suit_type, arm), p.a, 1e-6 * mm);
                        break;
                    default:
                        break;
                }
            }
        }
        EXPECT_TRUE(switching_seen);
        EXPECT_GT(bent_arm_ticks, 0);
        EXPECT_TRUE(fired);
    }
}

// Smoke for the legs: a suit walking on a flat floor, stepped by stepWorld,
// its motion resolved as a renderer resolves it (resolveBodyMotion); at every tick every frame of
// torsoSkeletonPose is orthonormal and, for a bent leg, thigh and shin carry the rest knee hinge
// (read along the rest pelvis' axes) onto the posed joints' own bend normal.
TEST(LimbHingeSmokeTest, AWalkersLegsShareTheirKneeHingeAtEveryTickSteppedByStepWorld) {
    constexpr std::uint64_t k_walker = 4;
    struct Leg {
        Bone thigh;
        Bone shin;
        Bone foot;
    };
    constexpr std::array<Leg, 2> k_legs = {
        Leg{Bone::k_left_thigh, Bone::k_left_shin, Bone::k_left_foot},
        Leg{Bone::k_right_thigh, Bone::k_right_shin, Bone::k_right_foot}};
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(::testing::Message() << suit::name(suit));
        PlayerState walker = standing(suit, k_origin_feet);
        walker.spawn.agent_id = k_walker;
        walker.live.vitals.energy = suit::describe(suit).energy;
        walker.live.vitals.armor = suit::describe(suit).armor;
        walker.live.body.grounded = true;
        WorldState world;
        world.agents.push_back(walker);
        PlayerInputState in;
        in.controls.view_yaw = yawToQuantum(20.0 * k_deg);
        in.controls.move_forward = true;
        in.controls.move_right = true;
        BodyMotionHold hold;
        int walking_ticks = 0;
        int bent_legs = 0;
        for (int t = 0; t < 300; ++t) {
            in.controls.tick = world.tick + k_physics_tick_ns * ns;
            WorldInput wi;
            wi.agent_inputs.push_back(AgentInput(in));
            WorldStepEvents events;
            world = stepWorld(world, wi, map, nullptr, &events);
            PlayerState const* author = nullptr;
            for (PlayerState const& a : world.agents) {
                if (a.spawn.agent_id == k_walker) author = &a;
            }
            ASSERT_NE(author, nullptr);
            if (walksOnFoot(*author)) ++walking_ticks;
            WeaponAim const aim = weaponAimOf(*author);
            BodyMotion const m = resolveBodyMotion(hold, *author, aim, toNanos(world.tick));
            SkeletonPose const rest = restSkeletonPose(*author, aim.frame);
            SkeletonPose const posed = torsoSkeletonPose(*author, aim.frame, m);
            for (std::size_t i = 0; i < k_bone_count; ++i) {
                SCOPED_TRACE(::testing::Message() << "tick " << t << " bone " << i);
                expectOrthonormal(posed.bones[i]);
            }
            BoneFrame const& rest_root = frameOf(rest, Bone::k_pelvis);
            for (Leg const& leg : k_legs) {
                SCOPED_TRACE(::testing::Message()
                             << "tick " << t << " foot " << static_cast<int>(leg.foot));
                Vec3<double> const n0 = normalized(cross(
                    normalized(frameOf(rest, leg.shin).origin - frameOf(rest, leg.thigh).origin),
                    normalized(frameOf(rest, leg.foot).origin - frameOf(rest, leg.shin).origin)));
                Vec3<double> const d_a =
                    normalized(frameOf(posed, leg.shin).origin - frameOf(posed, leg.thigh).origin);
                Vec3<double> const d_b =
                    normalized(frameOf(posed, leg.foot).origin - frameOf(posed, leg.shin).origin);
                Vec3<double> const bend_normal = cross(d_a, d_b);
                if (magnitude(bend_normal) < 2.0 * k_limb_straight_sine) continue;
                ++bent_legs;
                Vec3<double> const n = carried(n0, rest_root, frameOf(posed, leg.thigh));
                expectDirNear(n, carried(n0, rest_root, frameOf(posed, leg.shin)), k_unit_tol);
                expectDirNear(normalized(bend_normal), n, k_unit_tol);
            }
        }
        EXPECT_GT(walking_ticks, 0);
        EXPECT_GT(bent_legs, 0);
    }
}

}  // namespace
}  // namespace unbound
