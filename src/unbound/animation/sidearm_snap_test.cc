#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/forearm_mount.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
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
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/forearm_hull.hpp"
#include "unbound/modelling/suit/forearm_mounts.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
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
constexpr std::array<weapon::WeaponType, 6> k_side_arms = {
    weapon::WeaponType::k_pistol,         weapon::WeaponType::k_shotgun,
    weapon::WeaponType::k_thumper,        weapon::WeaponType::k_ball_launcher,
    weapon::WeaponType::k_wrist_crossbow, weapon::WeaponType::k_wrist_crossbow_ex};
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
    put(InventorySlot::k_melee, weapon::WeaponType::k_melee, 1);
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
        weapon::WeaponType const blade = weapon::WeaponType::k_melee;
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
                expectSameBox(meleeRestBox(suit, weapon::WeaponType::k_melee, before),
                              meleeRestBox(suit, weapon::WeaponType::k_melee, after));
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

TEST(SidearmInHandBoxTest, IsTheHeldPoseOnASettledSideArmHold) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : k_side_arms) {
            Posed const p = settledOn(suit, InventorySlot::k_weapon_1, w);
            if (!sidearmSlot(p.state).has_value()) continue;
            for (double const pitch : k_pitches_deg) {
                SCOPED_TRACE(std::string(suit::name(suit)) + " " + std::string(weapon::name(w)) +
                             " pitch " + std::to_string(pitch));
                WeaponAim const aim = along(p.state, aimAt(0.0, pitch));
                HumanArmPose const right =
                    humanArmPoses(p.state, aim, k_now, {}, p.presentation).right;
                WeaponBoxPose const held = heldWeaponPose(p.state, aim);
                WeaponBoxPose const in_hand = sidearmInHandBox(suit, w, right);
                expectNear(held.center, in_hand.center);
                EXPECT_NEAR(dot(held.forward, in_hand.forward), 1.0, 1e-9);
                EXPECT_NEAR(dot(held.up, in_hand.up), 1.0, 1e-9);
                ++checked;
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// --- sidearmPivot ---

// The reference arm of sidearmPivot's \detail in the rest body frame.
HumanArmPose referenceArm(suit::SuitType suit, ForearmHull const& hull) {
    auto const point = [](FrameOffsetMm o) {
        return Vec3<Length>{MilliMeterF64{o.right}, MilliMeterF64{o.forward}, MilliMeterF64{o.up}};
    };
    auto const& joint = suitSkeleton(suit).joint;
    Vec3<double> const up{0.0, 0.0, 1.0};
    return HumanArmPose{.shoulder = point(joint[toUnderlying(Bone::k_right_upper_arm)]),
                        .elbow = hull.elbow,
                        .wrist = point(joint[toUnderlying(Bone::k_right_hand)]),
                        .hand_forward = hull.axis,
                        .hand_up = normalized(up - hull.axis * dot(up, hull.axis))};
}

BoneFrame restBone(ForearmHull const& hull) {
    return BoneFrame{.origin = hull.elbow,
                     .right = Vec3<double>{1.0, 0.0, 0.0},
                     .forward = Vec3<double>{0.0, 1.0, 0.0},
                     .up = Vec3<double>{0.0, 0.0, 1.0}};
}

// Criterion 4: the rest-frame pin is equidistant from the rest and reference attach points, on
// the ridge line, between the elbow and the hull's front edge.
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
            Vec3<double> const v = forearmRidgeDirection(hull);
            Vec3<Length> const off = pin - forearmRidgePoint(hull, hull.front_along);
            expectNear(Vec3<Length>{0.0 * mm, 0.0 * mm, 0.0 * mm}, off - v * dot(off, v));
            Length const along = dot(pin - hull.elbow, hull.axis);
            EXPECT_GE(along, 0.0 * mm);
            EXPECT_LE(along, hull.front_along);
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
        WeaponBoxPose in_hand = sidearmInHandBox(c.suit, c.w, c.arm);
        SidearmSnapPose const at0 = sidearmSnapPose(c.suit, c.w, c.forearm, c.arm, 0.0);
        SidearmSnapPose const at1 = sidearmSnapPose(c.suit, c.w, c.forearm, c.arm, 1.0);
        expectSameBox(rest, at0.gun);
        in_hand.half_extents = rest.half_extents;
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
        Vec3<Length> const r1 = sidearmAttachPoint(sidearmInHandBox(c.suit, c.w, c.arm), c.w) - pin;
        Vec3<double> const k = normalized(cross(r0, r1));
        for (double const s : {0.0, 0.1, 0.25, 0.5, 0.75, 0.9, 1.0}) {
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

// The strap runs from the pin to the attach point: its ends `center -/+ forward * half.z` are `P`
// and `A`; its axes orthonormal; its section the documented strap section.
TEST(SidearmSnapPoseTest, TheStrapJoinsThePinToTheAttachPoint) {
    for (SnapCase const& c : snapCases()) {
        SCOPED_TRACE(c.what);
        for (double const s : {0.0, 0.3, 0.6, 1.0}) {
            SidearmSnapPose const p = sidearmSnapPose(c.suit, c.w, c.forearm, c.arm, s);
            expectNear(p.pivot, p.strap.center - p.strap.forward * p.strap.half_extents.z);
            expectNear(sidearmAttachPoint(p.gun, c.w),
                       p.strap.center + p.strap.forward * p.strap.half_extents.z);
            expectOrthonormal(p.strap);
            expectNear(cross(p.strap.forward, p.strap.up), p.strap.right);
            EXPECT_QUANTITY_NEAR(p.strap.half_extents.x,
                                 MilliMeterF64{k_sidearm_strap_section.width} * 0.5, k_tol);
            EXPECT_QUANTITY_NEAR(p.strap.half_extents.y,
                                 MilliMeterF64{k_sidearm_strap_section.thickness} * 0.5, k_tol);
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
            expectSameBox(k_rigid.box(p.strap), q.strap);
            expectNear(k_rigid.point(p.pivot), q.pivot);
        }
    }
}

// Criterion 5: shares `s` and `s + 1e-6` give gun centres within 1e-3 mm.
TEST(SidearmSnapPoseTest, IsContinuousInTheShare) {
    for (SnapCase const& c : snapCases()) {
        SCOPED_TRACE(c.what);
        for (double const s : {0.0, 0.2, 0.5, 0.8, 1.0 - 1e-6}) {
            Vec3<Length> const a = sidearmSnapPose(c.suit, c.w, c.forearm, c.arm, s).gun.center;
            Vec3<Length> const b =
                sidearmSnapPose(c.suit, c.w, c.forearm, c.arm, s + 1e-6).gun.center;
            EXPECT_LE(magnitude(a - b), 1e-3 * mm) << s;
        }
    }
}

// The degenerate branch: an arm whose in-hand attach point lies on the pin's ray through the rest
// attach point (`A_h - P` parallel to `A_r - P`) still gives a finite, orthonormal pose.
TEST(SidearmSnapPoseTest, AnInHandAttachPointOnTheRestRayGivesAFiniteOrthonormalPose) {
    for (suit::SuitType const suit : k_suits) {
        GameArm const g = gameRightArm(settledOn(suit, InventorySlot::k_weapon_2), 0.0);
        for (weapon::WeaponType const w : k_side_arms) {
            SCOPED_TRACE(std::string(suit::name(suit)) + " " + std::string(weapon::name(w)));
            WeaponBoxPose const rest = sidearmRestBox(suit, w, g.forearm);
            Vec3<Length> const pin = sidearmPivot(suit, w, g.forearm);
            Vec3<Length> const r0 = sidearmAttachPoint(rest, w) - pin;
            // The in-hand box with the rest box's axes, moved so its attach point is
            // `pin + r0 * 1.5`: the box translates with the wrist.
            HumanArmPose arm = g.arm;
            arm.hand_forward = rest.forward;
            arm.hand_up = rest.right;
            Vec3<Length> const a_h = sidearmAttachPoint(sidearmInHandBox(suit, w, arm), w);
            arm.wrist = arm.wrist + (pin + r0 * 1.5 - a_h);
            Vec3<Length> const r1 = sidearmAttachPoint(sidearmInHandBox(suit, w, arm), w) - pin;
            ASSERT_NEAR(dot(normalized(r0), normalized(r1)), 1.0, 1e-12);
            for (double const s : {0.0, 0.5, 1.0}) {
                SidearmSnapPose const p = sidearmSnapPose(suit, w, g.forearm, arm, s);
                for (Vec3<Length> const& v : {p.gun.center, p.strap.center, p.pivot}) {
                    EXPECT_TRUE(std::isfinite(v.x.numerical_value_in(mm)));
                    EXPECT_TRUE(std::isfinite(v.y.numerical_value_in(mm)));
                    EXPECT_TRUE(std::isfinite(v.z.numerical_value_in(mm)));
                }
                expectOrthonormal(p.gun);
                expectOrthonormal(p.strap);
                EXPECT_QUANTITY_NEAR(magnitude(sidearmAttachPoint(p.gun, w) - pin),
                                     magnitude(r0) * (1.0 - s) + magnitude(r1) * s, k_tol);
            }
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

TEST(SidearmPutAwayHandShareTest, IsOneWhileTheHandOpensZeroFromTheSwingBackAndContinuous) {
    for (double const t : {-0.1, 0.0, 0.03, k_sidearm_open_end}) {
        EXPECT_EQ(sidearmPutAwayHandShare(t), 1.0) << t;
    }
    for (double const t : {k_sidearm_swing_back_end, 0.5, 1.0, 1.3}) {
        EXPECT_EQ(sidearmPutAwayHandShare(t), 0.0) << t;
    }
    EXPECT_LT(sidearmPutAwayHandShare(k_sidearm_open_end + 0.05), 1.0);
    EXPECT_GT(sidearmPutAwayHandShare(k_sidearm_swing_back_end - 0.05), 0.0);
    EXPECT_NEAR(sidearmPutAwayHandShare(k_sidearm_open_end + 1e-7), 1.0, 1e-6);
    EXPECT_NEAR(sidearmPutAwayHandShare(k_sidearm_swing_back_end - 1e-7), 0.0, 1e-6);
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
        EXPECT_GT(sidearmPutAwayOpenShare(k_sidearm_open_end / 2.0, e), 0.0);
        EXPECT_LT(sidearmPutAwayOpenShare(k_sidearm_open_end / 2.0, e), 1.0);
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

}  // namespace
}  // namespace unbound
