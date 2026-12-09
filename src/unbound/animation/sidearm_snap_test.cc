/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/forearm_mount.hpp"
#include "src/unbound/animation/hand_target.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/human_arm_types.hpp"
#include "src/unbound/animation/sidearm_hand.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/slot_path.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/forearm_hull.hpp"
#include "unbound/modelling/suit/forearm_mounts.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/drawn_weapon_parts.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The side arm on the right forearm armour from human_arm_pose.hpp's Doxygen: forearmBone,
// sidearmAttachPoint, sidearmInHandBox, sidearmPivot, sidearmSnapPose and the draw and put-away
// shares, plus the side-arm rest of weaponBoxPoses (criteria 2-6). No pin position, radius or
// eased value between the schedule's bounds is pinned.
namespace unbound {
namespace {

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr MilliMeterF64 k_tol = 1e-6 * mm;
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<weapon::WeaponType, 7> k_side_arms = {
    weapon::WeaponType::k_pistol,        weapon::WeaponType::k_revolver,
    weapon::WeaponType::k_shotgun,       weapon::WeaponType::k_thumper,
    weapon::WeaponType::k_ball_launcher, weapon::WeaponType::k_impaler_xs,
    weapon::WeaponType::k_imploder_xs};
constexpr weapon::WeaponCategoryType k_side_arm_category = weapon::WeaponCategoryType::k_side_arm;
constexpr std::array<double, 5> k_pitches_deg = {-89.0, -45.0, 0.0, 45.0, 89.0};

Vec3<double> aimAt(double yaw_deg, double pitch_deg) {
    return aimDirFromYawPitch(yaw_deg * std::numbers::pi / 180.0,
                              pitch_deg * std::numbers::pi / 180.0);
}

WeaponAim along(PlayerState const& state, Vec3<double> const& dir) {
    return WeaponAim{dir, eyePoint(state) + dir * k_view_aim_distance_mm};
}

weapon::WeaponType firstOfCategory(weapon::WeaponCategoryType category) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        if (weapon::category(type) == category) return type;
    }
    return weapon::WeaponType::k_none;
}

// `suit` with the melee weapon, then a side arm, a small, a medium and a large gun in positions
// 1..4, each only if the suit carries that class.
PlayerState carrierState(suit::SuitType suit,
                         weapon::WeaponType side_arm = weapon::WeaponType::k_pistol) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    suit::WeaponCapacity const& capacity = suit::describe(suit).capacity;
    auto const put = [&](InventorySlot slot, weapon::WeaponType w, int count) {
        state.spawn.loadout.weapons[static_cast<std::size_t>(slot)] =
            count > 0 ? w : weapon::WeaponType::k_none;
    };
    put(InventorySlot::k_melee, weapon::WeaponType::k_sword, 1);
    put(InventorySlot::k_weapon_1, side_arm, capacity.sidearm);
    put(InventorySlot::k_weapon_2, firstOfCategory(weapon::WeaponCategoryType::k_small),
        capacity.small);
    put(InventorySlot::k_weapon_3, firstOfCategory(weapon::WeaponCategoryType::k_medium),
        capacity.medium);
    put(InventorySlot::k_weapon_4, firstOfCategory(weapon::WeaponCategoryType::k_large),
        capacity.large);
    return state;
}

bool hasSidearm(suit::SuitType suit) { return sidearmSlot(carrierState(suit)).has_value(); }

struct Posed {
    PlayerState state;
    AgentPresentation presentation;
};

// `carrierState(suit)` settled on `current`.
Posed settledOn(suit::SuitType suit, InventorySlot current,
                weapon::WeaponType side_arm = weapon::WeaponType::k_pistol) {
    Posed p{carrierState(suit, side_arm), {}};
    p.state.live.slots.current = static_cast<std::uint8_t>(current);
    p.presentation.previous_slot = p.state.live.slots.current;
    return p;
}

// `carrierState(suit)` switched from `from` to `to`, `t` of the way through the draw of `to`.
Posed switching(suit::SuitType suit, InventorySlot from, InventorySlot to, double t) {
    Posed p{carrierState(suit), {}};
    p.state.live.slots.current = static_cast<std::uint8_t>(to);
    p.presentation.previous_slot = static_cast<std::uint8_t>(from);
    NanosecondI64 const d = slotSwitchDuration(suit, p.state.spawn.loadout.weapons, to);
    p.state.live.slots.switched_at = k_now - std::llround(static_cast<double>(toNanos(d)) * t) * ns;
    return p;
}

// `v` turned by `angle` about the unit `axis` (Rodrigues).
Vec3<double> turned(Vec3<double> const& v, Vec3<double> const& axis, double angle) {
    return v * std::cos(angle) + cross(axis, v) * std::sin(angle) +
           axis * (dot(axis, v) * (1.0 - std::cos(angle)));
}

// A rigid motion of world space: turn by `angle` about `axis` through the origin, then shift.
struct Rigid {
    Vec3<double> axis;
    double angle;
    Vec3<Length> shift;
    Vec3<double> dir(Vec3<double> const& v) const { return turned(v, axis, angle); }
    Vec3<Length> point(Vec3<Length> const& p) const {
        Vec3<double> const q =
            turned(Vec3<double>{p.x.numerical_value_in(mm), p.y.numerical_value_in(mm),
                                p.z.numerical_value_in(mm)},
                   axis, angle);
        return Vec3<Length>{q.x * mm, q.y * mm, q.z * mm} + shift;
    }
    BoneFrame bone(BoneFrame const& b) const {
        return BoneFrame{.origin = point(b.origin),
                         .right = dir(b.right),
                         .forward = dir(b.forward),
                         .up = dir(b.up)};
    }
    HumanArmPose arm(HumanArmPose a) const {
        a.shoulder = point(a.shoulder);
        a.elbow = point(a.elbow);
        a.wrist = point(a.wrist);
        a.hand_forward = dir(a.hand_forward);
        a.hand_up = dir(a.hand_up);
        return a;
    }
    WeaponBoxPose box(WeaponBoxPose b) const {
        b.center = point(b.center);
        b.forward = dir(b.forward);
        b.right = dir(b.right);
        b.up = dir(b.up);
        return b;
    }
};

constexpr Rigid k_rigid{
    .axis = {0.36, -0.48, 0.8}, .angle = 1.3, .shift = {250.0 * mm, -80.0 * mm, 40.0 * mm}};

void expectNear(Vec3<Length> const& want, Vec3<Length> const& got, Length tol = k_tol) {
    EXPECT_QUANTITY_NEAR(want.x, got.x, tol);
    EXPECT_QUANTITY_NEAR(want.y, got.y, tol);
    EXPECT_QUANTITY_NEAR(want.z, got.z, tol);
}

void expectNear(Vec3<double> const& want, Vec3<double> const& got, double tol = 1e-9) {
    EXPECT_NEAR(want.x, got.x, tol);
    EXPECT_NEAR(want.y, got.y, tol);
    EXPECT_NEAR(want.z, got.z, tol);
}

void expectSameBox(WeaponBoxPose const& want, WeaponBoxPose const& got) {
    expectNear(want.center, got.center);
    expectNear(want.forward, got.forward);
    expectNear(want.right, got.right);
    expectNear(want.up, got.up);
    expectNear(want.half_extents, got.half_extents);
}

void expectOrthonormal(WeaponBoxPose const& b) {
    EXPECT_NEAR(magnitude(b.forward), 1.0, 1e-9);
    EXPECT_NEAR(magnitude(b.right), 1.0, 1e-9);
    EXPECT_NEAR(magnitude(b.up), 1.0, 1e-9);
    EXPECT_NEAR(dot(b.forward, b.right), 0.0, 1e-9);
    EXPECT_NEAR(dot(b.forward, b.up), 0.0, 1e-9);
    EXPECT_NEAR(dot(b.right, b.up), 0.0, 1e-9);
}

void expectSameBone(BoneFrame const& a, BoneFrame const& b) {
    EXPECT_EQ(a.origin.x.numerical_value_in(mm), b.origin.x.numerical_value_in(mm));
    EXPECT_EQ(a.origin.y.numerical_value_in(mm), b.origin.y.numerical_value_in(mm));
    EXPECT_EQ(a.origin.z.numerical_value_in(mm), b.origin.z.numerical_value_in(mm));
    for (auto const& [u, v] :
         {std::pair{a.right, b.right}, std::pair{a.forward, b.forward}, std::pair{a.up, b.up}}) {
        EXPECT_EQ(u.x, v.x);
        EXPECT_EQ(u.y, v.y);
        EXPECT_EQ(u.z, v.z);
    }
}

// A game right arm and its posed forearm: `carrierState(suit)` settled on `current` at `pitch`.
struct GameArm {
    HumanArmPose arm;
    BoneFrame forearm;
};

GameArm gameRightArm(Posed const& p, double pitch_deg) {
    WeaponAim const aim = along(p.state, aimAt(20.0, pitch_deg));
    HumanArmPose const right = humanArmPoses(p.state, aim, k_now, {}, p.presentation).right;
    return {right,
            forearmBone(torsoSkeletonPose(p.state, aim.frame, {}), right, BodySide::k_right)};
}

// --- forearmBone ---

TEST(ForearmBoneTest, IsThePosedSkeletonsForearmBitForBitOnHoldsSwitchesAndTheMeleeGrab) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        std::vector<std::pair<std::string, Posed>> cases;
        cases.emplace_back("settled melee", settledOn(suit, InventorySlot::k_melee));
        cases.emplace_back("settled small", settledOn(suit, InventorySlot::k_weapon_2));
        if (hasSidearm(suit)) {
            cases.emplace_back("settled side arm", settledOn(suit, InventorySlot::k_weapon_1));
            cases.emplace_back("side-arm draw", switching(suit, InventorySlot::k_melee,
                                                          InventorySlot::k_weapon_1, 0.7));
        }
        Posed tube = switching(suit, InventorySlot::k_melee, InventorySlot::k_weapon_2, 0.5);
        ASSERT_TRUE(tubeSlotOf(tube.state, InventorySlot::k_weapon_2).has_value());
        cases.emplace_back("tube switch", tube);
        Posed grab = settledOn(suit, InventorySlot::k_weapon_2);
        weapon::WeaponType const blade = weapon::WeaponType::k_sword;
        std::int64_t const into = std::llround(static_cast<double>(toNanos(meleeOf(blade).swing)) *
                                               k_melee_grab_end * 0.6);
        grab.state.live.melee.cooldown_remaining = meleeCooldown(blade) - into * ns;
        ASSERT_LT(*meleeSwingProgress(grab.state), k_melee_grab_end);
        cases.emplace_back("melee grab", grab);
        for (auto const& [what, p] : cases) {
            for (double const pitch : k_pitches_deg) {
                SCOPED_TRACE(std::string(suit::name(suit)) + " " + what + " pitch " +
                             std::to_string(pitch));
                WeaponAim const aim = along(p.state, aimAt(30.0, pitch));
                HumanArmPoses const arms = humanArmPoses(p.state, aim, k_now, {}, p.presentation);
                SkeletonPose const torso = torsoSkeletonPose(p.state, aim.frame, {});
                SkeletonPose const posed = posedSkeleton(p.state, aim, k_now, {}, p.presentation);
                expectSameBone(posed.bones[toUnderlying(Bone::k_right_forearm)],
                               forearmBone(torso, arms.right, BodySide::k_right));
                expectSameBone(posed.bones[toUnderlying(Bone::k_left_forearm)],
                               forearmBone(torso, arms.left, BodySide::k_left));
                ++checked;
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// The rest follows the bone, not the hand (criterion 3): turning only a hand's axes leaves the
// forearm bone, and so that side's rest box and the pin, unchanged.
TEST(ForearmBoneTest, DoesNotDependOnTheHandAxes) {
    for (suit::SuitType const suit : k_suits) {
        Posed const p = settledOn(suit, InventorySlot::k_weapon_2);
        WeaponAim const aim = along(p.state, aimAt(0.0, 30.0));
        HumanArmPoses const arms = humanArmPoses(p.state, aim, k_now, {}, p.presentation);
        SkeletonPose const torso = torsoSkeletonPose(p.state, aim.frame, {});
        for (BodySide const side : {BodySide::k_left, BodySide::k_right}) {
            HumanArmPose const& arm = side == BodySide::k_left ? arms.left : arms.right;
            HumanArmPose bent = arm;
            bent.hand_forward = turned(arm.hand_forward, normalized(arm.hand_up), 0.9);
            bent.hand_up = turned(arm.hand_up, normalized(bent.hand_forward), -0.6);
            BoneFrame const before = forearmBone(torso, arm, side);
            BoneFrame const after = forearmBone(torso, bent, side);
            expectSameBone(before, after);
            if (side == BodySide::k_right && hasSidearm(suit)) {
                expectSameBox(sidearmRestBox(suit, weapon::WeaponType::k_pistol, before),
                              sidearmRestBox(suit, weapon::WeaponType::k_pistol, after));
                expectNear(sidearmPivot(suit, weapon::WeaponType::k_pistol, before),
                           sidearmPivot(suit, weapon::WeaponType::k_pistol, after));
            }
            if (side == BodySide::k_left) {
                expectSameBox(meleeRestBox(suit, weapon::WeaponType::k_sword, before),
                              meleeRestBox(suit, weapon::WeaponType::k_sword, after));
            }
        }
    }
}

// --- sidearmAttachPoint ---

// The bottom-rear edge centre of the trigger box: on the trigger box's bottom face plane and its
// rear face plane, centred across it.
TEST(SidearmAttachPointTest, IsTheCentreOfTheTriggerBoxsBottomRearEdge) {
    GameArm const g =
        gameRightArm(settledOn(suit::SuitType::k_medium, InventorySlot::k_weapon_2), 10.0);
    for (weapon::WeaponType const w : k_side_arms) {
        for (WeaponBoxPose const& box : {sidearmRestBox(suit::SuitType::k_medium, w, g.forearm),
                                         sidearmInHandBox(suit::SuitType::k_medium, w, g.arm)}) {
            SCOPED_TRACE(weapon::name(w));
            Vec3<Length> const trigger = triggerGripPoint(box, w);
            Vec3<Length> const off = sidearmAttachPoint(box, w) - trigger;
            EXPECT_QUANTITY_NEAR(dot(off, box.up), -MilliMeterF64{k_weapon_trigger_half_extents.up},
                                 k_tol);
            EXPECT_QUANTITY_NEAR(dot(off, box.forward),
                                 -MilliMeterF64{k_weapon_trigger_half_extents.forward}, k_tol);
            EXPECT_QUANTITY_NEAR(dot(off, box.right), 0.0 * mm, k_tol);
        }
    }
}

TEST(SidearmAttachPointTest, MovesRigidlyWithTheBoxAndIgnoresItsHalfExtents) {
    GameArm const g =
        gameRightArm(settledOn(suit::SuitType::k_medium, InventorySlot::k_weapon_2), -20.0);
    for (weapon::WeaponType const w : k_side_arms) {
        WeaponBoxPose const box = sidearmRestBox(suit::SuitType::k_medium, w, g.forearm);
        expectNear(k_rigid.point(sidearmAttachPoint(box, w)),
                   sidearmAttachPoint(k_rigid.box(box), w));
        WeaponBoxPose grown = box;
        grown.half_extents = box.half_extents * 3.0;
        expectNear(sidearmAttachPoint(box, w), sidearmAttachPoint(grown, w));
    }
}

// --- sidearmInHandBox ---

TEST(SidearmInHandBoxTest, PutsTheGripOnThePalmWithTheHandsAxes) {
    for (suit::SuitType const suit : k_suits) {
        for (double const pitch : k_pitches_deg) {
            GameArm const g = gameRightArm(settledOn(suit, InventorySlot::k_weapon_2), pitch);
            for (weapon::WeaponType const w : k_side_arms) {
                SCOPED_TRACE(std::string(suit::name(suit)) + " " + std::string(weapon::name(w)));
                WeaponBoxPose const box = sidearmInHandBox(suit, w, g.arm);
                expectNear(palmCenter(suit, g.arm), gripPalmPoint(box, w, suit, BodySide::k_right));
                expectNear(g.arm.hand_forward, box.forward);
                expectNear(g.arm.hand_up, box.right);
                expectNear(cross(box.right, box.forward), box.up);
                expectNear(weaponFrameVec(weaponFoldedHalfExtents(w)), box.half_extents);
                // Reads only the wrist and the hand axes.
                HumanArmPose moved = g.arm;
                moved.shoulder = moved.shoulder + Vec3<Length>{90.0 * mm, 0.0 * mm, 0.0 * mm};
                moved.elbow = moved.elbow - Vec3<Length>{0.0 * mm, 40.0 * mm, 0.0 * mm};
                expectSameBox(box, sidearmInHandBox(suit, w, moved));
            }
        }
    }
}

// The promise holds for any body motion: the zero motion and moved bodies. Half extents match
// wherever the folded envelope is the box envelope.
TEST(SidearmInHandBoxTest, IsTheHeldPoseOnASettledSideArmHold) {
    BodyMotion pitched;
    pitched.root_pitch = 0.12;
    pitched.torso_pitch = -0.1;
    BodyMotion rolled;
    rolled.root_roll = 0.08;
    rolled.hip_back = 0.03;
    BodyMotion dropped;
    dropped.drop = 40.0 * mm;
    dropped.torso_pitch = 0.08;
    std::array<BodyMotion, 4> const motions{BodyMotion{}, pitched, rolled, dropped};
    int checked = 0;
    int same_envelope = 0;
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : k_side_arms) {
            Posed const p = settledOn(suit, InventorySlot::k_weapon_1, w);
            if (!sidearmSlot(p.state).has_value()) continue;
            for (std::size_t m = 0; m < motions.size(); ++m) {
                for (double const pitch : k_pitches_deg) {
                    SCOPED_TRACE(std::string(suit::name(suit)) + " " +
                                 std::string(weapon::name(w)) + " motion " + std::to_string(m) +
                                 " pitch " + std::to_string(pitch));
                    WeaponAim const aim = along(p.state, aimAt(0.0, pitch));
                    HumanArmPose const right =
                        humanArmPoses(p.state, aim, k_now, motions[m], p.presentation).right;
                    WeaponBoxPose const held = heldWeaponPose(p.state, aim);
                    WeaponBoxPose const in_hand = sidearmInHandBox(suit, w, right);
                    expectNear(held.center, in_hand.center);
                    for (auto const& [want, got] :
                         {std::pair{held.forward, in_hand.forward}, std::pair{held.up, in_hand.up},
                          std::pair{held.right, in_hand.right}}) {
                        EXPECT_NEAR(want.x, got.x, 1e-9);
                        EXPECT_NEAR(want.y, got.y, 1e-9);
                        EXPECT_NEAR(want.z, got.z, 1e-9);
                    }
                    if (weaponFoldedHalfExtents(w) == weaponBoxHalfExtents(w)) {
                        EXPECT_EQ(held.half_extents.x, in_hand.half_extents.x);
                        EXPECT_EQ(held.half_extents.y, in_hand.half_extents.y);
                        EXPECT_EQ(held.half_extents.z, in_hand.half_extents.z);
                        ++same_envelope;
                    }
                    ++checked;
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
    EXPECT_GT(same_envelope, 0);
}

// --- sidearmPivot ---

// The reference arm of sidearmPivot's \detail in the rest body frame.
HumanArmPose referenceArm(suit::SuitType suit, ForearmHull const& hull) {
    auto const point = [](FrameOffsetMm o) {
        return Vec3<Length>{MilliMeterF64{o.right}, MilliMeterF64{o.forward}, MilliMeterF64{o.up}};
    };
    auto const& joint = suitSkeleton(suit).joint;
    return HumanArmPose{.shoulder = point(joint[toUnderlying(Bone::k_right_upper_arm)]),
                        .elbow = hull.elbow,
                        .wrist = point(joint[toUnderlying(Bone::k_right_hand)]),
                        .hand_forward = hull.axis,
                        .hand_up = detail::levelUp(hull.axis, hull.side)};
}

BoneFrame restBone(ForearmHull const& hull) {
    return BoneFrame{.origin = hull.elbow,
                     .right = Vec3<double>{1.0, 0.0, 0.0},
                     .forward = Vec3<double>{0.0, 1.0, 0.0},
                     .up = Vec3<double>{0.0, 0.0, 1.0}};
}

// Criterion 4: the rest-frame pin is equidistant from the rest and reference attach points, on
// the dorsal line, between the elbow and the hull's front edge.
TEST(SidearmPivotTest, OnTheRestBoneItIsEquidistantOnTheRidgeBetweenElbowAndFrontEdge) {
    for (suit::SuitType const suit : k_suits) {
        ForearmHull const hull = forearmHull(suit, BodySide::k_right);
        BoneFrame const rest = restBone(hull);
        for (weapon::WeaponType const w : k_side_arms) {
            SCOPED_TRACE(std::string(suit::name(suit)) + " " + std::string(weapon::name(w)));
            Vec3<Length> const pin = sidearmPivot(suit, w, rest);
            Vec3<Length> const a_r = sidearmAttachPoint(sidearmRestBox(suit, w, rest), w);
            Vec3<Length> const a_h =
                sidearmAttachPoint(sidearmInHandBox(suit, w, referenceArm(suit, hull)), w);
            EXPECT_QUANTITY_NEAR(magnitude(pin - a_r), magnitude(pin - a_h), k_tol);
            Vec3<double> const outward{1.0, 0.0, 0.0};
            Vec3<double> const dorsal = normalized(outward - hull.axis * dot(outward, hull.axis));
            Vec3<Length> const line =
                hull.elbow +
                dorsal * ((hull.elbow_outer_radius - hull.thickness) * k_sidearm_pin_depth_share);
            Vec3<Length> const off = pin - line;
            expectNear(Vec3<Length>{0.0 * mm, 0.0 * mm, 0.0 * mm},
                       off - hull.axis * dot(off, hull.axis));
            Length const along = dot(pin - hull.elbow, hull.axis);
            EXPECT_GT(along, 0.0 * mm);
            EXPECT_LT(along, hull.front_along);
            EXPECT_GT(dot(a_h - a_r, hull.axis), 0.0 * mm);
        }
    }
}

TEST(SidearmPivotTest, IsCarriedRigidlyByTheBone) {
    for (suit::SuitType const suit : k_suits) {
        ForearmHull const hull = forearmHull(suit, BodySide::k_right);
        for (double const pitch : {-89.0, 0.0, 60.0}) {
            GameArm const g = gameRightArm(settledOn(suit, InventorySlot::k_weapon_2), pitch);
            for (weapon::WeaponType const w : k_side_arms) {
                expectNear(
                    forearmMountPoint(g.forearm, hull, sidearmPivot(suit, w, restBone(hull))),
                    sidearmPivot(suit, w, g.forearm));
                expectNear(k_rigid.point(sidearmPivot(suit, w, g.forearm)),
                           sidearmPivot(suit, w, k_rigid.bone(g.forearm)));
            }
        }
    }
}

// --- sidearmSnapPose ---

// The snap poses to sample: the rest on a small-gun hold's forearm turned into the hand of the
// settled side-arm hold, and into the hand of a drawing arm, at several pitches.
struct SnapCase {
    std::string what;
    suit::SuitType suit;
    weapon::WeaponType w;
    BoneFrame forearm;
    HumanArmPose arm;
};

std::vector<SnapCase> snapCases() {
    std::vector<SnapCase> out;
    for (suit::SuitType const suit : k_suits) {
        if (!hasSidearm(suit)) continue;
        for (double const pitch : k_pitches_deg) {
            for (weapon::WeaponType const w : k_side_arms) {
                for (auto const& [what, p] :
                     {std::pair{std::string("draw"), switching(suit, InventorySlot::k_melee,
                                                               InventorySlot::k_weapon_1, 0.7)},
                      std::pair{std::string("settled"),
                                settledOn(suit, InventorySlot::k_weapon_1, w)}}) {
                    GameArm const g = gameRightArm(p, pitch);
                    out.push_back({std::string(suit::name(suit)) + " " +
                                       std::string(weapon::name(w)) + " " + what + " pitch " +
                                       std::to_string(pitch),
                                   suit, w, g.forearm, g.arm});
                }
            }
        }
    }
    return out;
}

TEST(SidearmSnapPoseTest, ItsEndsAreTheRestAndTheInHandBoxAndTheShareIsClamped) {
    ASSERT_GE(snapCases().size(), 40u);
    for (SnapCase const& c : snapCases()) {
        SCOPED_TRACE(c.what);
        WeaponBoxPose const rest = sidearmRestBox(c.suit, c.w, c.forearm);
        WeaponBoxPose const in_hand = sidearmInHandBox(c.suit, c.w, c.arm);
        SidearmSnapPose const at0 = sidearmSnapPose(c.suit, c.w, c.forearm, c.arm, 0.0);
        SidearmSnapPose const at1 = sidearmSnapPose(c.suit, c.w, c.forearm, c.arm, 1.0);
        expectSameBox(rest, at0.gun);
        expectSameBox(in_hand, at1.gun);
        expectSameBox(at0.gun, sidearmSnapPose(c.suit, c.w, c.forearm, c.arm, -0.5).gun);
        expectSameBox(at1.gun, sidearmSnapPose(c.suit, c.w, c.forearm, c.arm, 1.7).gun);
        for (double const s : {-0.5, 0.0, 0.4, 1.0, 1.7}) {
            expectNear(sidearmPivot(c.suit, c.w, c.forearm),
                       sidearmSnapPose(c.suit, c.w, c.forearm, c.arm, s).pivot);
        }
    }
}

// The attach point turns in one plane through the pin, its distance to the pin linear in the
// share; the gun keeps the rest box's half extents and orthonormal axes.
TEST(SidearmSnapPoseTest, TheAttachPointMovesInOnePlaneThroughThePinAtALinearDistance) {
    for (SnapCase const& c : snapCases()) {
        SCOPED_TRACE(c.what);
        Vec3<Length> const pin = sidearmPivot(c.suit, c.w, c.forearm);
        Vec3<Length> const r0 =
            sidearmAttachPoint(sidearmRestBox(c.suit, c.w, c.forearm), c.w) - pin;
        HandAxes const link = sidearmLinkHandAxes(c.suit, c.forearm);
        HumanArmPose link_arm = c.arm;
        link_arm.hand_forward = link.forward;
        link_arm.hand_up = link.up;
        Vec3<Length> const r1 =
            sidearmAttachPoint(sidearmInHandBox(c.suit, c.w, link_arm), c.w) - pin;
        Vec3<double> const k = normalized(cross(r0, r1));
        for (double const s : {0.0, 0.1, 0.25, 0.5, 0.75, 0.9}) {
            SidearmSnapPose const p = sidearmSnapPose(c.suit, c.w, c.forearm, c.arm, s);
            Vec3<Length> const a = sidearmAttachPoint(p.gun, c.w) - pin;
            EXPECT_QUANTITY_NEAR(dot(a, k), 0.0 * mm, k_tol) << s;
            EXPECT_QUANTITY_NEAR(magnitude(a), magnitude(r0) * (1.0 - s) + magnitude(r1) * s, k_tol)
                << s;
            expectOrthonormal(p.gun);
            expectNear(sidearmRestBox(c.suit, c.w, c.forearm).half_extents, p.gun.half_extents);
        }
    }
}

// The link runs from the pin to the attach point: its back bar passes through `P` and its round
// front end passes through the gun's attach point.
TEST(SidearmSnapPoseTest, TheRingJoinsThePinToTheAttachPoint) {
    for (SnapCase const& c : snapCases()) {
        SCOPED_TRACE(c.what);
        for (double const s : {0.0, 0.3, 0.6, 1.0}) {
            SidearmSnapPose const p = sidearmSnapPose(c.suit, c.w, c.forearm, c.arm, s);
            EXPECT_QUANTITY_NEAR(
                magnitude(p.ring.points[0] - p.pivot) + magnitude(p.ring.points[1] - p.pivot),
                magnitude(p.ring.points[1] - p.ring.points[0]), k_tol);
            expectNear(sidearmAttachPoint(p.gun, c.w),
                       p.ring.points[3 + (k_sidearm_ring_arc_segments / 2)]);
        }
    }
}

TEST(SidearmSnapPoseTest, ARigidMotionOfTheBoneAndTheArmMovesTheWholePoseByIt) {
    for (SnapCase const& c : snapCases()) {
        SCOPED_TRACE(c.what);
        for (double const s : {0.0, 0.35, 0.8, 1.0}) {
            SidearmSnapPose const p = sidearmSnapPose(c.suit, c.w, c.forearm, c.arm, s);
            SidearmSnapPose const q =
                sidearmSnapPose(c.suit, c.w, k_rigid.bone(c.forearm), k_rigid.arm(c.arm), s);
            expectSameBox(k_rigid.box(p.gun), q.gun);
            for (std::size_t i = 0; i < p.ring.points.size(); ++i) {
                expectNear(k_rigid.point(p.ring.points[i]), q.ring.points[i]);
            }
            expectNear(k_rigid.point(p.pivot), q.pivot);
        }
    }
}

// Criterion 5: shares `s` and `s + 1e-6` give gun centres within 1e-3 mm.
TEST(SidearmSnapPoseTest, IsContinuousInTheShare) {
    for (SnapCase const& c : snapCases()) {
        SCOPED_TRACE(c.what);
        for (double const s : {0.0, 0.2, 0.5, 0.8, 1.0 - 2e-6}) {
            Vec3<Length> const a = sidearmSnapPose(c.suit, c.w, c.forearm, c.arm, s).gun.center;
            Vec3<Length> const b =
                sidearmSnapPose(c.suit, c.w, c.forearm, c.arm, s + 1e-6).gun.center;
            EXPECT_LE(magnitude(a - b), 1e-3 * mm) << s;
        }
    }
}

// --- the side-arm schedules ---

// `f` sampled over [lo, hi] every `step`: in [0, 1], monotone by `sign` (+1 non-decreasing, -1
// non-increasing, 0 not checked), no jump above `jump` between neighbours.
void expectShareCurve(double (*f)(double), double lo, double hi, int sign, double step = 1e-5,
                      double jump = 1e-3) {
    double previous = f(lo);
    for (double t = lo + step; t <= hi; t += step) {
        double const v = f(t);
        EXPECT_GE(v, 0.0) << t;
        EXPECT_LE(v, 1.0) << t;
        if (sign > 0) EXPECT_GE(v, previous) << t;
        if (sign < 0) EXPECT_LE(v, previous) << t;
        EXPECT_LE(std::abs(v - previous), jump) << t;
        previous = v;
    }
}

TEST(SidearmDrawHandShareTest, IsZeroThroughTheReachOneFromTheSwingEndAndContinuousBetween) {
    for (double const t : {-0.1, 0.0, 0.25, k_sidearm_reach_end}) {
        EXPECT_EQ(sidearmDrawHandShare(t), 0.0) << t;
    }
    for (double const t : {k_sidearm_swing_end, 0.95, 1.0, 1.3}) {
        EXPECT_EQ(sidearmDrawHandShare(t), 1.0) << t;
    }
    EXPECT_GT(sidearmDrawHandShare(k_sidearm_reach_end + 0.05), 0.0);
    EXPECT_LT(sidearmDrawHandShare(k_sidearm_swing_end - 0.05), 1.0);
    EXPECT_NEAR(sidearmDrawHandShare(k_sidearm_reach_end + 1e-7), 0.0, 1e-6);
    EXPECT_NEAR(sidearmDrawHandShare(k_sidearm_swing_end - 1e-7), 1.0, 1e-6);
    expectShareCurve(sidearmDrawHandShare, 0.0, 1.0, +1);
}

TEST(SidearmPutAwayHandShareTest, IsOneWhileTheHandOpensZeroFromTheArcBackEndAndContinuous) {
    for (double const t : {-0.1, 0.0, 0.03, k_sidearm_open_end}) {
        EXPECT_EQ(sidearmPutAwayHandShare(t), 1.0) << t;
    }
    for (double const t : {k_sidearm_arc_back_end, 0.5, 1.0, 1.3}) {
        EXPECT_EQ(sidearmPutAwayHandShare(t), 0.0) << t;
    }
    EXPECT_LT(sidearmPutAwayHandShare(k_sidearm_open_end + 0.05), 1.0);
    EXPECT_GT(sidearmPutAwayHandShare(k_sidearm_arc_back_end - 0.05), 0.0);
    EXPECT_NEAR(sidearmPutAwayHandShare(k_sidearm_open_end + 1e-7), 1.0, 1e-6);
    EXPECT_NEAR(sidearmPutAwayHandShare(k_sidearm_arc_back_end - 1e-7), 0.0, 1e-6);
    EXPECT_NEAR(sidearmPutAwayHandShare(k_sidearm_leave_start), 0.5, 1e-12);
    expectShareCurve(sidearmPutAwayHandShare, 0.0, 1.0, -1);
}

double putAwayOpenToOne(double t) { return sidearmPutAwayOpenShare(t, 1.0); }
double putAwayOpenToTube(double t) { return sidearmPutAwayOpenShare(t, k_tube_in_end); }

TEST(SidearmPutAwayOpenShareTest, OpensByTheOpenEndStaysOpenAndClosesByTheBlendsEnd) {
    for (double const e : {1.0, k_tube_in_end}) {
        SCOPED_TRACE(e);
        double const close_from = e - (e - k_sidearm_open_end) / 5.0;
        EXPECT_EQ(sidearmPutAwayOpenShare(0.0, e), 0.0);
        EXPECT_EQ(sidearmPutAwayOpenShare(k_sidearm_open_end, e), 1.0);
        EXPECT_EQ(sidearmPutAwayOpenShare((k_sidearm_open_end + close_from) / 2.0, e), 1.0);
        EXPECT_EQ(sidearmPutAwayOpenShare(e, e), 0.0);
        EXPECT_EQ(sidearmPutAwayOpenShare(e + 0.1, e), 0.0);
        EXPECT_EQ(sidearmPutAwayOpenShare(k_sidearm_straighten_end / 2.0, e), 0.0);
        EXPECT_EQ(sidearmPutAwayOpenShare(k_sidearm_straighten_end, e), 0.0);
        double const opening = (k_sidearm_straighten_end + k_sidearm_open_end) / 2.0;
        EXPECT_GT(sidearmPutAwayOpenShare(opening, e), 0.0);
        EXPECT_LT(sidearmPutAwayOpenShare(opening, e), 1.0);
        EXPECT_NEAR(sidearmPutAwayOpenShare(e - 1e-7, e), 0.0, 1e-6);
    }
    expectShareCurve(putAwayOpenToOne, 0.0, 1.0, 0);
    expectShareCurve(putAwayOpenToTube, 0.0, 1.0, 0);
}

// --- the side-arm rest in weaponBoxPoses (criterion 2) ---

TEST(WeaponBoxPosesSidearmRestTest, IsTheRestBoxOnThePosedRightForearmLyingAlongIt) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        if (!hasSidearm(suit)) continue;
        ForearmHull const hull = forearmHull(suit, BodySide::k_right);
        for (weapon::WeaponType const w : k_side_arms) {
            for (InventorySlot const current :
                 {InventorySlot::k_melee, InventorySlot::k_weapon_2}) {
                Posed const p = settledOn(suit, current, w);
                for (double const pitch : k_pitches_deg) {
                    SCOPED_TRACE(std::string(suit::name(suit)) + " " +
                                 std::string(weapon::name(w)) + " pitch " + std::to_string(pitch));
                    WeaponAim const aim = along(p.state, aimAt(-40.0, pitch));
                    std::optional<WeaponBoxPose> const box = weaponBoxPoses(
                        p.state, aim, k_now, {},
                        p.presentation)[static_cast<std::size_t>(InventorySlot::k_weapon_1)];
                    ASSERT_TRUE(box.has_value());
                    BoneFrame const bone = posedSkeleton(p.state, aim, k_now, {}, p.presentation)
                                               .bones[toUnderlying(Bone::k_right_forearm)];
                    expectSameBox(sidearmRestBox(suit, w, bone), *box);
                    Vec3<double> const v = boneDirection(bone, forearmRidgeDirection(hull));
                    Vec3<Length> const front =
                        forearmMountPoint(bone, hull, forearmRidgePoint(hull, hull.front_along));
                    Vec3<Length> const top = box->center + box->up * box->half_extents.y;
                    Vec3<Length> const off = top - front;
                    expectNear(Vec3<Length>{0.0 * mm, 0.0 * mm, 0.0 * mm}, off - v * dot(off, v));
                    expectNear(front, top + box->forward * box->half_extents.z);
                    HumanArmPose const right =
                        humanArmPoses(p.state, aim, k_now, {}, p.presentation).right;
                    EXPECT_GT(dot(box->forward, right.wrist - right.elbow), 0.0 * mm);
                    ++checked;
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// --- sidearmPivot: the back bar inside the core forearm ---

// Distance of `p` from the segment `a`-`b` and the segment parameter of its foot, in [0, 1].
std::pair<Length, double> segmentDistance(Vec3<Length> const& p, Vec3<Length> const& a,
                                          Vec3<Length> const& b) {
    Vec3<Length> const ab = b - a;
    double const t =
        std::clamp((dot(p - a, ab) / dot(ab, ab)).numerical_value_in(mp_units::one), 0.0, 1.0);
    return {magnitude(p - (a + ab * t)), t};
}

TEST(SidearmPivotTest, ThePinLiesStrictlyInsideTheRightForearmArmourCone) {
    for (suit::SuitType const suit : k_suits) {
        ForearmHull const hull = forearmHull(suit, BodySide::k_right);
        BoneFrame const rest = restBone(hull);
        for (weapon::WeaponType const w : k_side_arms) {
            SCOPED_TRACE(std::string(suit::name(suit)) + " " + std::string(weapon::name(w)));
            Vec3<Length> const pin = sidearmPivot(suit, w, rest);
            Length const t = dot(pin - hull.elbow, hull.axis);
            Length const radial = magnitude(pin - hull.elbow - hull.axis * t);
            Length const r = hull.elbow_outer_radius +
                             (hull.front_outer_radius - hull.elbow_outer_radius) *
                                 (t / hull.front_along).numerical_value_in(mp_units::one);
            EXPECT_LT(radial, r);
        }
    }
}

// --- sidearmLinkHandAxes ---

TEST(SidearmLinkHandAxesTest, AreUnitOrthogonalTheReferenceHandAtRestAndRigidWithTheBone) {
    for (suit::SuitType const suit : k_suits) {
        ForearmHull const hull = forearmHull(suit, BodySide::k_right);
        HandAxes const at_rest = sidearmLinkHandAxes(suit, restBone(hull));
        expectNear(hull.axis, at_rest.forward);
        expectNear(detail::levelUp(hull.axis, hull.side), at_rest.up);
        for (double const pitch : {-60.0, 0.0, 60.0}) {
            SCOPED_TRACE(std::string(suit::name(suit)) + " pitch " + std::to_string(pitch));
            GameArm const g = gameRightArm(settledOn(suit, InventorySlot::k_weapon_2), pitch);
            HandAxes const x = sidearmLinkHandAxes(suit, g.forearm);
            EXPECT_NEAR(magnitude(x.forward), 1.0, 1e-9);
            EXPECT_NEAR(magnitude(x.up), 1.0, 1e-9);
            EXPECT_NEAR(dot(x.forward, x.up), 0.0, 1e-9);
            HandAxes const moved = sidearmLinkHandAxes(suit, k_rigid.bone(g.forearm));
            expectNear(k_rigid.dir(x.forward), moved.forward);
            expectNear(k_rigid.dir(x.up), moved.up);
        }
    }
}

// --- sidearmRing ---

void expectRingRelations(Vec3<Length> const& pivot, Vec3<Length> const& attach,
                         Vec3<double> const& axle,
                         SidearmForkWidths const& widths = {.plus = 60.0 * mm,
                                                            .minus = 30.0 * mm}) {
    SidearmRing const ring = sidearmRing(pivot, attach, axle, widths);
    constexpr std::size_t k_n = k_sidearm_ring_arc_segments;
    ASSERT_EQ(ring.points.size(), k_sidearm_ring_point_count);
    Length const h = MilliMeterF64{k_sidearm_ring_width} * 0.5;
    Vec3<double> const u = normalized(attach - pivot);
    Vec3<double> const q = normalized(axle - u * dot(axle, u));
    Vec3<double> const normal = normalized(cross(q, u));
    // The back bar: its joints at the widths along +-q.
    expectNear(pivot + q * widths.plus, ring.points[1]);
    expectNear(pivot - q * widths.minus, ring.points[0]);
    // The legs: parallel to u, the link length less the knee long.
    Length const r =
        std::max(Length{magnitude(attach - pivot) - MilliMeterF64{k_sidearm_fork_knee}}, Length{});
    expectNear(ring.points[1] + u * r, ring.points[2]);
    expectNear(ring.points[0] + u * r, ring.points[4 + k_n]);
    // The front end passes through the attach point, its points h from C.
    expectNear(attach, ring.points[3 + (k_n / 2)]);
    Vec3<Length> const c = attach - u * h;
    expectNear(c + q * h, ring.points[3]);
    expectNear(c - q * h, ring.points[3 + k_n]);
    Length const chord = h * (2.0 * std::sin(std::numbers::pi / (2.0 * k_n)));
    for (std::size_t j = 0; j < k_n; ++j) {
        EXPECT_QUANTITY_NEAR(magnitude(ring.points[4 + j] - ring.points[3 + j]), chord, k_tol) << j;
        EXPECT_QUANTITY_NEAR(magnitude(ring.points[3 + j] - c), h, k_tol) << j;
    }
    for (Vec3<Length> const& p : ring.points) {
        EXPECT_QUANTITY_NEAR(dot(p - pivot, normal), 0.0 * mm, k_tol);
    }
}

TEST(SidearmRingTest, HoldsItsRelationsForAnAxleOrthogonalToTheLink) {
    Vec3<Length> const pivot{12.0 * mm, -30.0 * mm, 900.0 * mm};
    Vec3<double> const u = normalized(Vec3<double>{0.3, 0.8, -0.2});
    Vec3<double> const axle = normalized(cross(u, Vec3<double>{0.0, 0.0, 1.0}));
    expectRingRelations(pivot, pivot + u * (60.0 * mm), axle);
}

TEST(SidearmRingTest, ProjectsAnObliqueAxleOffTheLink) {
    Vec3<Length> const pivot{-5.0 * mm, 40.0 * mm, 1100.0 * mm};
    Vec3<double> const u = normalized(Vec3<double>{-0.6, 0.2, 0.7});
    Vec3<double> const ortho = normalized(cross(u, Vec3<double>{1.0, 0.0, 0.0}));
    Vec3<double> const axle = normalized(ortho + u);  // 45 degrees to the link
    Vec3<Length> const attach = pivot + u * (45.0 * mm);
    expectRingRelations(pivot, attach, axle);
    // The q projection: the same ring as with the axle's orthogonal part.
    SidearmForkWidths const widths{.plus = 55.0 * mm, .minus = 70.0 * mm};
    SidearmRing const a = sidearmRing(pivot, attach, axle, widths);
    SidearmRing const b = sidearmRing(pivot, attach, ortho, widths);
    for (std::size_t i = 0; i < a.points.size(); ++i) expectNear(b.points[i], a.points[i]);
}

TEST(SidearmRingTest, HoldsItsRelationsJustAboveTheKneeAndTheRingWidth) {
    Vec3<Length> const pivot{0.0 * mm, 0.0 * mm, 1000.0 * mm};
    Vec3<double> const u = normalized(Vec3<double>{0.0, 1.0, 0.1});
    Vec3<double> const axle = normalized(cross(u, Vec3<double>{0.0, 0.0, 1.0}));
    Length const d =
        MilliMeterF64{k_sidearm_fork_knee} + MilliMeterF64{k_sidearm_ring_width} + 1e-3 * mm;
    expectRingRelations(pivot, pivot + u * d, axle);
}

// --- sidearmSnapPose: the link hand, the hand's axes, the ring ---

HumanArmPose linkArm(SnapCase const& c) {
    HandAxes const x = sidearmLinkHandAxes(c.suit, c.forearm);
    HumanArmPose arm = c.arm;
    arm.hand_forward = x.forward;
    arm.hand_up = x.up;
    return arm;
}

void expectBoxNear(WeaponBoxPose const& want, WeaponBoxPose const& got, Length tol,
                   double dir_tol) {
    expectNear(want.center, got.center, tol);
    expectNear(want.forward, got.forward, dir_tol);
    expectNear(want.right, got.right, dir_tol);
    expectNear(want.up, got.up, dir_tol);
}

TEST(SidearmSnapPoseTest, ApproachesTheGunInTheLinkHandAndMeetsItThereAtOne) {
    for (SnapCase const& c : snapCases()) {
        SCOPED_TRACE(c.what);
        HumanArmPose const link = linkArm(c);
        WeaponBoxPose const b_l = sidearmInHandBox(c.suit, c.w, link);
        // s -> 1: the link-hand gun, whatever the arm's own hand axes.
        expectBoxNear(b_l, sidearmSnapPose(c.suit, c.w, c.forearm, c.arm, 1.0 - 1e-9).gun,
                      1e-6 * mm, 1e-6);
        // s == 1 with the hand on the link axes: the same gun.
        expectBoxNear(b_l, sidearmSnapPose(c.suit, c.w, c.forearm, link, 1.0).gun, k_tol, 1e-9);
    }
}

TEST(SidearmSnapPoseTest, BelowOneTheGunIgnoresTheArmsHandAxes) {
    for (SnapCase const& c : snapCases()) {
        SCOPED_TRACE(c.what);
        HumanArmPose turned_hand = c.arm;
        turned_hand.hand_forward = turned(c.arm.hand_forward, normalized(c.arm.hand_up), 0.7);
        for (double const s : {0.0, 0.3, 0.7, 0.999}) {
            SidearmSnapPose const a = sidearmSnapPose(c.suit, c.w, c.forearm, c.arm, s);
            SidearmSnapPose const b = sidearmSnapPose(c.suit, c.w, c.forearm, turned_hand, s);
            expectSameBox(a.gun, b.gun);
        }
    }
}

TEST(SidearmSnapPoseTest, ItsRingIsTheRingFromThePinToTheGunsAttachPointAboutTheAxle) {
    for (SnapCase const& c : snapCases()) {
        SCOPED_TRACE(c.what);
        Vec3<Length> const pin = sidearmPivot(c.suit, c.w, c.forearm);
        Vec3<Length> const r0 =
            sidearmAttachPoint(sidearmRestBox(c.suit, c.w, c.forearm), c.w) - pin;
        Vec3<Length> const r1 =
            sidearmAttachPoint(sidearmInHandBox(c.suit, c.w, linkArm(c)), c.w) - pin;
        Vec3<double> const k = normalized(cross(r0, r1));
        for (double const s : {0.0, 0.4, 0.8, 1.0}) {
            SidearmSnapPose const p = sidearmSnapPose(c.suit, c.w, c.forearm, c.arm, s);
            Vec3<Length> const attach = sidearmAttachPoint(p.gun, c.w);
            Vec3<double> const u = normalized(attach - pin);
            Vec3<double> const q = normalized(k - u * dot(k, u));
            SidearmRing const want =
                sidearmRing(pin, attach, k, sidearmForkWidths(c.suit, c.forearm, pin, q));
            for (std::size_t i = 0; i < want.points.size(); ++i) {
                expectNear(want.points[i], p.ring.points[i]);
            }
        }
    }
}

// --- sidearmSnapPose on the game's arms: ring length and clearance ---

bool isArmPart(BodyPartKind kind) {
    return kind == BodyPartKind::k_shoulder_joint || kind == BodyPartKind::k_upper_arm ||
           kind == BodyPartKind::k_elbow_joint || kind == BodyPartKind::k_forearm ||
           kind == BodyPartKind::k_hand;
}

// Calls `f` on sample points of `box`'s volume, at most `step` apart along each axis, faces
// included.
template <typename F>
void forBoxSamples(WeaponBoxPose const& box, Length step, F&& f) {
    auto const count = [&](Length half) {
        return std::max(1, static_cast<int>(
                               std::ceil(((half * 2.0) / step).numerical_value_in(mp_units::one))));
    };
    int const nx = count(box.half_extents.x);
    int const ny = count(box.half_extents.y);
    int const nz = count(box.half_extents.z);
    for (int i = 0; i <= nx; ++i) {
        for (int j = 0; j <= ny; ++j) {
            for (int k = 0; k <= nz; ++k) {
                f(box.center + box.right * (box.half_extents.x * ((2.0 * i / nx) - 1.0)) +
                  box.up * (box.half_extents.y * ((2.0 * j / ny) - 1.0)) +
                  box.forward * (box.half_extents.z * ((2.0 * k / nz) - 1.0)));
            }
        }
    }
}

// How far `q` lies inside the capsule `a`-`b` whose radius tapers from `r` at `a` to `r_end`.
double capsuleDepthMm(Vec3<Length> const& q, Vec3<Length> const& a, Vec3<Length> const& b,
                      TaperedRadius const& r) {
    auto const [d, t] = segmentDistance(q, a, b);
    Length const radius =
        MilliMeterF64{r.start} + (MilliMeterF64{r.end} - MilliMeterF64{r.start}) * t;
    return (radius - d).numerical_value_in(mm);
}

TEST(SidearmSnapPoseTest, OnTheGameArmsTheRingKeepsItsLengthAndTheGunClearsTheCoreBody) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        if (!hasSidearm(suit)) continue;
        BodyProportions const& body = suitGeometry(suit).body_proportions;
        for (weapon::WeaponType const w : k_side_arms) {
            Posed const p = settledOn(suit, InventorySlot::k_weapon_1, w);
            if (!sidearmSlot(p.state).has_value()) continue;
            bool const has_trigger = weaponTriggerBox(w, k_side_arm_category).has_value();
            std::size_t const trailing =
                weaponMagazineBox(w, k_side_arm_category).has_value() ? 2 : 1;
            for (double const pitch : {-60.0, -45.0, -30.0, -15.0, 0.0, 15.0, 30.0, 45.0, 60.0}) {
                WeaponAim const aim = along(p.state, aimAt(0.0, pitch));
                HumanArmPose const arm =
                    humanArmPoses(p.state, aim, k_now, {}, p.presentation).right;
                SkeletonPose const torso = torsoSkeletonPose(p.state, aim.frame, {});
                BoneFrame const forearm = forearmBone(torso, arm, BodySide::k_right);
                BodyPartPoses const parts = bodyPartPosesOn(p.state, torso, BodyLayer::k_core);
                Vec3<Length> const pin = sidearmPivot(suit, w, forearm);
                Length const rest_len =
                    magnitude(sidearmAttachPoint(sidearmRestBox(suit, w, forearm), w) - pin);
                for (int si = 0; si <= 20; ++si) {
                    double const s = si / 20.0;
                    SCOPED_TRACE(std::string(suit::name(suit)) + " " +
                                 std::string(weapon::name(w)) + " pitch " + std::to_string(pitch) +
                                 " s " + std::to_string(s));
                    SidearmSnapPose const snap = sidearmSnapPose(suit, w, forearm, arm, s);
                    if (s < 1.0) {
                        EXPECT_LE(abs(magnitude(sidearmAttachPoint(snap.gun, w) - pin) - rest_len),
                                  2.0 * mm);
                    }
                    WeaponPartPoses const gun_parts =
                        weaponPartPoses(snap.gun, w, 0.0, 1.0, 0.0, k_side_arm_category);
                    double worst = 0.0;
                    for (std::size_t i = 0; i < gun_parts.count; ++i) {
                        if (has_trigger && i == gun_parts.count - trailing) continue;
                        WeaponBoxPose box = gun_parts.parts[i].pose;
                        if (checkedShape(gun_parts.parts[i].shape) != WeaponPartShape::k_box) {
                            Length const radial = std::max(box.half_extents.x, box.half_extents.y);
                            box.half_extents.x = radial;
                            box.half_extents.y = radial;
                        }
                        forBoxSamples(box, 12.0 * mm, [&](Vec3<Length> const& q) {
                            for (std::size_t j = 0; j < parts.count; ++j) {
                                if (isArmPart(parts.parts[j].kind)) continue;
                                worst = std::max(worst,
                                                 -posedBodyPartOutsideMm(p.state, BodyLayer::k_core,
                                                                         parts.parts[j], q));
                            }
                            worst = std::max(worst, capsuleDepthMm(q, arm.shoulder, arm.elbow,
                                                                   body.upper_arm_radius));
                            worst = std::max(worst, capsuleDepthMm(q, arm.elbow, arm.wrist,
                                                                   body.forearm_radius));
                            worst = std::max(
                                worst,
                                MilliMeterF64{body.elbow_joint_radius}.numerical_value_in(mm) -
                                    magnitude(q - arm.elbow).numerical_value_in(mm));
                        });
                    }
                    EXPECT_LE(worst, 1.0);
                    ++checked;
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// --- the side-arm draw and put-away shares ---

void expectZeroSlopeAt(double (*f)(double), double t) {
    EXPECT_NEAR((f(t + 1e-6) - f(t)) / 1e-6, 0.0, 1e-3) << t;
    EXPECT_NEAR((f(t) - f(t - 1e-6)) / 1e-6, 0.0, 1e-3) << t;
}

TEST(SidearmDrawArcShareTest, ArcsFromZeroAtTheArcStartToOneAtTheArcEnd) {
    for (double const t : {-0.1, 0.0, 0.2, k_sidearm_draw_arc_start}) {
        EXPECT_EQ(sidearmDrawArcShare(t), 0.0) << t;
    }
    for (double const t : {k_sidearm_draw_arc_end, 0.8, 1.0, 1.3}) {
        EXPECT_EQ(sidearmDrawArcShare(t), 1.0) << t;
    }
    double const mid = (k_sidearm_draw_arc_start + k_sidearm_draw_arc_end) / 2.0;
    EXPECT_GT(sidearmDrawArcShare(mid), 0.0);
    EXPECT_LT(sidearmDrawArcShare(mid), 1.0);
    expectZeroSlopeAt(sidearmDrawArcShare, k_sidearm_draw_arc_start);
    expectZeroSlopeAt(sidearmDrawArcShare, k_sidearm_draw_arc_end);
    expectShareCurve(sidearmDrawArcShare, 0.0, 1.0, +1);
}

TEST(SidearmDrawSettleShareTest, SettlesFromTheArcEndToTheDrawsEnd) {
    for (double const t : {0.0, 0.5, k_sidearm_draw_arc_end}) {
        EXPECT_EQ(sidearmDrawSettleShare(t), 0.0) << t;
    }
    for (double const t : {1.0, 1.2}) EXPECT_EQ(sidearmDrawSettleShare(t), 1.0) << t;
    EXPECT_GT(sidearmDrawSettleShare(0.8), 0.0);
    EXPECT_LT(sidearmDrawSettleShare(0.8), 1.0);
    expectZeroSlopeAt(sidearmDrawSettleShare, k_sidearm_draw_arc_end);
    expectZeroSlopeAt(sidearmDrawSettleShare, 1.0);
    expectShareCurve(sidearmDrawSettleShare, 0.0, 1.2, +1);
}

TEST(SidearmDrawGripOpenShareTest, OpensOnTheReachStaysOpenWhileTheGunLandsAndClosesOnTheSettle) {
    EXPECT_EQ(sidearmDrawGripOpenShare(0.0), 0.0);
    EXPECT_EQ(sidearmDrawGripOpenShare(1.0), 0.0);
    EXPECT_EQ(sidearmDrawGripOpenShare(1.2), 0.0);
    for (double const t : {k_sidearm_reach_end, 0.55}) {
        EXPECT_EQ(sidearmDrawGripOpenShare(t), 1.0) << t;
    }
    EXPECT_GT(sidearmDrawGripOpenShare(0.25), 0.0);
    EXPECT_LT(sidearmDrawGripOpenShare(0.25), 1.0);
    for (double t = k_sidearm_draw_arc_end; t < 1.0; t += 0.01) {
        EXPECT_DOUBLE_EQ(sidearmDrawGripOpenShare(t), 1.0 - sidearmDrawSettleShare(t)) << t;
    }
    expectShareCurve(sidearmDrawGripOpenShare, 0.0, k_sidearm_reach_end, +1);
    expectShareCurve(sidearmDrawGripOpenShare, k_sidearm_draw_arc_end, 1.0, -1);
    expectShareCurve(sidearmDrawGripOpenShare, 0.0, 1.0, 0);
}

TEST(SidearmPutAwayStraightenShareTest, StraightensOverTheFirstStretch) {
    for (double const t : {-0.1, 0.0}) EXPECT_EQ(sidearmPutAwayStraightenShare(t), 0.0) << t;
    for (double const t : {k_sidearm_straighten_end, 0.5, 1.0}) {
        EXPECT_EQ(sidearmPutAwayStraightenShare(t), 1.0) << t;
    }
    double const mid = k_sidearm_straighten_end / 2.0;
    EXPECT_GT(sidearmPutAwayStraightenShare(mid), 0.0);
    EXPECT_LT(sidearmPutAwayStraightenShare(mid), 1.0);
    expectZeroSlopeAt(sidearmPutAwayStraightenShare, 0.0);
    expectZeroSlopeAt(sidearmPutAwayStraightenShare, k_sidearm_straighten_end);
    expectShareCurve(sidearmPutAwayStraightenShare, 0.0, 1.0, +1);
}

// --- detail::sidearmLinkTarget ---

TEST(SidearmLinkTargetTest, ReSolvingItGivesTheSameJointsAndTheLinkHandAxes) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        if (!hasSidearm(suit)) continue;
        Posed const p = settledOn(suit, InventorySlot::k_weapon_1);
        for (double const pitch : {-60.0, 0.0, 60.0}) {
            SCOPED_TRACE(std::string(suit::name(suit)) + " pitch " + std::to_string(pitch));
            WeaponAim const aim = along(p.state, aimAt(0.0, pitch));
            SkeletonPose const torso = torsoSkeletonPose(p.state, aim.frame, {});
            HumanArmPose const settled =
                humanArmPoses(p.state, aim, k_now, {}, p.presentation).right;
            detail::HandTarget const held = detail::handFromWrist(
                suit, settled.wrist, settled.hand_forward, settled.hand_up, HandGrip::k_trigger);
            BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
            Vec3<double> const hint = chest.right - chest.up;
            Vec3<double> const side = chest.right;
            HumanArmPose const ready = detail::readyArmPose(torso, BodySide::k_right);
            HumanArmPose const a =
                detail::solvedArmPose(p.state, ready, held, hint, HandHold::k_grip, side);
            detail::HandTarget const link =
                detail::sidearmLinkTarget(p.state, torso, held, hint, side);
            HumanArmPose const again =
                detail::solvedArmPose(p.state, ready, link, hint, HandHold::k_grip, side);
            expectNear(a.shoulder, again.shoulder);
            expectNear(a.elbow, again.elbow);
            expectNear(a.wrist, again.wrist);
            HandAxes const x = sidearmLinkHandAxes(suit, forearmBone(torso, a, BodySide::k_right));
            expectNear(x.forward, again.hand_forward);
            expectNear(x.up, again.hand_up);
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

// --- humanArmPoses: the side-arm draw and put-away ---

// The angle of the turn between two hand frames.
double handTurn(Vec3<double> const& f1, Vec3<double> const& u1, Vec3<double> const& f2,
                Vec3<double> const& u2) {
    double const trace = dot(f1, f2) + dot(u1, u2) + dot(cross(f1, u1), cross(f2, u2));
    return std::acos(std::clamp((trace - 1.0) / 2.0, -1.0, 1.0));
}

struct ArmSample {
    HumanArmPose right;
    HandAxes link;
};

// The right arm of `p` at `pitch` and the link hand axes on its forearm.
ArmSample armSample(Posed const& p, double pitch) {
    WeaponAim const aim = along(p.state, aimAt(0.0, pitch));
    HumanArmPose const right = humanArmPoses(p.state, aim, k_now, {}, p.presentation).right;
    return {right, sidearmLinkHandAxes(p.state.spawn.suit_type,
                                       forearmBone(torsoSkeletonPose(p.state, aim.frame, {}), right,
                                                   BodySide::k_right))};
}

double turnToLink(ArmSample const& d) {
    return handTurn(d.right.hand_forward, d.right.hand_up, d.link.forward, d.link.up);
}

TEST(HumanArmPosesSidearmDrawTest, TheRightHandTurnsIntoTheLinkHandThenIntoTheHold) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        if (!hasSidearm(suit)) continue;
        for (double const pitch : {-60.0, 0.0, 60.0}) {
            SCOPED_TRACE(std::string(suit::name(suit)) + " pitch " + std::to_string(pitch));
            auto const at = [&](double t) {
                return armSample(
                    switching(suit, InventorySlot::k_melee, InventorySlot::k_weapon_1, t), pitch);
            };
            // Before 1/2 the hand settles toward the link hand, never far from it.
            EXPECT_LE(turnToLink(at(0.25)), std::max(turnToLink(at(0.02)), 0.2));
            EXPECT_LT(turnToLink(at(0.45)), turnToLink(at(0.25)));
            // On [1/2, 3/5) the hand is the link hand.
            for (double const t : {0.5, 0.55}) {
                ArmSample const d = at(t);
                expectNear(d.link.forward, d.right.hand_forward);
                expectNear(d.link.up, d.right.hand_up);
            }
            // At t = 1 the settled hold.
            HumanArmPose const settled =
                armSample(settledOn(suit, InventorySlot::k_weapon_1), pitch).right;
            HumanArmPose const done = at(1.0).right;
            expectNear(settled.wrist, done.wrist);
            expectNear(settled.hand_forward, done.hand_forward);
            expectNear(settled.hand_up, done.hand_up);
            // At 0.8, between the link hand and the held hand.
            ArmSample const mid = at(0.8);
            double const span =
                handTurn(mid.link.forward, mid.link.up, settled.hand_forward, settled.hand_up);
            EXPECT_LT(turnToLink(mid), span);
            EXPECT_LT(handTurn(mid.right.hand_forward, mid.right.hand_up, settled.hand_forward,
                               settled.hand_up),
                      span);
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

// `carrierState(suit)` putting the side arm away for `to`, `t_s` into the put-away.
Posed puttingAway(suit::SuitType suit, double t_s, InventorySlot to = InventorySlot::k_melee) {
    Posed p{carrierState(suit), {}};
    p.state.live.slots.current = static_cast<std::uint8_t>(to);
    p.presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    NanosecondI64 const d =
        slotStowDuration(suit, p.state.spawn.loadout.weapons, InventorySlot::k_weapon_1);
    p.state.live.slots.switched_at =
        k_now - std::llround(static_cast<double>(toNanos(d)) * t_s) * ns;
    return p;
}

TEST(HumanArmPosesSidearmPutAwayTest, TheClosedHandStraightensOntoTheLinkHandThenOpens) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        if (!hasSidearm(suit)) continue;
        for (double const pitch : {-60.0, 0.0, 60.0}) {
            SCOPED_TRACE(std::string(suit::name(suit)) + " pitch " + std::to_string(pitch));
            HumanArmPose const settled =
                armSample(settledOn(suit, InventorySlot::k_weapon_1), pitch).right;
            Posed const start = puttingAway(suit, 0.0);
            ASSERT_EQ(slotStowProgress(start.state, start.presentation, k_now), 0.0);
            ArmSample const s0 = armSample(start, pitch);
            EXPECT_EQ(s0.right.open_share, 0.0);
            expectNear(settled.hand_forward, s0.right.hand_forward, 1e-6);
            expectNear(settled.hand_up, s0.right.hand_up, 1e-6);
            EXPECT_EQ(armSample(puttingAway(suit, 0.07), pitch).right.open_share, 0.0);
            // The hand waits on the link hand over [2/15, 7/30).
            for (double const t_s : {0.15, 0.2}) {
                ArmSample const w = armSample(puttingAway(suit, t_s), pitch);
                expectNear(w.link.forward, w.right.hand_forward);
                expectNear(w.link.up, w.right.hand_up);
            }
            ArmSample const s30 = armSample(puttingAway(suit, 0.3), pitch);
            EXPECT_GT(s30.right.open_share, 0.0);
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

// Put away for an incoming tube gun: still on the link hand at 0.2, and at 0.3 the hand lies
// between the link hand and the hand-over grip it holds at `k_tube_in_end`.
TEST(HumanArmPosesSidearmPutAwayTest, TowardAnIncomingTubeGunTheHandLeavesTheLinkHandAfterTheGun) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        if (!hasSidearm(suit)) continue;
        if (!tubeSlotOf(carrierState(suit), InventorySlot::k_weapon_2).has_value()) continue;
        for (double const pitch : {-60.0, 0.0, 60.0}) {
            SCOPED_TRACE(std::string(suit::name(suit)) + " pitch " + std::to_string(pitch));
            auto const at = [&](double t_s) {
                return armSample(puttingAway(suit, t_s, InventorySlot::k_weapon_2), pitch);
            };
            ArmSample const waiting = at(0.2);
            expectNear(waiting.link.forward, waiting.right.hand_forward);
            expectNear(waiting.link.up, waiting.right.hand_up);
            ArmSample const mid = at(0.3);
            HumanArmPose const handed = at(k_tube_in_end).right;
            double const span =
                handTurn(mid.link.forward, mid.link.up, handed.hand_forward, handed.hand_up);
            EXPECT_LT(turnToLink(mid), span);
            EXPECT_LT(handTurn(mid.right.hand_forward, mid.right.hand_up, handed.hand_forward,
                               handed.hand_up),
                      span);
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

}  // namespace
}  // namespace unbound
