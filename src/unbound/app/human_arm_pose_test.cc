/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// animation/human_arm_pose.hpp (triggerGripPoint, leftSteadyPoint,
// meleeHandPoint, humanArmPoses), body_pose.hpp's posedBodyPartPoses, the right hand's reach to
// every held grip, and the stepWorld smoke of a heavy's medium weapon riding the large carrier.
#include "src/unbound/animation/human_arm_pose.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <optional>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/hand_carry.hpp"
#include "src/unbound/animation/hand_target.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_parts.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/magazine.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/hand.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

// The suits (light, medium, heavy) on which each demoted reach or turn promise still holds on the
// mannequin body; on the others it is measured, not promised.
constexpr std::array<bool, 3> k_standing_reach_holds = {false, false, false};
constexpr std::array<bool, 3> k_upright_reach_holds = {false, false, false};
constexpr std::array<bool, 3> k_outgoing_turn_holds = {true, false, true};

using namespace mp_units::si::unit_symbols;
using Category = weapon::WeaponCategoryType;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr double k_deg = std::numbers::pi / 180.0;
inline constexpr MilliMeterF64 k_tol = 1e-6 * mm;
inline constexpr MilliMeterF64 k_on_target = 0.01 * mm;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

void expectVecNear(Vec3<Length> const& expected, Vec3<Length> const& actual, Length tolerance) {
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, tolerance);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, tolerance);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, tolerance);
}

Length upperArm(suit::SuitType suit) {
    return MilliMeterF64{suitGeometry(suit).body_proportions.upper_arm_length};
}
Length forearm(suit::SuitType suit) {
    return MilliMeterF64{suitGeometry(suit).body_proportions.forearm_length};
}
Length reachOf(suit::SuitType suit) { return upperArm(suit) + forearm(suit); }

// Whether `target` lies in the two-bone annulus of `suit`'s arm from `shoulder`.
bool reachable(suit::SuitType suit, Vec3<Length> const& shoulder, Vec3<Length> const& target) {
    Length const d = magnitude(target - shoulder);
    return d <= reachOf(suit) && d >= abs(upperArm(suit) - forearm(suit));
}

SlotWeapons emptyWeapons() {
    SlotWeapons weapons{};
    weapons.fill(weapon::WeaponType::k_none);
    weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = weapon::WeaponType::k_sword;
    return weapons;
}

PlayerState holding(suit::SuitType suit, SlotWeapons const& weapons, InventorySlot current) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.spawn.loadout.weapons = weapons;
    state.live.slots.current = static_cast<std::uint8_t>(current);
    state.live.look.laser_warmup_ns = k_laser_warmup_ns;
    state.live.look.guided = current != InventorySlot::k_arm;
    if (current == InventorySlot::k_arm) state.live.arm.item = ArmItem::k_weapon;
    return state;
}

// The aim along `view` from `state`'s eye, target 10 m out.
WeaponAim aimAlong(PlayerState const& state, Vec3<double> const& view) {
    return weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
}

std::vector<Vec3<double>> aimClasses() {
    std::vector<Vec3<double>> aims;
    for (double const yaw_deg : {0.0, 125.0}) {
        for (double const pitch_deg : {-30.0, 0.0, 30.0}) {
            aims.push_back(aimDirFromYawPitch(yaw_deg * k_deg, pitch_deg * k_deg));
        }
    }
    return aims;
}

// The `kind` part on `side` of `poses`.
BodyPartPose const& partOf(BodyPartPoses const& poses, BodyPartKind kind, BodySide side) {
    for (std::size_t i = 0; i < poses.count; ++i) {
        if (poses.parts[i].kind == kind && poses.parts[i].side == side) return poses.parts[i];
    }
    ADD_FAILURE() << "no part of kind " << static_cast<int>(kind);
    return poses.parts[0];
}

// The suit's `wrist_to_palm` as a length.
Length toPalm(suit::SuitType suit) { return MilliMeterF64{suitHand(suit).wrist_to_palm}; }

// A hand target of humanArmPoses' \detail: palm point, the hand's forward and up, the grip.
struct Hand {
    Vec3<Length> palm;
    Vec3<double> forward;
    Vec3<double> up;
    HandGrip grip = HandGrip::k_relaxed;
};

// World up made orthogonal to `forward` and normalised (every aim here is well off vertical).
Vec3<double> levelUpOf(Vec3<double> const& forward) {
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    return normalized(world_up - forward * dot(world_up, forward));
}

// The `k_grip` target on the gun pose `box` of `w` for the hand on `side`.
Hand gripHand(suit::SuitType suit, WeaponBoxPose const& box, weapon::WeaponType w, BodySide side) {
    bool const left = side == BodySide::k_left;
    return Hand{.palm = gripPalmPoint(box, w, suit, side),
                .forward = box.forward,
                .up = left ? box.right * -1.0 : box.right,
                .grip = left ? HandGrip::k_fist : HandGrip::k_trigger};
}

// A fist whose wrist is `wrist`, pointing along `forward` with the back of the hand level-up.
Hand fistFromWrist(suit::SuitType suit, Vec3<Length> const& wrist, Vec3<double> const& forward) {
    return Hand{.palm = wrist + forward * toPalm(suit),
                .forward = forward,
                .up = levelUpOf(forward),
                .grip = HandGrip::k_fist};
}

// The `k_ready` target of `side` from the static body: palm on the rest wrist plus the forearm's
// direction times `wrist_to_palm`, back of the hand up, relaxed.
Hand readyHand(suit::SuitType suit, BodyPartPoses const& body, BodySide side);

// The blend rule of humanArmPoses' \detail (no degenerate case arises in these tests).
Hand blendHand(Hand const& a, Hand const& b, double s) {
    Vec3<double> const forward = normalized(a.forward + (b.forward - a.forward) * s);
    Vec3<double> const mixed_up = a.up + (b.up - a.up) * s;
    return Hand{.palm = a.palm + (b.palm - a.palm) * s,
                .forward = forward,
                .up = normalized(mixed_up - forward * dot(mixed_up, forward)),
                .grip = s >= 0.5 ? b.grip : a.grip};
}

// The left hand's turn rule of humanArmPoses' \detail: detail::turnedHand(a, b, s, K.right,
// -K.right) with K the chest bone of the rest torso (no body motion).
Hand turnHand(Hand const& a, Hand const& b, double s, PlayerState const& state,
              WeaponAim const& aim) {
    Vec3<double> const right =
        torsoSkeletonPose(state, aim.frame, BodyMotion{}).bones[toUnderlying(Bone::k_chest)].right;
    auto const target = [](Hand const& h) {
        return detail::HandTarget{.palm = h.palm, .forward = h.forward, .up = h.up, .grip = h.grip};
    };
    detail::HandTarget const t = detail::turnedHand(target(a), target(b), s, right, right * -1.0);
    return Hand{.palm = t.palm, .forward = t.forward, .up = t.up, .grip = t.grip};
}

bool isArmKind(BodyPartKind kind) {
    return kind == BodyPartKind::k_upper_arm || kind == BodyPartKind::k_elbow_joint ||
           kind == BodyPartKind::k_forearm || kind == BodyPartKind::k_hand;
}

Hand readyHand(suit::SuitType suit, BodyPartPoses const& body, BodySide side) {
    Vec3<Length> const wrist = partOf(body, BodyPartKind::k_forearm, side).b;
    Vec3<double> const forward =
        normalized(wrist - partOf(body, BodyPartKind::k_elbow_joint, side).a);
    return Hand{.palm = wrist + forward * toPalm(suit),
                .forward = forward,
                .up = levelUpOf(forward),
                .grip = HandGrip::k_relaxed};
}

void expectDirNear(Vec3<double> const& expected, Vec3<double> const& actual, double tolerance) {
    EXPECT_NEAR(expected.x, actual.x, tolerance);
    EXPECT_NEAR(expected.y, actual.y, tolerance);
    EXPECT_NEAR(expected.z, actual.z, tolerance);
}

// Every arm's hand axes are unit and orthogonal.
void expectHandAxesOrthonormal(HumanArmPose const& arm) {
    EXPECT_NEAR(dot(arm.hand_forward, arm.hand_forward), 1.0, 1e-9);
    EXPECT_NEAR(dot(arm.hand_up, arm.hand_up), 1.0, 1e-9);
    EXPECT_NEAR(dot(arm.hand_forward, arm.hand_up), 0.0, 1e-9);
}

void expectReadyArm(HumanArmPose const& arm, BodyPartPoses const& body, BodySide side) {
    EXPECT_EQ(arm.hold, HandHold::k_ready);
    EXPECT_EQ(arm.grip, HandGrip::k_relaxed);
    expectVecNear(partOf(body, BodyPartKind::k_elbow_joint, side).a, arm.elbow, k_tol);
    expectVecNear(partOf(body, BodyPartKind::k_forearm, side).b, arm.wrist, k_tol);
    expectDirNear(normalized(arm.wrist - arm.elbow), arm.hand_forward, 1e-9);
    expectHandAxesOrthonormal(arm);
}

void expectSegmentLengths(suit::SuitType suit, HumanArmPose const& arm) {
    EXPECT_NEAR(
        (magnitude(arm.elbow - arm.shoulder) / upperArm(suit)).numerical_value_in(mp_units::one),
        1.0, 1e-6);
    EXPECT_NEAR(
        (magnitude(arm.wrist - arm.elbow) / forearm(suit)).numerical_value_in(mp_units::one), 1.0,
        1e-6);
}

// An arm reaching for the hand target `target`: segment lengths kept, the target's hand axes and
// grip, and the wrist on `palm - forward * wrist_to_palm` (so the palm on `palm`) whenever that
// wrist is reachable.
// At the arm's inner reach (humanArmPoses' "Inner reach" paragraph) the hand turns about the palm
// instead: the palm stays on the target, the wrist lands on `r_in`, and the turn stays in the plane
// of the target's forward and `palm - shoulder`.
void expectReachingFor(suit::SuitType suit, HumanArmPose const& arm, Hand const& target) {
    expectSegmentLengths(suit, arm);
    expectHandAxesOrthonormal(arm);
    EXPECT_EQ(target.grip, arm.grip);
    Length const r_in = abs(upperArm(suit) - forearm(suit));
    if (magnitude(target.palm - target.forward * toPalm(suit) - arm.shoulder) < r_in) {
        expectVecNear(target.palm, palmCenter(suit, arm), k_on_target);
        EXPECT_QUANTITY_NEAR(r_in, magnitude(arm.wrist - arm.shoulder), k_on_target);
        Vec3<double> const normal = cross(target.forward, normalized(target.palm - arm.shoulder));
        EXPECT_NEAR(dot(arm.hand_forward, normal), 0.0, 1e-9);
        return;
    }
    expectDirNear(target.forward, arm.hand_forward, 1e-9);
    expectDirNear(target.up, arm.hand_up, 1e-9);
    expectVecNear(arm.wrist + arm.hand_forward * toPalm(suit), palmCenter(suit, arm), k_tol);
    Vec3<Length> const wrist = target.palm - target.forward * toPalm(suit);
    if (!reachable(suit, arm.shoulder, wrist)) return;
    expectVecNear(wrist, arm.wrist, k_on_target);
    expectVecNear(target.palm, palmCenter(suit, arm), k_on_target);
}

// --- leftSteadyPoint ---

// Forward +x, right -y, up +z; x/y/z half extents 30/40/150 mm. A = (-100, 30, 960),
// F = (100, 30, 960) (whole mm, exact in double).
WeaponBoxPose const k_steady_box{Vec3<Length>{0.0 * mm, 0.0 * mm, 1000.0 * mm},
                                 Vec3<double>{1.0, 0.0, 0.0}, Vec3<double>{0.0, -1.0, 0.0},
                                 Vec3<double>{0.0, 0.0, 1.0},
                                 Vec3<Length>{30.0 * mm, 40.0 * mm, 150.0 * mm}};
Vec3<Length> const k_edge_a{-100.0 * mm, 30.0 * mm, 960.0 * mm};
Vec3<Length> const k_edge_f{100.0 * mm, 30.0 * mm, 960.0 * mm};

// ISSUE 26-09-28-19 Human arm and hand pose test/doc nits
TEST(LeftSteadyPointTest, TheFrontEndWithinReachIsTheFrontEnd) {
    Vec3<Length> const shoulder{-50.0 * mm, 250.0 * mm, 1200.0 * mm};
    std::optional<Vec3<Length>> const p = leftSteadyPoint(k_steady_box, shoulder, 1000.0 * mm);
    ASSERT_TRUE(p.has_value());
    expectVecNear(k_edge_f, *p, k_tol);
}

TEST(LeftSteadyPointTest, APartlyReachableEdgeGivesItsFrontmostReachablePoint) {
    Vec3<Length> const shoulder{-150.0 * mm, 230.0 * mm, 1100.0 * mm};
    Length const reach = 0.5 * (magnitude(k_edge_a - shoulder) + magnitude(k_edge_f - shoulder));
    std::optional<Vec3<Length>> const p = leftSteadyPoint(k_steady_box, shoulder, reach);
    ASSERT_TRUE(p.has_value());
    EXPECT_QUANTITY_NEAR(reach, magnitude(*p - shoulder), k_tol);
    // On the segment A..F.
    Vec3<Length> const edge = k_edge_f - k_edge_a;
    double const s = (dot(*p - k_edge_a, edge) / dot(edge, edge)).numerical_value_in(mp_units::one);
    EXPECT_GE(s, 0.0);
    EXPECT_LE(s, 1.0);
    expectVecNear(k_edge_a + edge * s, *p, k_tol);
    // Every segment point nearer F is out of reach.
    for (int i = 1; i <= 20; ++i) {
        double const t = s + ((1.0 - s) * i / 20.0);
        EXPECT_GT(magnitude(k_edge_a + edge * t - shoulder), reach) << t;
    }
}

TEST(LeftSteadyPointTest, AnEdgeOutOfReachIsNullopt) {
    Vec3<Length> const shoulder{0.0 * mm, 2000.0 * mm, 1000.0 * mm};
    EXPECT_FALSE(leftSteadyPoint(k_steady_box, shoulder, 500.0 * mm).has_value());
}

TEST(LeftSteadyPointTest, OnlyTheRearEndAtExactlyTheReachIsThatEnd) {
    Vec3<Length> const shoulder{-200.0 * mm, 30.0 * mm, 960.0 * mm};
    // The reach is the rear end's own computed distance, so A is within it by construction.
    std::optional<Vec3<Length>> const p =
        leftSteadyPoint(k_steady_box, shoulder, magnitude(k_edge_a - shoulder));
    ASSERT_TRUE(p.has_value());
    expectVecNear(k_edge_a, *p, k_tol);
}

TEST(LeftSteadyPointTest, TheFrontEndAtExactlyTheReachIsThatEnd) {
    Vec3<Length> const shoulder{200.0 * mm, 30.0 * mm, 960.0 * mm};
    std::optional<Vec3<Length>> const p =
        leftSteadyPoint(k_steady_box, shoulder, magnitude(k_edge_f - shoulder));
    ASSERT_TRUE(p.has_value());
    expectVecNear(k_edge_f, *p, k_tol);
}

// --- meleeHandPoint ---

PlayerState swinging(suit::SuitType suit, double yaw_rad, double pitch_rad) {
    PlayerState state = holding(suit, defaultLoadout(suit).weapons, InventorySlot::k_melee);
    state.live.melee.swing_yaw = yawToQuantum(yaw_rad);
    state.live.melee.swing_pitch = pitchToQuantum(pitch_rad);
    return state;
}

// The left shoulder of the swing's own frame as meleeHandPoint's \detail states it.
Vec3<Length> swingLeftShoulder(PlayerState const& state) {
    BodyProportions const& p = suitGeometry(state.spawn.suit_type).body_proportions;
    Vec3<double> const right =
        detail::headingBasis(aimDirFromYawPitch(yawFromQuantum(state.live.melee.swing_yaw), 0.0))
            .right;
    Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                            state.live.body.position.z};
    return feet - right * MilliMeterF64{p.shoulder_half_width} +
           Vec3<Length>{0.0 * mm, 0.0 * mm, MilliMeterF64{p.shoulder_up}};
}

// The swing direction at `progress` of `state`'s latched melee swing.
Vec3<double> meleeSwingDirAt(PlayerState const& state, double progress) {
    weapon::Melee const& spec =
        meleeOf(state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)]);
    double const h = std::acos(std::clamp(spec.half_angle_cos, -1.0, 1.0));
    return meleeSwingDirection(yawFromQuantum(state.live.melee.swing_yaw),
                               pitchFromQuantum(state.live.melee.swing_pitch),
                               h - (2.0 * h * progress));
}

Vec3<Length> meleeHandTarget(PlayerState const& state, double progress) {
    Vec3<Length> const pivot =
        eyePoint(state) - Vec3<Length>{0.0 * mm, 0.0 * mm, k_melee_pivot_below_eye_mm};
    return pivot + meleeSwingDirAt(state, progress) * forearm(state.spawn.suit_type);
}

TEST(MeleeHandPointTest, StaysWithinTheArmsReachOfTheSwingFramesLeftShoulder) {
    for (suit::SuitType const suit : k_suits) {
        for (double const pitch_deg : {-45.0, 0.0, 45.0}) {
            PlayerState const state = swinging(suit, 40.0 * k_deg, pitch_deg * k_deg);
            for (double const progress : {0.0, 0.5, 1.0}) {
                EXPECT_LE(magnitude(meleeHandPoint(state, progress) - swingLeftShoulder(state)),
                          reachOf(suit) + k_tol)
                    << suit::name(suit) << " pitch " << pitch_deg << " progress " << progress;
            }
        }
    }
}

TEST(MeleeHandPointTest, EqualsTheSwingTargetWheneverItIsWithinReach) {
    int reachable_cases = 0;
    for (suit::SuitType const suit : k_suits) {
        for (double const pitch_deg : {-45.0, 0.0, 45.0}) {
            PlayerState const state = swinging(suit, 40.0 * k_deg, pitch_deg * k_deg);
            for (double const progress : {0.0, 0.25, 0.5, 0.75, 1.0}) {
                Vec3<Length> const target = meleeHandTarget(state, progress);
                if (!reachable(suit, swingLeftShoulder(state), target)) continue;
                ++reachable_cases;
                expectVecNear(target, meleeHandPoint(state, progress), k_on_target);
            }
        }
    }
    EXPECT_GT(reachable_cases, 0);
}

// --- humanArmPoses: the hold table ---

struct HoldCase {
    suit::SuitType suit;
    SlotWeapons weapons;
    InventorySlot slot;
};

// Default loadouts in every slot, plus carrierClass's two documented examples.
std::vector<HoldCase> holdCases() {
    std::vector<HoldCase> cases;
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = defaultLoadout(suit).weapons;
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            auto const slot = static_cast<InventorySlot>(i);
            if (!suitHasSlot(suit, slot)) continue;
            cases.push_back({suit, weapons, slot});
        }
        SlotWeapons with_railgun = weapons;
        with_railgun[static_cast<std::size_t>(InventorySlot::k_arm)] =
            weapon::WeaponType::k_railgun;
        cases.push_back({suit, with_railgun, InventorySlot::k_arm});
    }
    SlotWeapons two_mediums = emptyWeapons();
    two_mediums[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_chaingun_m;
    two_mediums[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_disc_launcher_m;
    cases.push_back({suit::SuitType::k_heavy, two_mediums, InventorySlot::k_weapon_3});
    cases.push_back({suit::SuitType::k_heavy, two_mediums, InventorySlot::k_weapon_4});
    SlotWeapons three_pistols = emptyWeapons();
    for (InventorySlot const s :
         {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3}) {
        three_pistols[static_cast<std::size_t>(s)] = weapon::WeaponType::k_pistol;
    }
    for (InventorySlot const s :
         {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3}) {
        cases.push_back({suit::SuitType::k_medium, three_pistols, s});
    }
    return cases;
}

// The held grip box `B` of `slot` (the firing pose with the grip half extents).
WeaponBoxPose gripBox(PlayerState const& state, WeaponAim const& aim, InventorySlot slot) {
    WeaponBoxPose box = firingWeaponPose(state, aim, slot);
    box.half_extents = weaponFrameVec(
        weaponGripHalfExtents(state.spawn.loadout.weapons[static_cast<std::size_t>(slot)]));
    return box;
}

// The open fingers' reach ahead of the palm centre: palm half length plus the mitt's two lengths.
Length fingerReach(suit::SuitType suit) {
    HandGeometry const& g = suitHand(suit);
    DigitGeometry const& mitt = g.digits[static_cast<std::size_t>(Digit::k_mitt)];
    return MilliMeterF64{g.palm_half.forward + mitt.proximal_length + mitt.distal_length};
}

// The steadying palm centre's largest distance ahead of `b`'s centre (humanArmPoses' `k_steady`
// row, `m`): behind the muzzle, but never overlapping the settled right hand.
Length steadyAhead(suit::SuitType suit, WeaponBoxPose const& b, weapon::WeaponType w) {
    Length const z = b.half_extents.z;
    Length const before_muzzle = std::min(z * (2.0 / 3.0), z - fingerReach(suit));
    Length const after_right =
        MilliMeterF64{weaponTriggerBox(w, weapon::describe(w).category)->offset.forward} +
        detail::handForwardReach(suit, HandGrip::k_trigger) +
        MilliMeterF64{suitHand(suit).palm_half.forward};
    return std::max(before_muzzle, after_right);
}

// How far inward of `B`'s bottom-left edge line the steadying palm centre sits: `a - t`.
Length steadyInward(suit::SuitType suit) {
    HandGeometry const& g = suitHand(suit);
    return MilliMeterF64{g.palm_half.right -
                         g.digits[static_cast<std::size_t>(Digit::k_thumb)].half_thickness};
}

// The steady target of humanArmPoses' \detail for the left shoulder `shoulder`: the
// wrist `leftSteadyPoint` gives on `B` moved down by `detail::steadyWristDepth`, back by
// `wrist_to_palm + 2/3 z - m` and inward by `a - t`, the palm `wrist_to_palm` ahead of it along the
// hand turned forward-up by `detail::steadyTilt`, cradling, back of the hand down; nullopt when the
// edge is out of reach. (`behind` is `2/3 z - m`.)
std::optional<Hand> steadyHand(PlayerState const& state, WeaponAim const& aim, InventorySlot slot,
                               Vec3<Length> const& shoulder) {
    suit::SuitType const suit = state.spawn.suit_type;
    WeaponBoxPose const b = gripBox(state, aim, slot);
    WeaponBoxPose shifted = b;
    Length const behind =
        b.half_extents.z * (2.0 / 3.0) -
        steadyAhead(suit, b, state.spawn.loadout.weapons[static_cast<std::size_t>(slot)]);
    shifted.center = b.center - b.up * detail::steadyWristDepth(suit) -
                     b.forward * (toPalm(suit) + behind) + b.right * steadyInward(suit);
    std::optional<Vec3<Length>> const wrist =
        leftSteadyPoint(shifted, shoulder, reachOf(suit) * k_steady_reach_fraction);
    if (!wrist.has_value()) return std::nullopt;
    double const tilt = detail::steadyTilt(suit);
    Vec3<double> const forward = b.forward * std::cos(tilt) + b.up * std::sin(tilt);
    return Hand{.palm = *wrist + forward * toPalm(suit),
                .forward = forward,
                .up = b.forward * std::sin(tilt) - b.up * std::cos(tilt),
                .grip = HandGrip::k_cradle};
}

// The left hand's steady weight of `settledHoldArms` for the gun in `slot` held at its firing pose:
// the smaller of the reach weight and the pitch weight of the suit's steady interval.
double heldSteadyWeight(PlayerState const& state, WeaponAim const& aim, InventorySlot slot,
                        Vec3<Length> const& shoulder) {
    weapon::WeaponType const w = state.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
    return std::min(
        steadyWeight(steadyMargin(
            state.spawn.suit_type, firingWeaponPose(state, aim, slot), w,
            carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, slot), shoulder)),
        steadyPitchWeight(steadyPitchInterval(state.spawn.suit_type, w),
                          steadyViewPitchDeg(state)));
}

// The left hand's support target on the side arm in `slot` held at its firing pose.
Hand supportHand(PlayerState const& state, WeaponAim const& aim, InventorySlot slot) {
    detail::HandTarget const t =
        supportHandTarget(state.spawn.suit_type, gripBox(state, aim, slot),
                          state.spawn.loadout.weapons[static_cast<std::size_t>(slot)]);
    return Hand{.palm = t.palm, .forward = t.forward, .up = t.up, .grip = t.grip};
}

// The left hand's support weight of `settledHoldArms` for the side arm in `slot`: the smaller of
// the support's reach weight and the pitch weight of the suit's interval for it.
double heldSupportWeight(PlayerState const& state, WeaponAim const& aim, InventorySlot slot,
                         Vec3<Length> const& shoulder) {
    weapon::WeaponType const w = state.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
    return std::min(
        steadyWeight(supportMargin(state.spawn.suit_type, gripBox(state, aim, slot), w, shoulder)),
        steadyPitchWeight(steadyPitchInterval(state.spawn.suit_type, w),
                          steadyViewPitchDeg(state)));
}

// The laser target of humanArmPoses' \detail for the left shoulder `shoulder`.
Hand laserHand(suit::SuitType suit, Vec3<Length> const& shoulder, WeaponAim const& aim) {
    return fistFromWrist(suit, shoulder + aim.frame * (reachOf(suit) * k_laser_reach_fraction),
                         aim.frame);
}

// The hold table of humanArmPoses' \detail after the switch completed and with no swing.
void expectHoldTable(PlayerState const& state, WeaponAim const& aim, HumanArmPoses const& arms) {
    suit::SuitType const suit = state.spawn.suit_type;
    auto const slot = static_cast<InventorySlot>(state.live.slots.current);
    BodyPartPoses const body = bodyPartPoses(state, aim.frame);
    expectVecNear(partOf(body, BodyPartKind::k_shoulder_joint, BodySide::k_left).a,
                  arms.left.shoulder, k_tol);
    expectVecNear(partOf(body, BodyPartKind::k_shoulder_joint, BodySide::k_right).a,
                  arms.right.shoulder, k_tol);
    Category const c = carrierClass(suit, state.spawn.loadout.weapons, slot);
    switch (c) {
        case Category::k_side_arm:
        case Category::k_small:
        case Category::k_medium: {
            EXPECT_EQ(arms.right.hold, HandHold::k_grip);
            expectReachingFor(suit, arms.right,
                              gripHand(suit, firingWeaponPose(state, aim, slot),
                                       state.spawn.loadout.weapons[static_cast<std::size_t>(slot)],
                                       BodySide::k_right));
            if (c == Category::k_side_arm) {
                double const w = heldSupportWeight(state, aim, slot, arms.left.shoulder);
                Hand const support = supportHand(state, aim, slot);
                if (w <= 0.0) {
                    expectReadyArm(arms.left, body, BodySide::k_left);
                } else if (w >= 1.0) {
                    EXPECT_EQ(arms.left.hold, HandHold::k_support);
                    expectReachingFor(suit, arms.left, support);
                } else {
                    EXPECT_EQ(arms.left.hold, w >= 0.5 ? HandHold::k_support : HandHold::k_ready);
                    expectReachingFor(
                        suit, arms.left,
                        turnHand(readyHand(suit, body, BodySide::k_left), support, w, state, aim));
                }
                break;
            }
            double const w = heldSteadyWeight(state, aim, slot, arms.left.shoulder);
            std::optional<Hand> const steady = steadyHand(state, aim, slot, arms.left.shoulder);
            if (w <= 0.0) {
                expectReadyArm(arms.left, body, BodySide::k_left);
            } else if (w >= 1.0) {
                ASSERT_TRUE(steady.has_value());
                EXPECT_EQ(arms.left.hold, HandHold::k_steady);
                expectReachingFor(suit, arms.left, *steady);
            } else {
                ASSERT_TRUE(steady.has_value());
                EXPECT_EQ(arms.left.hold, w >= 0.5 ? HandHold::k_steady : HandHold::k_ready);
                expectReachingFor(
                    suit, arms.left,
                    turnHand(readyHand(suit, body, BodySide::k_left), *steady, w, state, aim));
            }
            break;
        }
        case Category::k_large:
        case Category::k_arm:
            if (std::optional<HandCarryBox> const carry = handCarryBox(state, aim, k_now)) {
                EXPECT_EQ(arms.right.hold, HandHold::k_grip);
                expectReachingFor(
                    suit, arms.right,
                    gripHand(suit, carry->box,
                             state.spawn.loadout.weapons[static_cast<std::size_t>(carry->slot)],
                             BodySide::k_right));
            } else {
                expectReadyArm(arms.right, body, BodySide::k_right);
            }
            EXPECT_EQ(arms.left.hold, HandHold::k_laser);
            expectReachingFor(suit, arms.left, laserHand(suit, arms.left.shoulder, aim));
            break;
        default:
            expectReadyArm(arms.left, body, BodySide::k_left);
            expectReadyArm(arms.right, body, BodySide::k_right);
            break;
    }
}

TEST(HumanArmPosesTest, EveryCarrierClassHoldsPerTheTableAfterTheSwitch) {
    std::array<int, static_cast<std::size_t>(Category::k_count)> seen{};
    for (HoldCase const& hc : holdCases()) {
        PlayerState const state = holding(hc.suit, hc.weapons, hc.slot);
        ++seen[static_cast<std::size_t>(carrierClass(hc.suit, hc.weapons, hc.slot))];
        for (Vec3<double> const& view : aimClasses()) {
            WeaponAim const aim = aimAlong(state, view);
            SCOPED_TRACE(::testing::Message()
                         << suit::name(hc.suit) << " slot " << static_cast<int>(hc.slot) << " aim "
                         << view.x << "," << view.y << "," << view.z);
            expectHoldTable(state, aim, humanArmPoses(state, aim, k_now));
        }
    }
    for (Category const c : {Category::k_melee, Category::k_side_arm, Category::k_small,
                             Category::k_medium, Category::k_large, Category::k_arm}) {
        EXPECT_GT(seen[static_cast<std::size_t>(c)], 0) << static_cast<int>(c);
    }
}

TEST(HumanArmPosesTest, AnEmptyCurrentSlotLeavesBothArmsReady) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = holding(suit, emptyWeapons(), InventorySlot::k_weapon_1);
        WeaponAim const aim = aimAlong(state, aimDirFromYawPitch(0.3, 0.2));
        HumanArmPoses const arms = humanArmPoses(state, aim, k_now);
        BodyPartPoses const body = bodyPartPoses(state, aim.frame);
        expectReadyArm(arms.left, body, BodySide::k_left);
        expectReadyArm(arms.right, body, BodySide::k_right);
    }
}

TEST(HumanArmPosesTest, AMeleeSwingPutsTheLeftHandOnTheSwingUntilItsProgressReachesOne) {
    for (suit::SuitType const suit : k_suits) {
        // A heavy's mortar (laser) or a light's pistol (ready left arm) in the current slot.
        SlotWeapons const weapons = defaultLoadout(suit).weapons;
        for (std::size_t i = 1; i < k_inventory_slot_count; ++i) {
            auto const slot = static_cast<InventorySlot>(i);
            if (!suitHasSlot(suit, slot) || weapons[i] == weapon::WeaponType::k_none) continue;
            double const yaw = 50.0 * k_deg;
            PlayerState state = holding(suit, weapons, slot);
            state.live.melee.swing_yaw = yawToQuantum(yaw);
            state.live.melee.swing_pitch = pitchToQuantum(10.0 * k_deg);
            weapon::WeaponType const blade = weapons[0];
            state.live.melee.cooldown_remaining = meleeCooldown(blade) - (meleeOf(blade).swing / 2);
            std::optional<double> const q = meleeSwingProgress(state);
            ASSERT_TRUE(q.has_value());
            ASSERT_LT(*q, 1.0);
            // Same heading as the latched swing, so both frames share the left shoulder.
            WeaponAim const aim = aimAlong(state, aimDirFromYawPitch(yaw, 0.0));
            HumanArmPoses const arms = humanArmPoses(state, aim, k_now);
            EXPECT_EQ(arms.left.hold, HandHold::k_melee) << suit::name(suit) << " slot " << i;
            double const a = meleeArcProgress(*q);
            expectReachingFor(
                suit, arms.left,
                fistFromWrist(suit, meleeHandPoint(state, a), meleeSwingDirAt(state, a)));

            // Faded (progress 1): the table again.
            state.live.melee.cooldown_remaining = 1 * ns;
            ASSERT_TRUE(meleeSwingProgress(state).has_value());
            ASSERT_EQ(*meleeSwingProgress(state), 1.0);
            expectHoldTable(state, aim, humanArmPoses(state, aim, k_now));
        }
    }
}

// slotSwitchProgress runs on the destination's
// slotSwitchDuration -- 0 at the stamp, non-decreasing, below 1 on every tick before the first tick
// at or after the stamp plus that duration (the switch gate's admitting tick) and exactly 1 there.
// The side arm (k_weapon_1) and a small weapon (k_weapon_2) on every suit; the slot switched from
// plays no part.
TEST(SlotSwitchProgressTest, ReachesOneExactlyOnTheFirstTickAtOrAfterTheDestinationsDuration) {
    SlotWeapons weapons{};
    weapons.fill(weapon::WeaponType::k_none);
    weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = weapon::WeaponType::k_sword;
    weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] = weapon::WeaponType::k_pistol;
    weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] = weapon::WeaponType::k_chaingun_s;
    TickPoint const stamp = k_now;
    for (suit::SuitType const suit : k_suits) {
        ASSERT_EQ(carrierClass(suit, weapons, InventorySlot::k_weapon_1),
                  weapon::WeaponCategoryType::k_side_arm);
        ASSERT_EQ(carrierClass(suit, weapons, InventorySlot::k_weapon_2),
                  weapon::WeaponCategoryType::k_small);
        for (InventorySlot const to : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2}) {
            std::int64_t const d = toNanos(slotSwitchDuration(suit, weapons, to));
            std::int64_t const n = (d + k_physics_tick_ns - 1) / k_physics_tick_ns;
            for (InventorySlot const from :
                 {InventorySlot::k_melee, InventorySlot::k_weapon_1, InventorySlot::k_weapon_2}) {
                if (from == to) continue;
                PlayerState state = holding(suit, weapons, to);
                AgentPresentation presentation;
                presentation.previous_slot = static_cast<std::uint8_t>(from);
                state.live.slots.switched_at = stamp;
                double last = -1.0;
                for (std::int64_t k = 0; k <= n; ++k) {
                    double const p = slotSwitchProgress(state, stamp + k * k_physics_tick_ns * ns);
                    EXPECT_GE(p, last) << suit::name(suit) << " tick " << k;
                    if (k == 0) EXPECT_EQ(p, 0.0) << suit::name(suit);
                    if (k < n) EXPECT_LT(p, 1.0) << suit::name(suit) << " tick " << k;
                    if (k == n) EXPECT_EQ(p, 1.0) << suit::name(suit);
                    last = p;
                }
            }
        }
        EXPECT_LT(slotSwitchDuration(suit, weapons, InventorySlot::k_weapon_1),
                  slotSwitchDuration(suit, weapons, InventorySlot::k_weapon_2));
    }
}

TEST(HumanArmPosesTest, HalfwayThroughASwitchEveryTargetIsTheMidpointFromTheReadyWrist) {
    for (HoldCase const& hc : holdCases()) {
        PlayerState state = holding(hc.suit, hc.weapons, hc.slot);
        NanosecondI64 const duration = slotSwitchDuration(hc.suit, hc.weapons, hc.slot);
        state.live.slots.switched_at = k_now - (duration / 2);
        ASSERT_NEAR(slotSwitchProgress(state, k_now), 0.5, 1e-12);
        WeaponAim const aim = aimAlong(state, aimDirFromYawPitch(0.4, 15.0 * k_deg));
        SCOPED_TRACE(::testing::Message()
                     << suit::name(hc.suit) << " slot " << static_cast<int>(hc.slot));
        HumanArmPoses const arms = humanArmPoses(state, aim, k_now);
        HumanArmPoses const settled = humanArmPoses(state, aim, k_now + duration);
        BodyPartPoses const body = bodyPartPoses(state, aim.frame);
        weapon::WeaponCategoryType const carrier =
            carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, hc.slot);
        bool const carried = carriedHandSlot(state, AgentPresentation{}).has_value();
        for (auto const& [arm, done, side] :
             {std::tuple{arms.left, settled.left, BodySide::k_left},
              std::tuple{arms.right, settled.right, BodySide::k_right}}) {
            EXPECT_EQ(arm.hold, done.hold);
            // A right hand keeping the hand gun in its carry follows the Carry rule instead: it
            // grips the carry box's gun.
            if (side == BodySide::k_right && carried) {
                std::optional<HandCarryBox> const c =
                    handCarryBox(state, aim, k_now, {}, AgentPresentation{});
                ASSERT_TRUE(c.has_value());
                EXPECT_EQ(arm.hold, HandHold::k_grip);
                expectReachingFor(
                    hc.suit, arm,
                    gripHand(hc.suit, c->box, hc.weapons[static_cast<std::size_t>(c->slot)], side));
                continue;
            }
            if (done.hold == HandHold::k_ready) {
                expectReadyArm(arm, body, side);
                continue;
            }
            // The settled hand target.
            Hand const ready = readyHand(hc.suit, body, side);
            Hand full_target{};
            if (done.hold == HandHold::k_grip) {
                full_target = gripHand(hc.suit, firingWeaponPose(state, aim, hc.slot),
                                       hc.weapons[static_cast<std::size_t>(hc.slot)], side);
            } else if (done.hold == HandHold::k_laser) {
                full_target = laserHand(hc.suit, done.shoulder, aim);
            } else if (done.hold == HandHold::k_support) {
                full_target = supportHand(state, aim, hc.slot);
            } else {
                std::optional<Hand> const steady = steadyHand(state, aim, hc.slot, done.shoulder);
                ASSERT_TRUE(steady.has_value());
                full_target = *steady;
            }
            // A small- or medium-carried gun is in the right hand's leg of its tube switch at half
            // the switch: the grip target is its grip on the incoming box, the steadying hand a
            // quarter of the way from the ready wrist (its blend runs from k_tube_in_end to 1).
            if (carrier == weapon::WeaponCategoryType::k_small ||
                carrier == weapon::WeaponCategoryType::k_medium) {
                if (done.hold == HandHold::k_grip) {
                    std::optional<SwitchGunPose> const incoming =
                        tubeSwitchPoses(state, aim, k_now).incoming;
                    ASSERT_TRUE(incoming.has_value());
                    expectReachingFor(
                        hc.suit, arm,
                        gripHand(hc.suit, incoming->box,
                                 hc.weapons[static_cast<std::size_t>(hc.slot)], side));
                } else {
                    double const share = (0.5 - k_tube_in_end) / (1.0 - k_tube_in_end);
                    expectReachingFor(hc.suit, arm,
                                      turnHand(ready, full_target, share, state, aim));
                }
                continue;
            }
            // The side-arm draw's right hand is on the link hand at half the draw.
            if (carrier == weapon::WeaponCategoryType::k_side_arm && side == BodySide::k_right) {
                HandAxes const link = sidearmLinkHandAxes(
                    hc.suit,
                    forearmBone(torsoSkeletonPose(state, aim.frame, BodyMotion{}), arm, side));
                expectDirNear(link.forward, arm.hand_forward, 1e-9);
                expectDirNear(link.up, arm.hand_up, 1e-9);
                continue;
            }
            expectReachingFor(hc.suit, arm, blendHand(ready, full_target, 0.5));
        }
    }
}

// humanArmPoses' \detail for a tube-stowed current slot: a small or a medium gun is taken by the
// right hand at the right hand-over key (no left-hand catch), which it reaches exactly when the
// right tube brings the gun there; the steadying left hand waits at the ready wrist until then.
// Sampled in every phase of the schedule.
TEST(HumanArmPosesTest, ATubeStowedGunIsTakenByTheRightHandPerTheTubeSchedule) {
    int small_seen = 0;
    int medium_seen = 0;
    for (HoldCase const& hc : holdCases()) {
        weapon::WeaponCategoryType const carrier = carrierClass(hc.suit, hc.weapons, hc.slot);
        bool const medium = carrier == weapon::WeaponCategoryType::k_medium;
        if (!medium && carrier != weapon::WeaponCategoryType::k_small) continue;
        weapon::WeaponType const w = hc.weapons[static_cast<std::size_t>(hc.slot)];
        std::int64_t const duration = toNanos(slotSwitchDuration(hc.suit, hc.weapons, hc.slot));
        for (double const t : {1.0 / 6.0, 0.25, 0.5, 0.625, 0.75, 0.875}) {
            PlayerState state = holding(hc.suit, hc.weapons, hc.slot);
            state.live.slots.switched_at =
                k_now -
                static_cast<std::int64_t>(std::llround(static_cast<double>(duration) * t)) * ns;
            ASSERT_NEAR(slotSwitchProgress(state, k_now), t, 1e-9);
            WeaponAim const aim = aimAlong(state, aimDirFromYawPitch(-0.3, 0.0));
            SCOPED_TRACE(::testing::Message() << suit::name(hc.suit) << " slot "
                                              << static_cast<int>(hc.slot) << " t " << t);
            HumanArmPoses const arms = humanArmPoses(state, aim, k_now);
            HumanArmPoses const settled = humanArmPoses(state, aim, k_now + duration * ns);
            BodyPartPoses const body = bodyPartPoses(state, aim.frame);
            Hand const ready_right = readyHand(hc.suit, body, BodySide::k_right);
            Hand const ready_left = readyHand(hc.suit, body, BodySide::k_left);
            WeaponBoxPose const h = tubeSwitchPosesAt(state, aim, k_tube_in_end, 1.0).incoming->box;
            std::optional<SwitchGunPose> const incoming =
                tubeSwitchPoses(state, aim, k_now).incoming;
            ASSERT_TRUE(incoming.has_value());
            WeaponBoxPose const carried_box = incoming->box;
            double const share = (t - k_tube_in_end) / (1.0 - k_tube_in_end);
            ++(medium ? medium_seen : small_seen);
            EXPECT_EQ(arms.right.hold, HandHold::k_grip);
            expectReachingFor(
                hc.suit, arms.right,
                t < k_tube_in_end
                    ? blendHand(ready_right, gripHand(hc.suit, h, w, BodySide::k_right),
                                t / k_tube_in_end)
                    : gripHand(hc.suit, carried_box, w, BodySide::k_right));
            if (settled.left.hold == HandHold::k_steady) {
                std::optional<Hand> const left_final =
                    steadyHand(state, aim, hc.slot, settled.left.shoulder);
                ASSERT_TRUE(left_final.has_value());
                expectReachingFor(hc.suit, arms.left,
                                  t < k_tube_in_end
                                      ? ready_left
                                      : turnHand(ready_left, *left_final, share, state, aim));
            }
            if (settled.left.hold == HandHold::k_ready)
                expectReadyArm(arms.left, body, BodySide::k_left);
        }
    }
    EXPECT_GT(small_seen, 0);
    EXPECT_GT(medium_seen, 0);
}

// humanArmPoses' \detail: a steadying hand on its steady target has its wrist
// `detail::steadyWristDepth` below the held grip box's bottom face plane and `a - t` inward of the
// box's left face, the top of its hand at `o + e` ahead of the wrist on that plane, and its palm
// centre no more than `m` ahead of the box's centre.
TEST(HumanArmPosesTest, ASteadyingWristLiesBelowTheHeldBoxsBottomFacePlane) {
    int checked = 0;
    for (HoldCase const& hc : holdCases()) {
        PlayerState const state = holding(hc.suit, hc.weapons, hc.slot);
        for (double const yaw_deg : {0.0, 125.0}) {
            for (int pitch_deg = -45; pitch_deg <= 45; pitch_deg += 15) {
                WeaponAim const aim =
                    aimAlong(state, aimDirFromYawPitch(yaw_deg * k_deg, pitch_deg * k_deg));
                HumanArmPose const left = humanArmPoses(state, aim, k_now).left;
                if (left.hold != HandHold::k_steady) continue;
                double const w = heldSteadyWeight(state, aim, hc.slot, left.shoulder);
                if (w < 1.0) continue;
                std::optional<Hand> const steady = steadyHand(state, aim, hc.slot, left.shoulder);
                ASSERT_TRUE(steady.has_value());
                if (!reachable(hc.suit, left.shoulder,
                               steady->palm - steady->forward * toPalm(hc.suit))) {
                    continue;
                }
                ++checked;
                WeaponBoxPose const b = gripBox(state, aim, hc.slot);
                EXPECT_QUANTITY_NEAR(dot(left.wrist - b.center, b.up),
                                     -b.half_extents.y - detail::steadyWristDepth(hc.suit),
                                     1e-3 * mm)
                    << suit::name(hc.suit) << " slot " << static_cast<int>(hc.slot) << " yaw "
                    << yaw_deg << " pitch " << pitch_deg;
                EXPECT_QUANTITY_NEAR(dot(left.wrist - b.center, b.right),
                                     -b.half_extents.x + steadyInward(hc.suit), 1e-3 * mm);
                Vec3<Length> const top_front =
                    left.wrist +
                    left.hand_forward *
                        (toPalm(hc.suit) + detail::handForwardReach(hc.suit, HandGrip::k_cradle)) -
                    left.hand_up * MilliMeterF64{suitHand(hc.suit).palm_half.up};
                EXPECT_QUANTITY_NEAR(dot(top_front - b.center, b.up), -b.half_extents.y, 1e-3 * mm);
                EXPECT_LE(dot(palmCenter(hc.suit, left) - b.center, b.forward),
                          steadyAhead(hc.suit, b, hc.weapons[static_cast<std::size_t>(hc.slot)]) +
                              1e-3 * mm);
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// --- reach ---

int carriersOf(suit::SuitType suit, Category c) {
    suit::WeaponCapacity const& cap = suit::describe(suit).capacity;
    switch (c) {
        case Category::k_side_arm:
            return cap.sidearm;
        case Category::k_small:
            return cap.small;
        case Category::k_medium:
            return cap.medium;
        case Category::k_large:
            return cap.large;
        default:
            return 0;
    }
}

weapon::WeaponType firstWeaponOf(Category c) {
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        if (weapon::category(type) == c) return type;
    }
    return weapon::WeaponType::k_none;
}

// `w` placed after fillers that take every carrier from its own class up to below `carrier`.
HoldCase heldBy(suit::SuitType suit, weapon::WeaponType w, Category carrier) {
    SlotWeapons weapons = emptyWeapons();
    std::size_t position = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    for (auto c = static_cast<std::size_t>(weapon::category(w));
         c < static_cast<std::size_t>(carrier); ++c) {
        for (int n = 0; n < carriersOf(suit, static_cast<Category>(c)); ++n) {
            weapons[position++] = firstWeaponOf(static_cast<Category>(c));
        }
    }
    weapons[position] = w;
    return HoldCase{suit, weapons, static_cast<InventorySlot>(position)};
}

// Under the standing body motion, the view yaw set to the view's yaw: how far the grip's wrist
// target of every hand-held gun lies beyond the full reach of the right
// shoulder at every whole-degree view pitch from -89 to +89 (measured; where it does, the right
// arm stretches toward the grip). The worst shortfall per suit is logged.
TEST(HumanArmReachTest,
     TheRightShoulderReachesTheGripOfEveryHandHeldWeaponAtEveryPitchUnderTheStandingMotion) {
    for (suit::SuitType const suit : k_suits) {
        double worst_mm = -1e18;
        std::string worst_where;
        for (Category const carrier :
             {Category::k_side_arm, Category::k_small, Category::k_medium}) {
            if (carriersOf(suit, carrier) == 0) continue;
            for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count);
                 ++i) {
                auto const w = static_cast<weapon::WeaponType>(i);
                Category const own = weapon::category(w);
                if (own != Category::k_side_arm && own != Category::k_small &&
                    own != Category::k_medium) {
                    continue;
                }
                if (static_cast<int>(own) > static_cast<int>(carrier)) continue;
                HoldCase const hc = heldBy(suit, w, carrier);
                ASSERT_EQ(carrierClass(suit, hc.weapons, hc.slot), carrier);
                PlayerState state = holding(suit, hc.weapons, hc.slot);
                state.live.body.grounded = true;
                for (double const yaw_deg : {0.0, 90.0, 200.0, 315.0}) {
                    state.live.look.view_yaw = yawToQuantum(yaw_deg * k_deg);
                    for (int pitch_deg = -89; pitch_deg <= 89; ++pitch_deg) {
                        Vec3<double> const view =
                            aimDirFromYawPitch(yaw_deg * k_deg, pitch_deg * k_deg);
                        WeaponAim const aim = aimAlong(state, view);
                        Vec3<Length> const shoulder =
                            torsoSkeletonPose(state, aim.frame, bodyMotionTarget(state, aim))
                                .bones[toUnderlying(Bone::k_right_upper_arm)]
                                .origin;
                        WeaponBoxPose const b = firingWeaponPose(state, aim, hc.slot);
                        double const shortfall =
                            (magnitude(gripPalmPoint(b, w, suit, BodySide::k_right) -
                                       b.forward * toPalm(suit) - shoulder) -
                             reachOf(suit))
                                .numerical_value_in(mm);
                        if (shortfall > worst_mm) {
                            worst_mm = shortfall;
                            std::ostringstream where;
                            where << weapon::name(w) << " carrier " << static_cast<int>(carrier)
                                  << " yaw " << yaw_deg << " pitch " << pitch_deg;
                            worst_where = where.str();
                        }
                    }
                }
            }
        }
        std::printf("[measured] standing-motion reach %s: worst shortfall %.2f mm (%s)\n",
                    std::string(suit::name(suit)).c_str(), worst_mm, worst_where.c_str());
        EXPECT_TRUE(std::isfinite(worst_mm));
        if (k_standing_reach_holds[static_cast<std::size_t>(suit)]) {
            EXPECT_LE(worst_mm, 0.0) << suit::name(suit) << " " << worst_where;
        }
    }
}

// The same on the upright body (zero motion, the right k_shoulder_joint centre of bodyPartPoses),
// which the held-arm model does not cover. The worst shortfall per suit is logged.
TEST(HumanArmReachTest, OnTheUprightBodyTheRightShoulderReachesEveryGrip) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        double worst_mm = -1e18;
        std::string worst_where;
        for (Category const carrier :
             {Category::k_side_arm, Category::k_small, Category::k_medium}) {
            if (carriersOf(suit, carrier) == 0) continue;
            for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count);
                 ++i) {
                auto const w = static_cast<weapon::WeaponType>(i);
                Category const own = weapon::category(w);
                if (own != Category::k_side_arm && own != Category::k_small &&
                    own != Category::k_medium) {
                    continue;
                }
                if (static_cast<int>(own) > static_cast<int>(carrier)) continue;
                HoldCase const hc = heldBy(suit, w, carrier);
                ASSERT_EQ(carrierClass(suit, hc.weapons, hc.slot), carrier);
                PlayerState state = holding(suit, hc.weapons, hc.slot);
                state.live.body.grounded = true;
                for (double const yaw_deg : {0.0, 90.0, 200.0, 315.0}) {
                    state.live.look.view_yaw = yawToQuantum(yaw_deg * k_deg);
                    for (int pitch_deg = -89; pitch_deg <= 89; ++pitch_deg) {
                        WeaponAim const aim =
                            aimAlong(state, aimDirFromYawPitch(yaw_deg * k_deg, pitch_deg * k_deg));
                        Vec3<Length> const shoulder =
                            partOf(bodyPartPoses(state, aim.frame), BodyPartKind::k_shoulder_joint,
                                   BodySide::k_right)
                                .a;
                        WeaponBoxPose const b = firingWeaponPose(state, aim, hc.slot);
                        double const shortfall =
                            (magnitude(gripPalmPoint(b, w, suit, BodySide::k_right) -
                                       b.forward * toPalm(suit) - shoulder) -
                             reachOf(suit))
                                .numerical_value_in(mm);
                        if (shortfall > worst_mm) {
                            worst_mm = shortfall;
                            std::ostringstream where;
                            where << weapon::name(w) << " carrier " << static_cast<int>(carrier)
                                  << " yaw " << yaw_deg << " pitch " << pitch_deg;
                            worst_where = where.str();
                        }
                        ++checked;
                    }
                }
            }
        }
        std::printf("[measured] upright reach %s: worst shortfall %.2f mm (%s)\n",
                    std::string(suit::name(suit)).c_str(), worst_mm, worst_where.c_str());
        EXPECT_TRUE(std::isfinite(worst_mm));
        if (k_upright_reach_holds[static_cast<std::size_t>(suit)]) {
            EXPECT_LE(worst_mm, 0.0) << suit::name(suit) << " " << worst_where;
        }
    }
    EXPECT_GT(checked, 0);
}

// --- posedBodyPartPoses ---

void expectSamePart(BodyPartPose const& expected, BodyPartPose const& actual) {
    EXPECT_EQ(expected.kind, actual.kind);
    EXPECT_EQ(expected.side, actual.side);
    EXPECT_EQ(expected.shape, actual.shape);
    EXPECT_QUANTITY_NEAR(expected.radius, actual.radius, k_tol);
}

TEST(PosedBodyPartPosesTest, WithBothArmsReadyItIsTheStaticBody) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state =
            holding(suit, defaultLoadout(suit).weapons, InventorySlot::k_melee);
        ASSERT_FALSE(meleeSwingProgress(state).has_value());
        for (Vec3<double> const& view : aimClasses()) {
            WeaponAim const aim = aimAlong(state, view);
            BodyPartPoses const expected = bodyPartPoses(state, aim.frame);
            BodyPartPoses const posed = posedBodyPartPoses(state, aim, k_now);
            HumanArmPoses const arms = humanArmPoses(state, aim, k_now);
            ASSERT_EQ(expected.count, posed.count);
            for (std::size_t i = 0; i < posed.count; ++i) {
                expectSamePart(expected.parts[i], posed.parts[i]);
                if (posed.parts[i].kind == BodyPartKind::k_hand) {
                    HumanArmPose const& arm =
                        posed.parts[i].side == BodySide::k_left ? arms.left : arms.right;
                    expectVecNear(palmCenter(suit, arm), posed.parts[i].a, k_tol);
                    continue;
                }
                expectVecNear(expected.parts[i].a, posed.parts[i].a, k_tol);
                expectVecNear(expected.parts[i].b, posed.parts[i].b, k_tol);
                expectVecNear(expected.parts[i].box.center, posed.parts[i].box.center, k_tol);
            }
        }
    }
}

TEST(PosedBodyPartPosesTest, OnlyTheArmPartsMoveAndTheyFollowTheHumanArmPoints) {
    for (HoldCase const& hc : holdCases()) {
        PlayerState const state = holding(hc.suit, hc.weapons, hc.slot);
        WeaponAim const aim = aimAlong(state, aimDirFromYawPitch(1.1, 20.0 * k_deg));
        SCOPED_TRACE(::testing::Message()
                     << suit::name(hc.suit) << " slot " << static_cast<int>(hc.slot));
        BodyPartPoses const still = bodyPartPoses(state, aim.frame);
        BodyPartPoses const posed = posedBodyPartPoses(state, aim, k_now);
        HumanArmPoses const arms = humanArmPoses(state, aim, k_now);
        ASSERT_EQ(still.count, posed.count);
        for (std::size_t i = 0; i < posed.count; ++i) {
            BodyPartPose const& p = posed.parts[i];
            expectSamePart(still.parts[i], p);
            if (!isArmKind(p.kind)) {
                expectVecNear(still.parts[i].a, p.a, k_tol);
                expectVecNear(still.parts[i].b, p.b, k_tol);
                continue;
            }
            HumanArmPose const& arm = p.side == BodySide::k_left ? arms.left : arms.right;
            switch (p.kind) {
                case BodyPartKind::k_upper_arm:
                    expectVecNear(arm.shoulder, p.a, k_tol);
                    expectVecNear(arm.elbow, p.b, k_tol);
                    break;
                case BodyPartKind::k_elbow_joint:
                    expectVecNear(arm.elbow, p.a, k_tol);
                    break;
                case BodyPartKind::k_forearm:
                    expectVecNear(arm.elbow, p.a, k_tol);
                    expectVecNear(arm.wrist, p.b, k_tol);
                    break;
                default:  // k_hand
                    expectVecNear(palmCenter(hc.suit, arm), p.a, k_tol);
                    break;
            }
        }
    }
}

// --- smoke ---

constexpr std::uint64_t k_shooter = 9;

// A heavy with melee, shotgun, chaingun S, chaingun M, disc launcher M switches to position 4
// through stepWorld, waits out the switch and fires at view pitch +30 degrees: the disc launcher
// rides the large carrier, so the round leaves the left-shoulder muzzle (within 0.5 mm:
// `fireLaunchBasis` rounds the spawn to whole mm), and the posed arms show the left arm on the
// laser with the right arm at rest.
TEST(HeldWeaponPosesSmokeTest, AHeavysMediumOnTheLargeCarrierFiresFromTheLeftShoulderWithTheLaser) {
    GameMap const map = flatFloor();
    PlayerState shooter;
    shooter.spawn.agent_id = k_shooter;
    shooter.spawn.suit_type = suit::SuitType::k_heavy;
    shooter.live.vitals.energy = suit::describe(shooter.spawn.suit_type).energy;
    shooter.live.vitals.armor = suit::describe(shooter.spawn.suit_type).armor;
    shooter.live.body.grounded = true;
    shooter.spawn.loadout.weapons = {
        weapon::WeaponType::k_sword,           weapon::WeaponType::k_shotgun,
        weapon::WeaponType::k_chaingun_s,      weapon::WeaponType::k_chaingun_m,
        weapon::WeaponType::k_disc_launcher_m, weapon::WeaponType::k_none};
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        shooter.live.slots.magazine_rounds[i] = magazineRounds(shooter.spawn.loadout.weapons[i]);
    }
    shooter.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
    shooter.live.look.guided = true;
    WorldState world;
    world.agents.push_back(shooter);

    auto const position_4 = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    PlayerInputState in;
    in.controls.view_pitch = pitchToQuantum(30.0 * k_deg);
    in.controls.fire_held = true;
    in.intents.select_slot = position_4;

    bool fired = false;
    for (int t = 0; t < 400 && !fired; ++t) {
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        in.intents.fire_pressed = t > 0 && laserShown(world.agents.front());
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        WorldStepEvents events;
        WorldState const next = stepWorld(world, wi, map, nullptr, &events);
        in.intents.select_slot.reset();
        world = next;
        PlayerState const* author = nullptr;
        for (PlayerState const& a : world.agents) {
            if (a.spawn.agent_id == k_shooter) author = &a;
        }
        ASSERT_NE(author, nullptr);
        for (AgentActionRecord const& r : events.actions) {
            if (r.agent_id != k_shooter || r.action.kind != ActionKind::k_fire) continue;
            fired = true;
            EXPECT_EQ(r.action.slot, position_4);
            ASSERT_EQ(author->live.slots.current, position_4);
            EXPECT_EQ(holdClassForSlot(author->spawn.suit_type, InventorySlot::k_weapon_4,
                                       author->spawn.loadout.weapons),
                      HoldClass::k_large);
            FireEvent const* fire = nullptr;
            for (FireEvent const& f : events.fires) {
                if (f.projectile_id == r.action.first_projectile_id) fire = &f;
            }
            ASSERT_NE(fire, nullptr);
            WeaponAim const aim = weaponAimOf(*author);
            Vec3<Length> const muzzle =
                muzzlePoint(*author, aim, r.action.first_projectile_id & 0xFFFF'FFFFU);
            expectVecNear(muzzle,
                          Vec3<Length>{fire->position.x, fire->position.y, fire->position.z},
                          0.5 * mm);
            EXPECT_NEAR(slotSwitchProgress(*author, world.tick), 1.0, 1e-12);
            HumanArmPoses const arms = humanArmPoses(*author, aim, world.tick);
            EXPECT_EQ(arms.left.hold, HandHold::k_laser);
            EXPECT_EQ(arms.right.hold, carriedHandSlot(*author, AgentPresentation{}).has_value()
                                           ? HandHold::k_grip
                                           : HandHold::k_ready);
        }
    }
    EXPECT_TRUE(fired);
}

// A light with a chaingun S in its small position switches to it
// through stepWorld, waits out the switch and fires at level aim: the round leaves from
// `muzzlePoint` of the hand mount (within 0.5 mm: `fireLaunchBasis` rounds the spawn to whole mm)
// and the right hand is on the grip of the new body's arm.
TEST(HeldWeaponPosesSmokeTest, ALightsSmallGunFiresFromTheMuzzleWithTheRightHandOnTheGrip) {
    GameMap const map = flatFloor();
    PlayerState shooter;
    shooter.spawn.agent_id = k_shooter;
    shooter.spawn.suit_type = suit::SuitType::k_light;
    shooter.live.vitals.energy = suit::describe(shooter.spawn.suit_type).energy;
    shooter.live.vitals.armor = suit::describe(shooter.spawn.suit_type).armor;
    shooter.live.body.grounded = true;
    shooter.spawn.loadout.weapons = emptyWeapons();
    auto const small = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    shooter.spawn.loadout.weapons[small] = weapon::WeaponType::k_chaingun_s;
    ASSERT_EQ(weapon::category(weapon::WeaponType::k_chaingun_s), Category::k_small);
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        shooter.live.slots.magazine_rounds[i] = magazineRounds(shooter.spawn.loadout.weapons[i]);
    }
    shooter.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
    WorldState world;
    world.agents.push_back(shooter);

    PlayerInputState in;
    in.controls.fire_held = true;
    in.intents.select_slot = small;

    bool fired = false;
    for (int t = 0; t < 400 && !fired; ++t) {
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        in.intents.fire_pressed = t > 0;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        WorldStepEvents events;
        WorldState const next = stepWorld(world, wi, map, nullptr, &events);
        in.intents.select_slot.reset();
        world = next;
        PlayerState const* author = nullptr;
        for (PlayerState const& a : world.agents) {
            if (a.spawn.agent_id == k_shooter) author = &a;
        }
        ASSERT_NE(author, nullptr);
        for (AgentActionRecord const& r : events.actions) {
            if (r.agent_id != k_shooter || r.action.kind != ActionKind::k_fire) continue;
            fired = true;
            EXPECT_EQ(r.action.slot, small);
            ASSERT_EQ(author->live.slots.current, small);
            EXPECT_EQ(holdClassForSlot(author->spawn.suit_type, InventorySlot::k_weapon_2,
                                       author->spawn.loadout.weapons),
                      HoldClass::k_small);
            FireEvent const* fire = nullptr;
            for (FireEvent const& f : events.fires) {
                if (f.projectile_id == r.action.first_projectile_id) fire = &f;
            }
            ASSERT_NE(fire, nullptr);
            WeaponAim const aim = weaponAimOf(*author);
            Vec3<Length> const muzzle =
                muzzlePoint(*author, aim, r.action.first_projectile_id & 0xFFFF'FFFFU);
            expectVecNear(muzzle,
                          Vec3<Length>{fire->position.x, fire->position.y, fire->position.z},
                          0.5 * mm);
            EXPECT_NEAR(slotSwitchProgress(*author, world.tick), 1.0, 1e-12);
            HumanArmPoses const arms = humanArmPoses(*author, aim, world.tick);
            EXPECT_EQ(arms.right.hold, HandHold::k_grip);
            Hand const grip = gripHand(author->spawn.suit_type,
                                       firingWeaponPose(*author, aim, InventorySlot::k_weapon_2),
                                       weapon::WeaponType::k_chaingun_s, BodySide::k_right);
            ASSERT_TRUE(reachable(author->spawn.suit_type, arms.right.shoulder,
                                  grip.palm - grip.forward * toPalm(author->spawn.suit_type)));
            expectReachingFor(author->spawn.suit_type, arms.right, grip);
        }
    }
    EXPECT_TRUE(fired);
}

// --- folding weapons ---

constexpr std::array<weapon::WeaponType, 3> k_impaler_sizes = {weapon::WeaponType::k_impaler_s,
                                                               weapon::WeaponType::k_impaler_m,
                                                               weapon::WeaponType::k_impaler_l};

// The position a weapon of `type`'s own category rides in.
InventorySlot slotFor(weapon::WeaponType type) {
    switch (weapon::category(type)) {
        case Category::k_small:
            return InventorySlot::k_weapon_2;
        case Category::k_medium:
            return InventorySlot::k_weapon_3;
        default:
            return InventorySlot::k_weapon_4;
    }
}

// humanArmPoses' \detail: the right hand grips the impaler's trigger box, which hangs under its
// spine (weaponGripHalfExtents), not under its limb envelope.
TEST(HumanArmPosesTest, TheRightHandGripsTheImpalersSpine) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const type : k_impaler_sizes) {
            SlotWeapons weapons = emptyWeapons();
            InventorySlot const slot = slotFor(type);
            weapons[static_cast<std::size_t>(slot)] = type;
            Category const c = carrierClass(suit, weapons, slot);
            if (c != Category::k_small && c != Category::k_medium && c != Category::k_side_arm) {
                continue;
            }
            PlayerState const state = holding(suit, weapons, slot);
            WeaponAim const aim = aimAlong(state, aimDirFromYawPitch(0.4, 0.0));
            WeaponBoxPose const spine = firingWeaponPose(state, aim, slot);
            Vec3<Length> const trigger = triggerGripPoint(spine, type);
            Vec3<double> const below = spine.up * -1.0;
            EXPECT_QUANTITY_NEAR(
                dot(trigger - spine.center, below),
                MilliMeterF64{weaponGripHalfExtents(type).up + k_weapon_trigger_half_extents.up},
                k_tol);
            HumanArmPoses const arms = humanArmPoses(state, aim, k_now);
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " " << weapon::name(type));
            EXPECT_EQ(arms.right.hold, HandHold::k_grip);
            Hand const grip = gripHand(suit, spine, type, BodySide::k_right);
            expectReachingFor(suit, arms.right, grip);
            if (reachable(suit, arms.right.shoulder, grip.palm - grip.forward * toPalm(suit))) {
                ++checked;
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// Smoke: a light with an impaler S in its small slot, through stepWorld. At rest it is drawn
// folded; the switch opens it; emptying the magazine folds it for the reload's middle and the
// reload's end opens it again.
TEST(FoldingWeaponsSmokeTest, AnImpalerOpensOnTheSwitchAndFoldsThroughTheReload) {
    GameMap const map = flatFloor();
    PlayerState shooter;
    shooter.spawn.agent_id = k_shooter;
    shooter.spawn.suit_type = suit::SuitType::k_light;
    shooter.live.vitals.energy = suit::describe(shooter.spawn.suit_type).energy;
    shooter.live.vitals.armor = suit::describe(shooter.spawn.suit_type).armor;
    shooter.live.body.grounded = true;
    shooter.spawn.loadout.weapons = emptyWeapons();
    auto const small = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    shooter.spawn.loadout.weapons[small] = weapon::WeaponType::k_impaler_s;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        shooter.live.slots.magazine_rounds[i] = magazineRounds(shooter.spawn.loadout.weapons[i]);
    }
    shooter.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
    WorldState world;
    world.agents.push_back(shooter);

    auto const self = [&]() -> PlayerState const& {
        for (PlayerState const& a : world.agents) {
            if (a.spawn.agent_id == k_shooter) return a;
        }
        ADD_FAILURE() << "shooter gone";
        return world.agents.front();
    };

    {
        PlayerState const& at_rest = self();
        WeaponAim const aim = weaponAimOf(at_rest);
        auto const boxes = weaponBoxPoses(at_rest, aim, world.tick);
        ASSERT_TRUE(boxes[small].has_value());
        expectVecNear(weaponFrameVec(weaponFoldedHalfExtents(weapon::WeaponType::k_impaler_s)),
                      boxes[small]->half_extents, k_tol);
        EXPECT_EQ(
            weaponOpenFraction(at_rest, AgentPresentation{}, world.tick, InventorySlot::k_weapon_2),
            0.0);
    }

    PlayerInputState in;
    in.intents.select_slot = small;
    bool opened = false;
    bool reloading_seen = false;
    bool reload_done = false;
    double lowest_during_reload = 1.0;
    for (int t = 0; t < 4000 && !reload_done; ++t) {
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        in.controls.fire_held = opened;
        in.intents.fire_pressed = opened;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        world = stepWorld(world, wi, map, nullptr, nullptr);
        in.intents.select_slot.reset();
        PlayerState const& me = self();
        double const open =
            weaponOpenFraction(me, AgentPresentation{}, world.tick, InventorySlot::k_weapon_2);
        EXPECT_GE(open, 0.0);
        EXPECT_LE(open, 1.0);
        if (!opened) {
            if (me.live.slots.current == small && slotSwitchProgress(me, world.tick) >= 1.0) {
                EXPECT_EQ(open, 1.0);
                opened = true;
            }
            continue;
        }
        bool const reloading = me.live.slots.magazine_reload_remaining[small] > 0 * ns;
        if (reloading) {
            reloading_seen = true;
            lowest_during_reload = std::min(lowest_during_reload, open);
        } else if (reloading_seen) {
            EXPECT_EQ(open, 1.0);
            reload_done = true;
        }
    }
    EXPECT_TRUE(opened);
    EXPECT_TRUE(reloading_seen);
    EXPECT_EQ(lowest_during_reload, 0.0);
    EXPECT_TRUE(reload_done);
}

// --- the right hand-over key's reach (tube_switch.hpp) ---

// `w` placed so that `carrierClass` gives it `carrier`: the carriers of `w`'s own class up to
// below `carrier` are taken by fillers in lower positions. nullopt when that does not work out.
std::optional<std::pair<SlotWeapons, InventorySlot>> placedOn(suit::SuitType suit,
                                                              weapon::WeaponType w,
                                                              weapon::WeaponCategoryType carrier) {
    suit::WeaponCapacity const& cap = suit::describe(suit).capacity;
    auto const capacity = [&](weapon::WeaponCategoryType c) {
        if (c == weapon::WeaponCategoryType::k_side_arm) return static_cast<int>(cap.sidearm);
        if (c == weapon::WeaponCategoryType::k_small) return static_cast<int>(cap.small);
        if (c == weapon::WeaponCategoryType::k_medium) return static_cast<int>(cap.medium);
        return 0;
    };
    auto const first = [](weapon::WeaponCategoryType c) {
        for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
            auto const t = static_cast<weapon::WeaponType>(i);
            if (weapon::category(t) == c) return t;
        }
        return weapon::WeaponType::k_none;
    };
    SlotWeapons weapons = emptyWeapons();
    std::size_t position = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    for (auto c = static_cast<std::size_t>(weapon::category(w));
         c < static_cast<std::size_t>(carrier); ++c) {
        for (int n = 0; n < capacity(static_cast<weapon::WeaponCategoryType>(c)); ++n) {
            weapons[position++] = first(static_cast<weapon::WeaponCategoryType>(c));
        }
    }
    weapons[position] = w;
    auto const slot = static_cast<InventorySlot>(position);
    if (carrierClass(suit, weapons, slot) != carrier) return std::nullopt;
    return std::pair{weapons, slot};
}

// Every gun `carrierClass` can put on the small carrier (side arm and small) has the right wrist of
// its grip at the hand-over key (the palm on `gripPalmPoint`, the wrist `wrist_to_palm` behind it
// along the gun) within the right arm's reach of the right shoulder joint, on every suit, at level
// aim and a turned heading.
TEST(HumanArmReachTest, TheRightHandReachesEverySmallCarrierGunAtTheHandOverKey) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        if (suit::describe(suit).capacity.small == 0) continue;
        for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
            auto const w = static_cast<weapon::WeaponType>(i);
            weapon::WeaponCategoryType const own = weapon::category(w);
            if (own != weapon::WeaponCategoryType::k_side_arm &&
                own != weapon::WeaponCategoryType::k_small) {
                continue;
            }
            auto const placed = placedOn(suit, w, weapon::WeaponCategoryType::k_small);
            if (!placed) continue;
            for (double const yaw : {0.0, 2.1}) {
                PlayerState const state = holding(suit, placed->first, placed->second);
                WeaponAim const aim = aimAlong(state, aimDirFromYawPitch(yaw, 0.0));
                BodyPartPoses const body = bodyPartPoses(state, aim.frame);
                Vec3<Length> const shoulder =
                    partOf(body, BodyPartKind::k_shoulder_joint, BodySide::k_right).a;
                Hand const grip =
                    gripHand(suit,
                             tubeKeyPose(state, aim, placed->second,
                                         tubeSwitchKeys(suit, StowSlot::k_small, w)->hand_over),
                             w, BodySide::k_right);
                Vec3<Length> const wrist = grip.palm - grip.forward * toPalm(suit);
                EXPECT_LE(magnitude(wrist - shoulder).numerical_value_in(mm),
                          reachOf(suit).numerical_value_in(mm))
                    << suit::name(suit) << " " << weapon::name(w) << " yaw " << yaw;
                ++checked;
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// --- laserShown, the laser arm and the wrist laser box ---

// The hold cases plus an empty current slot (the `k_none` carrier).
std::vector<HoldCase> laserCases() {
    std::vector<HoldCase> cases = holdCases();
    for (suit::SuitType const suit : k_suits) {
        cases.push_back({suit, emptyWeapons(), InventorySlot::k_weapon_1});
    }
    return cases;
}

TEST(LaserShownTest, LargeCarrierShowsUnlessLatchedOffOtherCarriersFollowLaserOn) {
    std::array<int, static_cast<std::size_t>(Category::k_count)> seen{};
    for (HoldCase const& hc : laserCases()) {
        Category const c = carrierClass(hc.suit, hc.weapons, hc.slot);
        ++seen[static_cast<std::size_t>(c)];
        for (bool const on : {false, true}) {
            for (bool const off : {false, true}) {
                PlayerState state = holding(hc.suit, hc.weapons, hc.slot);
                state.live.look.laser_on = on;
                state.live.look.guided = !off;
                bool const large = c == Category::k_large || hc.slot == InventorySlot::k_arm;
                EXPECT_EQ(guidedCarrierCurrent(state), large);
                EXPECT_EQ(laserShown(state), large ? !off : on)
                    << suit::name(hc.suit) << " slot " << static_cast<int>(hc.slot) << " on " << on
                    << " off " << off;
            }
        }
    }
    for (Category const c :
         {Category::k_none, Category::k_melee, Category::k_side_arm, Category::k_small,
          Category::k_medium, Category::k_large, Category::k_arm}) {
        EXPECT_GT(seen[static_cast<std::size_t>(c)], 0) << static_cast<int>(c);
    }
}

// With laser_on, the left arm points the laser for every carrier, suit and pitch in -45..45
// degrees, and the right arm is exactly the one the same state has without the laser.
TEST(HumanArmPosesTest, LaserOnPointsTheLeftArmForEveryCarrierAndLeavesTheRightArmAlone) {
    for (HoldCase const& hc : laserCases()) {
        PlayerState const plain = holding(hc.suit, hc.weapons, hc.slot);
        PlayerState lasering = plain;
        lasering.live.look.laser_on = true;
        lasering.live.look.guided = true;
        for (double const yaw_deg : {0.0, 125.0}) {
            for (double const pitch_deg : {-45.0, -20.0, 0.0, 20.0, 45.0}) {
                Vec3<double> const view = aimDirFromYawPitch(yaw_deg * k_deg, pitch_deg * k_deg);
                WeaponAim const aim = aimAlong(plain, view);
                SCOPED_TRACE(::testing::Message()
                             << suit::name(hc.suit) << " slot " << static_cast<int>(hc.slot)
                             << " yaw " << yaw_deg << " pitch " << pitch_deg);
                HumanArmPoses const with = humanArmPoses(lasering, aim, k_now);
                HumanArmPoses const without = humanArmPoses(plain, aim, k_now);
                EXPECT_EQ(with.left.hold, HandHold::k_laser);
                expectReachingFor(hc.suit, with.left, laserHand(hc.suit, with.left.shoulder, aim));
                EXPECT_EQ(with.right.hold, without.right.hold);
                expectVecNear(without.right.shoulder, with.right.shoulder, k_tol);
                expectVecNear(without.right.elbow, with.right.elbow, k_tol);
                expectVecNear(without.right.wrist, with.right.wrist, k_tol);
            }
        }
    }
}

// Below the warm-up the laser is not shown whatever laser_on says: no arm points it (the arm
// carrier's left arm holds k_laser by its own rule, key or not), and both arms are exactly those
// of the same state with the key released.
TEST(HumanArmPosesTest, AnUnwarmedLaserOnPointsNoArm) {
    for (HoldCase const& hc : laserCases()) {
        PlayerState released = holding(hc.suit, hc.weapons, hc.slot);
        released.live.look.laser_warmup_ns = k_laser_warmup_ns - std::int64_t{1} * ns;
        PlayerState held = released;
        held.live.look.laser_on = true;
        ASSERT_FALSE(laserShown(held));
        for (double const pitch_deg : {-30.0, 0.0, 30.0}) {
            Vec3<double> const view = aimDirFromYawPitch(0.0, pitch_deg * k_deg);
            WeaponAim const aim = aimAlong(released, view);
            SCOPED_TRACE(::testing::Message()
                         << suit::name(hc.suit) << " slot " << static_cast<int>(hc.slot)
                         << " pitch " << pitch_deg);
            HumanArmPoses const with = humanArmPoses(held, aim, k_now);
            HumanArmPoses const without = humanArmPoses(released, aim, k_now);
            if (carrierClass(hc.suit, hc.weapons, hc.slot) != Category::k_arm) {
                EXPECT_NE(with.left.hold, HandHold::k_laser);
            }
            EXPECT_EQ(with.left.hold, without.left.hold);
            EXPECT_EQ(with.right.hold, without.right.hold);
            expectVecNear(without.left.elbow, with.left.elbow, k_tol);
            expectVecNear(without.left.wrist, with.left.wrist, k_tol);
            expectVecNear(without.right.elbow, with.right.elbow, k_tol);
            expectVecNear(without.right.wrist, with.right.wrist, k_tol);
        }
    }
}

// Halfway through a switch to a carrier that is not tube-stowed, the laser arm's target is the
// blend halfway from the ready target; a small gun's laser arm rests at the ready target until
// k_tube_in_end and at t = 3/4 is the share (3/4 - k_tube_in_end) / (1 - k_tube_in_end) of the way
// to the laser target; a medium gun's left hand is back on the laser after t = 3/4.
TEST(HumanArmPosesTest, TheLaserArmBlendsFromTheReadyWristThroughASwitch) {
    int blended = 0;
    int medium = 0;
    int small = 0;
    for (HoldCase const& hc : laserCases()) {
        Category const c = carrierClass(hc.suit, hc.weapons, hc.slot);
        PlayerState state = holding(hc.suit, hc.weapons, hc.slot);
        state.live.look.laser_on = true;
        state.live.look.guided = true;
        NanosecondI64 const duration = slotSwitchDuration(hc.suit, hc.weapons, hc.slot);
        WeaponAim const aim = aimAlong(state, aimDirFromYawPitch(0.4, 15.0 * k_deg));
        BodyPartPoses const body = bodyPartPoses(state, aim.frame);
        SCOPED_TRACE(::testing::Message()
                     << suit::name(hc.suit) << " slot " << static_cast<int>(hc.slot));
        if (c == Category::k_medium) {
            state.live.slots.switched_at = k_now - (duration * 7 / 8);
            ASSERT_GT(slotSwitchProgress(state, k_now), 0.75);
            ASSERT_LT(slotSwitchProgress(state, k_now), 1.0);
            EXPECT_EQ(humanArmPoses(state, aim, k_now).left.hold, HandHold::k_laser);
            ++medium;
            continue;
        }
        Hand const ready = readyHand(hc.suit, body, BodySide::k_left);
        if (c == Category::k_small) {
            state.live.slots.switched_at = k_now - (duration / 4);
            ASSERT_LT(slotSwitchProgress(state, k_now), k_tube_in_end);
            HumanArmPoses const early = humanArmPoses(state, aim, k_now);
            EXPECT_EQ(early.left.hold, HandHold::k_laser);
            Hand resting = ready;
            resting.grip = HandGrip::k_relaxed;
            expectReachingFor(hc.suit, early.left, resting);
            state.live.slots.switched_at = k_now - (duration * 3 / 4);
            ASSERT_NEAR(slotSwitchProgress(state, k_now), 0.75, 1e-9);
            HumanArmPoses const late = humanArmPoses(state, aim, k_now);
            EXPECT_EQ(late.left.hold, HandHold::k_laser);
            expectReachingFor(hc.suit, late.left,
                              turnHand(ready, laserHand(hc.suit, late.left.shoulder, aim),
                                       (0.75 - k_tube_in_end) / (1.0 - k_tube_in_end), state, aim));
            ++small;
            continue;
        }
        state.live.slots.switched_at = k_now - (duration / 2);
        ASSERT_NEAR(slotSwitchProgress(state, k_now), 0.5, 1e-12);
        HumanArmPoses const arms = humanArmPoses(state, aim, k_now);
        EXPECT_EQ(arms.left.hold, HandHold::k_laser);
        expectReachingFor(hc.suit, arms.left,
                          blendHand(ready, laserHand(hc.suit, arms.left.shoulder, aim), 0.5));
        ++blended;
    }
    EXPECT_GT(blended, 0);
    EXPECT_GT(medium, 0);
    EXPECT_GT(small, 0);
}

// The box's frame and placement relations of wristLaserBox's \detail and the beam point on its
// front face, for every suit, carrier, laser state and aim; with the laser pointed, the beam keeps
// out of the region the closed left hand occupies (at or below `palm_half.up` along the hand's up
// and at or behind `palm_half.forward + t` along its forward, about the palm centre).
TEST(WristLaserBoxTest, SitsOnTheBackOfTheLeftHandWithTheBeamOnItsFrontFace) {
    for (HoldCase const& hc : laserCases()) {
        for (bool const on : {false, true}) {
            PlayerState state = holding(hc.suit, hc.weapons, hc.slot);
            state.live.look.laser_on = on;
            HandGeometry const& hand = suitHand(hc.suit);
            Length const palm_top = MilliMeterF64{hand.palm_half.up};
            Length const front =
                MilliMeterF64{hand.palm_half.forward +
                              hand.digits[static_cast<std::size_t>(Digit::k_index)].half_thickness};
            for (double const yaw_deg : {0.0, 125.0}) {
                for (double const pitch_deg : {-45.0, -20.0, 0.0, 20.0, 45.0}) {
                    WeaponAim const aim =
                        aimAlong(state, aimDirFromYawPitch(yaw_deg * k_deg, pitch_deg * k_deg));
                    SCOPED_TRACE(::testing::Message()
                                 << suit::name(hc.suit) << " slot " << static_cast<int>(hc.slot)
                                 << " on " << on << " yaw " << yaw_deg << " pitch " << pitch_deg);
                    HumanArmPose const left = humanArmPoses(state, aim, k_now).left;
                    Vec3<Length> const palm = palmCenter(hc.suit, left);
                    WeaponBoxPose const box = wristLaserBox(state, aim, k_now);
                    // Axes: unit, orthogonal, right-handed, the hand's.
                    EXPECT_NEAR(magnitude(box.forward), 1.0, 1e-9);
                    EXPECT_NEAR(magnitude(box.right), 1.0, 1e-9);
                    EXPECT_NEAR(magnitude(box.up), 1.0, 1e-9);
                    EXPECT_NEAR(dot(box.forward, box.right), 0.0, 1e-9);
                    EXPECT_NEAR(dot(box.forward, box.up), 0.0, 1e-9);
                    EXPECT_NEAR(dot(box.right, box.up), 0.0, 1e-9);
                    Vec3<double> const rh = cross(box.right, box.forward);
                    EXPECT_NEAR(rh.x, box.up.x, 1e-9);
                    EXPECT_NEAR(rh.y, box.up.y, 1e-9);
                    EXPECT_NEAR(rh.z, box.up.z, 1e-9);
                    expectDirNear(left.hand_forward, box.forward, 1e-9);
                    expectDirNear(left.hand_up, box.up, 1e-9);
                    // Bottom face on the palm's top face; every corner on or above it.
                    Vec3<Length> const bottom = box.center - box.up * box.half_extents.y;
                    EXPECT_QUANTITY_NEAR(palm_top, dot(bottom - palm, box.up), k_tol);
                    for (double const sx : {-1.0, 1.0}) {
                        for (double const sy : {-1.0, 1.0}) {
                            for (double const sz : {-1.0, 1.0}) {
                                Vec3<Length> const corner = box.center +
                                                            box.right * (box.half_extents.x * sx) +
                                                            box.up * (box.half_extents.y * sy) +
                                                            box.forward * (box.half_extents.z * sz);
                                EXPECT_GE(dot(corner - palm, box.up), palm_top - k_tol);
                            }
                        }
                    }
                    // Centred over the hand: no sideways offset from the palm centre.
                    EXPECT_QUANTITY_NEAR(0.0 * mm, dot(box.center - palm, box.right), k_tol);
                    // The beam point: the front face centre, in the closed hand's foremost plane.
                    Vec3<Length> const point = wristLaserPoint(state, aim, k_now);
                    Vec3<Length> const from_center = point - box.center;
                    EXPECT_QUANTITY_NEAR(box.half_extents.z, dot(from_center, box.forward), k_tol);
                    EXPECT_QUANTITY_NEAR(0.0 * mm, dot(from_center, box.right), k_tol);
                    EXPECT_QUANTITY_NEAR(0.0 * mm, dot(from_center, box.up), k_tol);
                    EXPECT_QUANTITY_NEAR(front, dot(point - palm, box.forward), k_tol);
                    // Clearance: with the laser shown, the left arm pointed (switch settled, no
                    // melee swing) and the target at least 0.5 m from the eye, no point of the
                    // segment from the beam point to the target lies in the closed hand's region.
                    if (!laserShown(state)) continue;
                    if (slotSwitchProgress(state, k_now) != 1.0) continue;
                    std::optional<double> const swing = meleeSwingProgress(state);
                    if (swing.has_value() && *swing < 1.0) continue;
                    EXPECT_EQ(left.grip, HandGrip::k_fist);
                    Vec3<double> const view =
                        aimDirFromYawPitch(yaw_deg * k_deg, pitch_deg * k_deg);
                    for (double const range_mm : {500.0, 10'000.0}) {
                        SCOPED_TRACE(::testing::Message() << "target range mm " << range_mm);
                        WeaponAim const ranged =
                            weaponAim(state, eyePoint(state) + view * (range_mm * mm), view);
                        HumanArmPose const arm = humanArmPoses(state, ranged, k_now).left;
                        Vec3<Length> const p = palmCenter(hc.suit, arm);
                        Vec3<Length> const start = wristLaserPoint(state, ranged, k_now);
                        for (int k = 0; k <= 200; ++k) {
                            Vec3<Length> const q = start + (ranged.target - start) * (k / 200.0);
                            bool const inside = dot(q - p, arm.hand_up) < palm_top - k_tol &&
                                                dot(q - p, arm.hand_forward) < front - k_tol;
                            EXPECT_FALSE(inside) << "sample " << k;
                        }
                    }
                }
            }
        }
    }
}

// The stud's size is the named constant for every suit, carrier and aim.
TEST(WristLaserBoxTest, HalfExtentsAreTheStudConstant) {
    for (HoldCase const& hc : laserCases()) {
        PlayerState const state = holding(hc.suit, hc.weapons, hc.slot);
        for (double const yaw_deg : {0.0, 125.0}) {
            for (double const pitch_deg : {-45.0, 0.0, 45.0}) {
                WeaponAim const aim =
                    aimAlong(state, aimDirFromYawPitch(yaw_deg * k_deg, pitch_deg * k_deg));
                SCOPED_TRACE(::testing::Message() << suit::name(hc.suit) << " yaw " << yaw_deg
                                                  << " pitch " << pitch_deg);
                WeaponBoxPose const box = wristLaserBox(state, aim, k_now);
                expectVecNear(k_wrist_laser_half_extents, box.half_extents, k_tol);
            }
        }
    }
}

// Turning the aim's heading turns the box and the beam point about the vertical through the body
// by the same angle. `holding` starts no melee swing, the one case the promise excludes.
TEST(WristLaserBoxTest, TurningTheHeadingTurnsTheBoxAboutTheBody) {
    auto rotate = [](Vec3<double> const& v, double a) {
        return Vec3<double>{(v.x * std::cos(a)) - (v.y * std::sin(a)),
                            (v.x * std::sin(a)) + (v.y * std::cos(a)), v.z};
    };
    for (HoldCase const& hc : laserCases()) {
        PlayerState state = holding(hc.suit, hc.weapons, hc.slot);
        state.live.look.laser_on = true;
        std::optional<double> const swing = meleeSwingProgress(state);
        ASSERT_FALSE(swing.has_value() && *swing < 1.0) << "a swing in flight is excluded";
        Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                                state.live.body.position.z};
        auto rotate_point = [&](Vec3<Length> const& p, double a) {
            Vec3<Length> const d = p - feet;
            return feet + Vec3<Length>{(d.x * std::cos(a)) - (d.y * std::sin(a)),
                                       (d.x * std::sin(a)) + (d.y * std::cos(a)), d.z};
        };
        double const yaw = 20.0 * k_deg;
        double const pitch = 10.0 * k_deg;
        WeaponAim const base = aimAlong(state, aimDirFromYawPitch(yaw, pitch));
        WeaponBoxPose const b0 = wristLaserBox(state, base, k_now);
        Vec3<Length> const p0 = wristLaserPoint(state, base, k_now);
        for (double const turn_deg : {90.0, -135.0}) {
            double const a = turn_deg * k_deg;
            WeaponAim const turned = aimAlong(state, aimDirFromYawPitch(yaw + a, pitch));
            WeaponBoxPose const b1 = wristLaserBox(state, turned, k_now);
            SCOPED_TRACE(::testing::Message() << suit::name(hc.suit) << " slot "
                                              << static_cast<int>(hc.slot) << " turn " << turn_deg);
            expectVecNear(rotate_point(b0.center, a), b1.center, 1e-3 * mm);
            expectVecNear(rotate_point(p0, a), wristLaserPoint(state, turned, k_now), 1e-3 * mm);
            for (auto const& [v0, v1] : {std::pair{b0.forward, b1.forward}, std::pair{b0.up, b1.up},
                                         std::pair{b0.right, b1.right}}) {
                Vec3<double> const want = rotate(v0, a);
                EXPECT_NEAR(want.x, v1.x, 1e-6);
                EXPECT_NEAR(want.y, v1.y, 1e-6);
                EXPECT_NEAR(want.z, v1.z, 1e-6);
            }
        }
    }
}

// Moving the body moves the box and the beam point by the same offset, axes unchanged.
TEST(WristLaserBoxTest, MovingTheBodyTranslatesTheBox) {
    Vec3<Length> const offset{500.0 * mm, -300.0 * mm, 800.0 * mm};
    for (HoldCase const& hc : laserCases()) {
        PlayerState state = holding(hc.suit, hc.weapons, hc.slot);
        state.live.look.laser_on = true;
        PlayerState moved = state;
        moved.live.body.position = Vec3Point<ExactLength>{1700 * mm, -1000 * mm, 1100 * mm};
        moved.live.body.prev_position = moved.live.body.position;
        Vec3<double> const view = aimDirFromYawPitch(30.0 * k_deg, -10.0 * k_deg);
        WeaponAim const a0 = aimAlong(state, view);
        WeaponAim const a1 = aimAlong(moved, view);
        WeaponBoxPose const b0 = wristLaserBox(state, a0, k_now);
        WeaponBoxPose const b1 = wristLaserBox(moved, a1, k_now);
        SCOPED_TRACE(::testing::Message()
                     << suit::name(hc.suit) << " slot " << static_cast<int>(hc.slot));
        expectVecNear(b0.center + offset, b1.center, 1e-3 * mm);
        expectVecNear(wristLaserPoint(state, a0, k_now) + offset, wristLaserPoint(moved, a1, k_now),
                      1e-3 * mm);
        EXPECT_NEAR(dot(b0.forward, b1.forward), 1.0, 1e-9);
        EXPECT_NEAR(dot(b0.up, b1.up), 1.0, 1e-9);
    }
}

// At switch progress 0 (from the melee slot, so no outgoing gun) every arm is the ready arm: its
// palm on the ready target, the ready hand's axes and grip, laser on or off.
TEST(HumanArmPosesTest, AtSwitchProgressZeroEveryArmIsTheReadyArm) {
    int checked = 0;
    for (HoldCase const& hc : laserCases()) {
        if (hc.slot == InventorySlot::k_melee) continue;
        for (bool const on : {false, true}) {
            PlayerState state = holding(hc.suit, hc.weapons, hc.slot);
            state.live.look.laser_on = on;
            AgentPresentation presentation;
            presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_melee);
            presentation.hand_slot = presentation.previous_slot;
            state.live.slots.switched_at = k_now;
            ASSERT_EQ(slotSwitchProgress(state, k_now), 0.0);
            for (double const pitch_deg : {-30.0, 0.0, 30.0}) {
                WeaponAim const aim = aimAlong(state, aimDirFromYawPitch(0.9, pitch_deg * k_deg));
                SCOPED_TRACE(::testing::Message()
                             << suit::name(hc.suit) << " slot " << static_cast<int>(hc.slot)
                             << " on " << on << " pitch " << pitch_deg);
                HumanArmPoses const arms = humanArmPoses(state, aim, k_now, {}, presentation);
                BodyPartPoses const body = bodyPartPoses(state, aim.frame);
                for (auto const& [arm, side] : {std::pair{arms.left, BodySide::k_left},
                                                std::pair{arms.right, BodySide::k_right}}) {
                    if (arm.hold == HandHold::k_ready) {
                        expectReadyArm(arm, body, side);
                    } else {
                        // A solved arm on the ready target: its palm, axes and grip.
                        expectReachingFor(hc.suit, arm, readyHand(hc.suit, body, side));
                    }
                }
                ++checked;
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// --- humanArmPoses: the inner reach ---

double angleBetween(Vec3<double> const& a, Vec3<double> const& b) {
    return std::acos(std::clamp(dot(a, b), -1.0, 1.0));
}

// The promise of humanArmPoses' "Inner reach" paragraph for an arm whose unturned hand forward is
// `f`: the turn is at most 15.5 degrees, and a hand turned at the inner reach (its wrist on `r_in`)
// turns in the plane of `f` and `palm - shoulder` (the palm stays on its target).
void expectAtMostTheInnerReachTurn(suit::SuitType suit, HumanArmPose const& arm,
                                   Vec3<double> const& f, double* largest_turn = nullptr) {
    double const turn = angleBetween(f, arm.hand_forward);
    if (largest_turn != nullptr) {
        *largest_turn = std::max(*largest_turn, turn);
    } else {
        EXPECT_LE(turn, (15.5 * k_deg) + 1e-9);
    }
    if (turn <= 1e-6) return;  // floating-point rounding of the unit axes, not a turn
    EXPECT_QUANTITY_NEAR(abs(upperArm(suit) - forearm(suit)), magnitude(arm.wrist - arm.shoulder),
                         k_on_target);
    Vec3<double> const normal = cross(f, normalized(palmCenter(suit, arm) - arm.shoulder));
    EXPECT_NEAR(dot(arm.hand_forward, normal), 0.0, 1e-9);
}

// At a settled hold, at any pitch in -45..45 and laser on or off, each hand points along its
// table forward (the right grip along the held gun; a steadying left hand along the steady
// target's forward when fully steady, along `turnedHand(ready_T, steady_T, w, ...)`'s forward when
// eased in; a pointing left hand along the aim) or is turned from it at the inner reach within the
// promised bound.
TEST(HumanArmInnerReachTest, ASettledHoldTurnsAtMostThePromisedAngle) {
    int full_steadies = 0;
    int eased_steadies = 0;
    for (HoldCase const& hc : laserCases()) {
        for (bool const on : {false, true}) {
            PlayerState state = holding(hc.suit, hc.weapons, hc.slot);
            state.live.look.laser_on = on;
            for (double const yaw_deg : {0.0, 125.0}) {
                for (int pitch_deg = -45; pitch_deg <= 45; pitch_deg += 5) {
                    WeaponAim const aim =
                        aimAlong(state, aimDirFromYawPitch(yaw_deg * k_deg, pitch_deg * k_deg));
                    SCOPED_TRACE(::testing::Message()
                                 << suit::name(hc.suit) << " slot " << static_cast<int>(hc.slot)
                                 << " on " << on << " yaw " << yaw_deg << " pitch " << pitch_deg);
                    HumanArmPoses const arms = humanArmPoses(state, aim, k_now);
                    if (arms.right.hold == HandHold::k_grip) {
                        std::optional<HandCarryBox> const carry = handCarryBox(state, aim, k_now);
                        expectAtMostTheInnerReachTurn(
                            hc.suit, arms.right,
                            carry.has_value() ? carry->box.forward
                                              : firingWeaponPose(state, aim, hc.slot).forward);
                    }
                    // The steady of a small or medium carrier without the laser, full (w == 1)
                    // or eased in (0 < w < 1: `turnedHand(ready_T, steady_T, w, ...)`, whose
                    // forward is a swing, not the linear blend of the two).
                    Category const c = carrierClass(hc.suit, hc.weapons, hc.slot);
                    if ((c == Category::k_small || c == Category::k_medium) &&
                        arms.left.hold != HandHold::k_laser) {
                        double const w = heldSteadyWeight(state, aim, hc.slot, arms.left.shoulder);
                        std::optional<Hand> const steady =
                            steadyHand(state, aim, hc.slot, arms.left.shoulder);
                        if (w > 0.0 && steady.has_value()) {
                            Hand const ready = readyHand(hc.suit, bodyPartPoses(state, aim.frame),
                                                         BodySide::k_left);
                            expectAtMostTheInnerReachTurn(
                                hc.suit, arms.left,
                                turnHand(ready, *steady, w, state, aim).forward);
                            ++(w >= 1.0 ? full_steadies : eased_steadies);
                        }
                    }
                    if (arms.left.hold == HandHold::k_laser) {
                        expectAtMostTheInnerReachTurn(hc.suit, arms.left, aim.frame);
                    }
                }
            }
        }
    }
    EXPECT_GT(full_steadies, 0);
    EXPECT_GT(eased_steadies, 0);
}

// In a melee swing's arc the left hand points along the swing direction of the arc's progress or
// is turned from it at the inner reach within the promised bound, for every swing pitch in -45..45.
TEST(HumanArmInnerReachTest, AMeleeSwingTurnsAtMostThePromisedAngle) {
    int swings = 0;
    for (suit::SuitType const suit : k_suits) {
        for (int pitch_deg = -45; pitch_deg <= 45; pitch_deg += 15) {
            for (int const tenth : {1, 3, 5, 7, 9}) {
                PlayerState state =
                    holding(suit, defaultLoadout(suit).weapons, InventorySlot::k_weapon_1);
                double const yaw = -40.0 * k_deg;
                state.live.melee.swing_yaw = yawToQuantum(yaw);
                state.live.melee.swing_pitch = pitchToQuantum(pitch_deg * k_deg);
                weapon::WeaponType const blade =
                    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
                state.live.melee.cooldown_remaining =
                    meleeCooldown(blade) - (meleeOf(blade).swing * tenth / 10);
                std::optional<double> const q = meleeSwingProgress(state);
                if (!q.has_value() || *q < k_melee_grab_end || *q >= 1.0) continue;
                WeaponAim const aim = aimAlong(state, aimDirFromYawPitch(yaw, 0.0));
                HumanArmPose const left = humanArmPoses(state, aim, k_now).left;
                ASSERT_EQ(left.hold, HandHold::k_melee);
                SCOPED_TRACE(::testing::Message()
                             << suit::name(suit) << " pitch " << pitch_deg << " q " << *q);
                expectAtMostTheInnerReachTurn(suit, left,
                                              meleeSwingDirAt(state, meleeArcProgress(*q)));
                ++swings;
            }
        }
    }
    EXPECT_GT(swings, 0);
}

// A melee swing started mid-switch leaves the left hand on the outgoing tube gun until half the
// outgoing path, then takes it (the arc's `k_melee` hold); a switch started mid-swing leaves the
// swing's left hand alone.
TEST(HumanArmMeleeTest, ASwingMidSwitchKeepsTheOutgoingGunsLeftHoldUntilHalfThePath) {
    int kept = 0;
    int taken = 0;
    int swung_on = 0;
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = defaultLoadout(suit).weapons;
        weapon::WeaponType const blade = weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
        std::int64_t const swing_ns = toNanos(meleeOf(blade).swing);
        for (std::size_t from = 0; from < k_inventory_slot_count; ++from) {
            auto const previous = static_cast<InventorySlot>(from);
            if (!suitHasSlot(suit, previous)) continue;
            Category const outgoing = carrierClass(suit, weapons, previous);
            if (outgoing != Category::k_small && outgoing != Category::k_medium) continue;
            for (std::size_t to = 0; to < k_inventory_slot_count; ++to) {
                auto const current = static_cast<InventorySlot>(to);
                if (to == from || !suitHasSlot(suit, current)) continue;
                PlayerState state = holding(suit, weapons, current);
                AgentPresentation presentation;
                presentation.previous_slot = static_cast<std::uint8_t>(from);
                if (carriedHandSlot(state, presentation) == previous) continue;
                std::int64_t const duration = toNanos(suit::describe(suit).slot_switch_duration);
                for (int k = 1; k < 48; ++k) {
                    std::int64_t const switch_elapsed_ns = duration * k / 48;
                    state.live.slots.switched_at = k_now - switch_elapsed_ns * ns;
                    double const t = tubeOutgoingProgress(state, k_now);
                    if (t <= 0.0 || t >= 1.0) continue;
                    WeaponAim const aim = aimAlong(state, aimDirFromYawPitch(0.0, 0.0));
                    PlayerState idle = state;
                    idle.live.melee.cooldown_remaining = 0 * ns;
                    HumanArmPose const hold =
                        humanArmPoses(idle, aim, k_now, {}, presentation).left;
                    auto const swinging_for = [&](std::int64_t swing_elapsed_ns) {
                        PlayerState swing = state;
                        swing.live.melee.swing_yaw = yawToQuantum(0.0);
                        swing.live.melee.swing_pitch = pitchToQuantum(0.0);
                        swing.live.melee.cooldown_remaining =
                            meleeCooldown(blade) - swing_elapsed_ns * ns;
                        return swing;
                    };
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " from " << from
                                                      << " to " << to << " t " << t);
                    PlayerState const after_switch = swinging_for(switch_elapsed_ns / 2);
                    std::optional<double> const q = meleeSwingProgress(after_switch);
                    if (q.has_value() && *q < 1.0) {
                        HumanArmPose const left =
                            humanArmPoses(after_switch, aim, k_now, {}, presentation).left;
                        if (t < k_melee_outgoing_release && hold.hold == HandHold::k_grip) {
                            EXPECT_EQ(left.hold, HandHold::k_grip);
                            EXPECT_LE(magnitude(palmCenter(suit, left) - palmCenter(suit, hold))
                                          .numerical_value_in(mm),
                                      1e-9);
                            ++kept;
                        } else if (t >= k_melee_outgoing_release) {
                            EXPECT_EQ(left.hold, HandHold::k_melee);
                            ++taken;
                        }
                    }
                    if (switch_elapsed_ns >= swing_ns) continue;
                    PlayerState const before_switch =
                        swinging_for((switch_elapsed_ns + swing_ns) / 2 + 1);
                    std::optional<double> const q_before = meleeSwingProgress(before_switch);
                    if (!q_before.has_value() || *q_before >= 1.0) continue;
                    if (t < k_melee_outgoing_release && hold.hold == HandHold::k_grip) {
                        HumanArmPose const left =
                            humanArmPoses(before_switch, aim, k_now, {}, presentation).left;
                        EXPECT_EQ(left.hold, HandHold::k_melee);
                        ++swung_on;
                    }
                }
            }
        }
    }
    EXPECT_GT(kept, 0);
    EXPECT_GT(taken, 0);
    EXPECT_GT(swung_on, 0);
}

// A hand holding an outgoing tube-stowed gun by its grip during a switch has its palm on the gun's
// grip (the right hand until the take-over); where
// the hand turns at the inner reach its wrist lies exactly on `r_in` from the shoulder and the turn
// stays within the promised 15.5 degrees at every pitch in -45..45, on the suits of
// `k_outgoing_turn_holds`; on the others the turn is measured, not promised. The largest turn is
// logged on every suit, with its margin to 15.5 degrees where promised (the promise's current
// margin; widening a thin one belongs to a planned pose pass). A switch that keeps the gun in the
// hand carry has no outgoing path and is skipped.
TEST(HumanArmInnerReachTest, AHandHoldingTheOutgoingGunTurnsAtMostThePromisedAngle) {
    int held_samples = 0;
    for (suit::SuitType const suit : k_suits) {
        double largest_turn = 0.0;
        bool const promised = k_outgoing_turn_holds[static_cast<std::size_t>(suit)];
        std::vector<SlotWeapons> loadouts{defaultLoadout(suit).weapons};
        if (suit == suit::SuitType::k_heavy) {
            SlotWeapons two_mediums = emptyWeapons();
            two_mediums[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
                weapon::WeaponType::k_chaingun_m;
            two_mediums[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
                weapon::WeaponType::k_disc_launcher_m;
            loadouts.push_back(two_mediums);
        }
        for (SlotWeapons const& weapons : loadouts) {
            for (std::size_t from = 0; from < k_inventory_slot_count; ++from) {
                auto const previous = static_cast<InventorySlot>(from);
                if (!suitHasSlot(suit, previous)) continue;
                Category const outgoing_class = carrierClass(suit, weapons, previous);
                if (outgoing_class != Category::k_small && outgoing_class != Category::k_medium)
                    continue;
                for (std::size_t to = 0; to < k_inventory_slot_count; ++to) {
                    auto const current = static_cast<InventorySlot>(to);
                    if (to == from || !suitHasSlot(suit, current)) continue;
                    PlayerState state = holding(suit, weapons, current);
                    AgentPresentation presentation;
                    presentation.previous_slot = static_cast<std::uint8_t>(from);
                    if (carriedHandSlot(state, presentation) == previous) continue;
                    std::int64_t const duration =
                        toNanos(suit::describe(suit).slot_switch_duration);
                    for (int pitch_deg = -45; pitch_deg <= 45; pitch_deg += 5) {
                        for (int k = 1; k < 96; ++k) {
                            state.live.slots.switched_at = k_now - (duration * k / 96) * ns;
                            double const t = tubeOutgoingProgress(state, k_now);
                            if (t <= 0.0 || t >= k_hand_back_end) continue;
                            WeaponAim const aim =
                                aimAlong(state, aimDirFromYawPitch(0.0, pitch_deg * k_deg));
                            std::optional<SwitchGunPose> const outgoing =
                                tubeSwitchPoses(state, aim, k_now, {}, presentation).outgoing;
                            ASSERT_TRUE(outgoing.has_value());
                            WeaponBoxPose const out = outgoing->box;
                            HumanArmPoses const arms =
                                humanArmPoses(state, aim, k_now, {}, presentation);
                            for (auto const& [arm, side] :
                                 {std::pair{arms.left, BodySide::k_left},
                                  std::pair{arms.right, BodySide::k_right}}) {
                                if (arm.hold != HandHold::k_grip) continue;
                                Vec3<Length> const grip =
                                    gripPalmPoint(out, weapons[from], suit, side);
                                if (magnitude(palmCenter(suit, arm) - grip) > k_on_target) continue;
                                ++held_samples;
                                SCOPED_TRACE(::testing::Message()
                                             << suit::name(suit) << " from " << from << " to " << to
                                             << " pitch " << pitch_deg << " t " << t);
                                expectAtMostTheInnerReachTurn(suit, arm, out.forward,
                                                              &largest_turn);
                            }
                        }
                    }
                }
            }
        }
        if (promised) {
            EXPECT_LE(largest_turn, (15.5 * k_deg) + 1e-9) << suit::name(suit);
            std::printf(
                "[measured] outgoing-gun inner-reach turn %s: largest %.2f degrees, "
                "margin %.2f degrees to the promised 15.5\n",
                std::string(suit::name(suit)).c_str(), largest_turn / k_deg,
                15.5 - (largest_turn / k_deg));
        } else {
            std::printf("[measured] outgoing-gun inner-reach turn %s: largest %.2f degrees\n",
                        std::string(suit::name(suit)).c_str(), largest_turn / k_deg);
        }
    }
    EXPECT_GT(held_samples, 0);
}

// Every arm's wrist stays out of the inner reach wherever some direction allows it (the palm on
// its target and `|palm - shoulder| + wrist_to_palm >= r_in`), through switches at every pitch.
TEST(HumanArmInnerReachTest, NoWristFallsInsideTheInnerReachDuringASwitch) {
    for (HoldCase const& hc : holdCases()) {
        suit::SuitType const suit = hc.suit;
        Length const r_in = abs(upperArm(suit) - forearm(suit));
        for (std::size_t from = 0; from < k_inventory_slot_count; ++from) {
            if (!suitHasSlot(suit, static_cast<InventorySlot>(from))) continue;
            PlayerState state = holding(suit, hc.weapons, hc.slot);
            AgentPresentation presentation;
            presentation.previous_slot = static_cast<std::uint8_t>(from);
            std::int64_t const duration = toNanos(slotSwitchDuration(suit, hc.weapons, hc.slot));
            for (int pitch_deg = -45; pitch_deg <= 45; pitch_deg += 15) {
                for (int k = 0; k <= 24; ++k) {
                    state.live.slots.switched_at = k_now - (duration * k / 24) * ns;
                    WeaponAim const aim =
                        aimAlong(state, aimDirFromYawPitch(0.3, pitch_deg * k_deg));
                    HumanArmPoses const arms = humanArmPoses(state, aim, k_now, {}, presentation);
                    for (HumanArmPose const& arm : {arms.left, arms.right}) {
                        if (magnitude(palmCenter(suit, arm) - arm.shoulder) + toPalm(suit) < r_in) {
                            continue;
                        }
                        EXPECT_GE(magnitude(arm.wrist - arm.shoulder), r_in - k_on_target)
                            << suit::name(suit) << " slot " << static_cast<int>(hc.slot) << " from "
                            << from << " pitch " << pitch_deg << " k " << k;
                    }
                }
            }
        }
    }
}

// per suit, through stepWorld on a flat floor, the agent jets up and
// forward, flies, lands and skis, with a BodyMotionHold resolved every tick at the tick's time.
// Airborne with forward speed the root pitch turns positive and never passes the largest target
// seen; after landing it decays toward zero without changing sign; skiing the drop rises toward
// crouchDrop without passing it; the held gun's box is the same with and without the motion;
// every posed skeleton frame is orthonormal.
TEST(BodyMotionSmokeTest, JetFlyLandAndSkiDriveTheHeldMotion) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState agent;
        agent.spawn.agent_id = k_shooter;
        agent.spawn.suit_type = suit;
        agent.live.vitals.energy = suit::describe(suit).energy;
        agent.live.vitals.armor = suit::describe(suit).armor;
        agent.live.body.grounded = true;
        agent.live.body.position = Vec3Point<ExactLength>{-5000 * mm, 0 * mm, 0 * mm};
        agent.live.body.prev_position = agent.live.body.position;
        agent.spawn.loadout.weapons = defaultLoadout(suit).weapons;
        agent.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
        WorldState world;
        world.agents.push_back(agent);

        PlayerInputState in;
        in.controls.view_yaw = yawToQuantum(0.0);
        BodyMotionHold hold;
        int airborne_ticks = 0;
        int landed_ticks = 0;
        int ski_ticks = 0;
        bool was_airborne = false;
        bool landed = false;
        double largest_lean_target = 0.0;
        double previous_pitch = 0.0;
        Length previous_drop = 0.0 * mm;
        for (int t = 0; t < 600; ++t) {
            // Jet up and forward for the first 40 ticks, then coast, land and ski. The fixture's
            // clamped (slice) mode moves along +x with the right key, the view faces +x.
            in.controls.tick = world.tick + k_physics_tick_ns * ns;
            in.controls.jet_held = t < 40;
            in.controls.thrust_z = t < 40 ? 1 : 0;
            in.controls.move_right = t < 40;
            in.controls.ski_held = landed;
            WorldInput wi;
            wi.agent_inputs.push_back(AgentInput(in));
            world = stepWorld(world, wi, map, nullptr, nullptr);
            PlayerState const& a = world.agents.front();
            WeaponAim const aim = weaponAimOf(a);
            BodyMotion const target = bodyMotionTarget(a, aim);
            BodyMotion const m = resolveBodyMotion(hold, a, aim, toNanos(world.tick));
            pruneBodyMotionHold(hold);

            std::size_t const held = a.live.slots.current;
            std::optional<WeaponBoxPose> const moved_box =
                weaponBoxPoses(a, aim, world.tick, m)[held];
            std::optional<WeaponBoxPose> const upright_box =
                weaponBoxPoses(a, aim, world.tick)[held];
            ASSERT_TRUE(moved_box.has_value() && upright_box.has_value());
            expectVecNear(upright_box->center, moved_box->center, 1e-9 * mm);
            EXPECT_EQ(upright_box->forward.x, moved_box->forward.x);
            EXPECT_EQ(upright_box->forward.y, moved_box->forward.y);
            EXPECT_EQ(upright_box->forward.z, moved_box->forward.z);
            EXPECT_EQ(upright_box->up.z, moved_box->up.z);

            SkeletonPose const skeleton = posedSkeleton(a, aim, world.tick, m);
            for (BoneFrame const& f : skeleton.bones) {
                EXPECT_NEAR(dot(f.right, f.forward), 0.0, 1e-9);
                EXPECT_NEAR(dot(f.forward, f.up), 0.0, 1e-9);
                EXPECT_NEAR(dot(f.up, f.right), 0.0, 1e-9);
                EXPECT_NEAR(magnitude(f.up), 1.0, 1e-9);
            }

            bool const airborne = !a.live.body.grounded;
            double const ahead = dot(
                Vec3<double>{static_cast<double>(a.live.body.velocity.x.numerical_value_in(mm / s)),
                             static_cast<double>(a.live.body.velocity.y.numerical_value_in(mm / s)),
                             0.0},
                detail::headingBasis(aim.frame).horizontal);
            if (airborne && ahead > 0.0) {
                ++airborne_ticks;
                largest_lean_target = std::max(largest_lean_target, target.root_pitch);
                EXPECT_GT(m.root_pitch, 0.0) << "tick " << t;
                EXPECT_LE(m.root_pitch, largest_lean_target + 1e-12) << "tick " << t;
                was_airborne = true;
            } else if (was_airborne && !airborne) {
                landed = true;
                ++landed_ticks;
                EXPECT_GE(m.root_pitch, 0.0) << "tick " << t;
                EXPECT_LE(m.root_pitch, previous_pitch) << "tick " << t;
                if (a.live.body.skiing) {
                    ++ski_ticks;
                    EXPECT_GE(m.drop, previous_drop) << "tick " << t;
                    EXPECT_LE(m.drop, crouchDrop(suit)) << "tick " << t;
                }
            }
            previous_pitch = m.root_pitch;
            previous_drop = m.drop;
        }
        EXPECT_GT(airborne_ticks, 0);
        EXPECT_GT(landed_ticks, 0);
        EXPECT_GT(ski_ticks, 0);
        EXPECT_GT(previous_drop, 0.0 * mm);
    }
}

// per suit, through stepWorld on a flat floor, the agent walks
// forward, stops, and walks backward, with a BodyMotionHold resolved every tick at the tick's
// time. While walking the phase moves forward (wrapping from just below 1 to near 0, or set by a
// foot landing, lifting or being held) and stays in [0, 1); once the lagged speed is at the walk
// minimum it does not change, and at the end of the stop both posed feet are within 1 mm of their
// places without a stride; every posed frame is orthonormal; the held gun's box is the same with
// and without the motion.
TEST(StrideSmokeTest, WalkStopAndWalkBackDriveThePhaseAndTheFeet) {
    GameMap const map = flatFloor();
    constexpr int k_walk_ticks = 180;
    constexpr int k_stop_ticks = 240;
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState agent;
        agent.spawn.agent_id = k_shooter;
        agent.spawn.suit_type = suit;
        agent.live.vitals.energy = suit::describe(suit).energy;
        agent.live.vitals.armor = suit::describe(suit).armor;
        agent.live.body.grounded = true;
        agent.live.body.position = Vec3Point<ExactLength>{-5000 * mm, 0 * mm, 0 * mm};
        agent.live.body.prev_position = agent.live.body.position;
        agent.spawn.loadout.weapons = defaultLoadout(suit).weapons;
        agent.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
        WorldState world;
        world.agents.push_back(agent);

        PlayerInputState in;
        in.controls.view_yaw = yawToQuantum(0.0);
        BodyMotionHold hold;
        double previous_phase = 0.0;
        std::array<FootGait, 2> previous_feet{};
        int walking_ticks = 0;
        int wraps = 0;
        int standing_ticks = 0;
        bool feet_checked = false;
        bool lagged_stopped = false;
        for (int t = 0; t < 2 * k_walk_ticks + k_stop_ticks; ++t) {
            // The fixture's clamped (slice) mode moves along +x with the right key and along -x
            // with the left; the view faces +x, so the second walk is backward.
            bool const forward = t < k_walk_ticks;
            bool const backward = t >= k_walk_ticks + k_stop_ticks;
            in.controls.tick = world.tick + k_physics_tick_ns * ns;
            in.controls.move_right = forward;
            in.controls.move_left = backward;
            WorldInput wi;
            wi.agent_inputs.push_back(AgentInput(in));
            world = stepWorld(world, wi, map, nullptr, nullptr);
            PlayerState const& a = world.agents.front();
            WeaponAim const aim = weaponAimOf(a);
            BodyMotion const target = bodyMotionTarget(a, aim);
            BodyMotion const m = resolveBodyMotion(hold, a, aim, toNanos(world.tick));
            pruneBodyMotionHold(hold);
            SCOPED_TRACE(::testing::Message() << "tick " << t);

            GaitState const& gait = hold.at(a.spawn.agent_id).gait;
            double const phase = gait.phase;
            bool const foot_changed = gait.feet[0].planted != previous_feet[0].planted ||
                                      gait.feet[1].planted != previous_feet[1].planted ||
                                      gait.feet[0].held != previous_feet[0].held ||
                                      gait.feet[1].held != previous_feet[1].held;
            EXPECT_GE(phase, 0.0);
            EXPECT_LT(phase, 1.0);
            bool const stepping = target.left_foot != FootStep{} || target.right_foot != FootStep{};
            if (stepping) {
                ++walking_ticks;
                if (previous_phase - phase > 0.9) {
                    ++wraps;
                } else if (phase < previous_phase) {
                    EXPECT_TRUE(foot_changed);
                }
            } else if (t > 0) {
                ++standing_ticks;
                if (lagged_stopped) EXPECT_EQ(phase, previous_phase);
            }
            lagged_stopped = hold.at(a.spawn.agent_id).gait.speed_mm_s <=
                             k_walk_min_speed.numerical_value_in(mm / s);
            if (t == k_walk_ticks + k_stop_ticks - 1) {
                ASSERT_FALSE(stepping);
                BodyMotion still = m;
                still.left_foot = FootStep{};
                still.right_foot = FootStep{};
                SkeletonPose const moved = posedSkeleton(a, aim, world.tick, m);
                SkeletonPose const planted = posedSkeleton(a, aim, world.tick, still);
                for (Bone const foot : {Bone::k_left_foot, Bone::k_right_foot}) {
                    EXPECT_LT(magnitude(moved.bones[toUnderlying(foot)].origin -
                                        planted.bones[toUnderlying(foot)].origin),
                              1.0 * mm);
                }
                feet_checked = true;
            }
            previous_phase = phase;
            previous_feet = gait.feet;

            std::size_t const held = a.live.slots.current;
            std::optional<WeaponBoxPose> const moved_box =
                weaponBoxPoses(a, aim, world.tick, m)[held];
            std::optional<WeaponBoxPose> const upright_box =
                weaponBoxPoses(a, aim, world.tick)[held];
            ASSERT_TRUE(moved_box.has_value() && upright_box.has_value());
            expectVecNear(upright_box->center, moved_box->center, 1e-9 * mm);
            EXPECT_EQ(upright_box->forward.x, moved_box->forward.x);
            EXPECT_EQ(upright_box->forward.y, moved_box->forward.y);
            EXPECT_EQ(upright_box->forward.z, moved_box->forward.z);

            SkeletonPose const skeleton = posedSkeleton(a, aim, world.tick, m);
            for (BoneFrame const& f : skeleton.bones) {
                EXPECT_NEAR(dot(f.right, f.forward), 0.0, 1e-9);
                EXPECT_NEAR(dot(f.forward, f.up), 0.0, 1e-9);
                EXPECT_NEAR(dot(f.up, f.right), 0.0, 1e-9);
                EXPECT_NEAR(magnitude(f.right), 1.0, 1e-9);
                EXPECT_NEAR(magnitude(f.forward), 1.0, 1e-9);
                EXPECT_NEAR(magnitude(f.up), 1.0, 1e-9);
            }
        }
        EXPECT_GT(walking_ticks, 0);
        EXPECT_GT(wraps, 1);
        EXPECT_GT(standing_ticks, 0);
        EXPECT_TRUE(feet_checked);
    }
}

// steadyPitchInterval: every row of the table is what the lookup returns, no suit lists a gun
// twice, and a gun without a row has the empty interval.
TEST(SteadyPitchIntervalTest, TheLookupReturnsEachRowAndTheEmptyIntervalForAnUnlistedGun) {
    EXPECT_GT(k_no_steady_pitch.min_deg, k_no_steady_pitch.max_deg);
    for (std::size_t i = 0; i < k_steady_pitch_intervals.size(); ++i) {
        SteadyPitchEntry const& e = k_steady_pitch_intervals[i];
        EXPECT_EQ(steadyPitchInterval(e.suit, e.weapon), e.interval)
            << suit::name(e.suit) << " " << weapon::name(e.weapon);
        for (std::size_t j = i + 1; j < k_steady_pitch_intervals.size(); ++j) {
            EXPECT_FALSE(k_steady_pitch_intervals[j].suit == e.suit &&
                         k_steady_pitch_intervals[j].weapon == e.weapon);
        }
    }
    for (suit::SuitType const suit : k_suits) {
        EXPECT_EQ(steadyPitchInterval(suit, weapon::WeaponType::k_none), k_no_steady_pitch);
        EXPECT_EQ(steadyPitchInterval(suit, weapon::WeaponType::k_railgun), k_no_steady_pitch);
    }
}

TEST(SteadyPitchWeightTest, AnEmptyIntervalNeverSteadies) {
    for (double p = -90.0; p <= 90.0; p += 0.5) {
        EXPECT_EQ(steadyPitchWeight(k_no_steady_pitch, p), 0.0);
        EXPECT_EQ(steadyPitchWeight({.min_deg = 10, .max_deg = -10}, p), 0.0);
    }
}

TEST(SteadyPitchWeightTest, ZeroAtAndOutsideTheEndsOneABandInside) {
    SteadyPitchInterval const iv{.min_deg = -40, .max_deg = 30};
    double const band = k_steady_release_pitch_band;
    EXPECT_EQ(steadyPitchWeight(iv, -40.0), 0.0);
    EXPECT_EQ(steadyPitchWeight(iv, 30.0), 0.0);
    EXPECT_EQ(steadyPitchWeight(iv, -60.0), 0.0);
    EXPECT_EQ(steadyPitchWeight(iv, 50.0), 0.0);
    EXPECT_EQ(steadyPitchWeight(iv, -40.0 + band), 1.0);
    EXPECT_EQ(steadyPitchWeight(iv, 30.0 - band), 1.0);
    EXPECT_EQ(steadyPitchWeight(iv, 0.0), 1.0);
    EXPECT_NEAR(steadyPitchWeight(iv, -40.0 + (band / 2.0)), 0.5, 1e-12);
    EXPECT_NEAR(steadyPitchWeight(iv, 30.0 - (band / 2.0)), 0.5, 1e-12);
}

TEST(SteadyPitchWeightTest, RisesStrictlyThroughTheBandAndIsContinuousAndFlatAtItsEnds) {
    SteadyPitchInterval const iv{.min_deg = -40, .max_deg = 30};
    double const band = k_steady_release_pitch_band;
    double const step = band / 200.0;
    double previous = steadyPitchWeight(iv, -40.0);
    for (int i = 1; i < 200; ++i) {
        double const p = -40.0 + (step * i);
        double const w = steadyPitchWeight(iv, p);
        EXPECT_GT(w, previous) << p;
        EXPECT_LT(w - previous, 2.0 * step / band) << p;  // 3s^2 - 2s^3 has slope at most 3/2
        previous = w;
    }
    double const h = 1e-4;
    EXPECT_LT(steadyPitchWeight(iv, -40.0 + h) / h, 1e-3);
    EXPECT_LT((1.0 - steadyPitchWeight(iv, -40.0 + band - h)) / h, 1e-3);
}

TEST(SteadyPitchWeightTest, ANarrowIntervalSteadiesPartlyButNeverFully) {
    SteadyPitchInterval const iv{.min_deg = 10, .max_deg = 14};
    for (double p = 10.5; p < 14.0; p += 0.5) {
        double const w = steadyPitchWeight(iv, p);
        EXPECT_GT(w, 0.0) << p;
        EXPECT_LT(w, 1.0) << p;
    }
}

TEST(SteadyWeightTest, ZeroBelowTheBandOneAboveHalfInTheMiddle) {
    EXPECT_EQ(steadyWeight(-10.0 * mm), 0.0);
    EXPECT_EQ(steadyWeight(0.0 * mm), 0.0);
    EXPECT_EQ(steadyWeight(k_steady_release_band), 1.0);
    EXPECT_EQ(steadyWeight(k_steady_release_band + 100.0 * mm), 1.0);
    EXPECT_NEAR(steadyWeight(k_steady_release_band / 2.0), 0.5, 1e-12);
}

TEST(SteadyWeightTest, StrictlyIncreasingInsideTheBandWithZeroSlopeAtItsEnds) {
    MilliMeterF64 const step = k_steady_release_band / 200.0;
    double previous = 0.0;
    for (int i = 1; i < 200; ++i) {
        double const w = steadyWeight(step * static_cast<double>(i));
        EXPECT_GT(w, previous) << i;
        previous = w;
    }
    MilliMeterF64 const h = 1e-4 * mm;
    EXPECT_LT(steadyWeight(h), 1e-6);
    EXPECT_GT(steadyWeight(k_steady_release_band - h), 1.0 - 1e-6);
}

TEST(SteadyViewPitchDegTest, IsTheStatesViewPitchInDegrees) {
    PlayerState state;
    for (double const deg : {-85.0, -30.0, 0.0, 12.5, 60.0, 85.0}) {
        state.live.look.view_pitch = pitchToQuantum(deg * k_deg);
        EXPECT_DOUBLE_EQ(steadyViewPitchDeg(state),
                         pitchFromQuantum(state.live.look.view_pitch) * (180.0 / std::numbers::pi));
        EXPECT_NEAR(steadyViewPitchDeg(state), deg, 0.1);
    }
}

// detail::steadyWristDepth: the larger of the palm's half thickness and the wrist-end forearm
// radius plus the clearance, so the steadying forearm's wrist end stays out of the gun.
TEST(SteadyWristDepthTest, ClearsBothThePalmAndTheForearmsWristEnd) {
    for (suit::SuitType const suit : k_suits) {
        Length const palm = MilliMeterF64{suitHand(suit).palm_half.up};
        Length const wrist_end =
            MilliMeterF64{suitGeometry(suit).body_proportions.forearm_radius.end} +
            k_steady_wrist_clearance;
        Length const d = detail::steadyWristDepth(suit);
        EXPECT_QUANTITY_EQ(d, std::max(palm, wrist_end)) << suit::name(suit);
    }
}

// detail::steadyTilt: non-negative, and it lifts the hand's top face at the open hand's reach
// onto the bottom face plane: x sin(theta) + c cos(theta) == d, 0 when d == c.
TEST(SteadyTiltTest, LiftsTheTopOfTheOpenHandOntoTheBoxsBottomFacePlane) {
    for (suit::SuitType const suit : k_suits) {
        double const theta = detail::steadyTilt(suit);
        EXPECT_GE(theta, 0.0);
        Length const x =
            detail::wristToPalm(suit) + detail::handForwardReach(suit, HandGrip::k_cradle);
        Length const c = MilliMeterF64{suitHand(suit).palm_half.up};
        Length const d = detail::steadyWristDepth(suit);
        if (d == c) {
            EXPECT_EQ(theta, 0.0) << suit::name(suit);
        } else if (d <= magnitude(Vec3<Length>{x, c, 0.0 * mm})) {
            EXPECT_QUANTITY_NEAR(x * std::sin(theta) + c * std::cos(theta), d, 1e-6 * mm)
                << suit::name(suit);
        }
    }
}

// steadyMargin: 1-Lipschitz in the left shoulder, and positive exactly when leftSteadyPoint finds
// a wrist on the moved box within the steady reach (away from the rounding band at 0).
TEST(SteadyMarginTest, IsLipschitzInTheShoulderAndAgreesWithLeftSteadyPoint) {
    int compared = 0;
    for (HoldCase const& hc : holdCases()) {
        PlayerState const state = holding(hc.suit, hc.weapons, hc.slot);
        weapon::WeaponType const w = hc.weapons[static_cast<std::size_t>(hc.slot)];
        weapon::WeaponCategoryType const carrier = carrierClass(hc.suit, hc.weapons, hc.slot);
        if (carrier != weapon::WeaponCategoryType::k_small &&
            carrier != weapon::WeaponCategoryType::k_medium) {
            continue;
        }
        BodyProportions const& p = suitGeometry(hc.suit).body_proportions;
        Length const reach = MilliMeterF64{p.upper_arm_length + p.forearm_length};
        for (Vec3<double> const& view : aimClasses()) {
            WeaponAim const aim = aimAlong(state, view);
            WeaponBoxPose const held = firingWeaponPose(state, aim, hc.slot);
            Vec3<Length> const shoulder = humanArmPoses(state, aim, k_now).left.shoulder;
            MilliMeterF64 const margin = steadyMargin(hc.suit, held, w, carrier, shoulder);
            for (Vec3<double> const& dir :
                 {Vec3<double>{1.0, 0.0, 0.0}, Vec3<double>{0.0, 1.0, 0.0},
                  Vec3<double>{0.0, 0.0, 1.0}}) {
                for (Length const move : {-80.0 * mm, 25.0 * mm, 300.0 * mm}) {
                    MilliMeterF64 const moved =
                        steadyMargin(hc.suit, held, w, carrier, shoulder + dir * move);
                    EXPECT_LE(abs(moved - margin), abs(move) + 1e-6 * mm);
                }
            }
            if (abs(margin) < 1e-3 * mm) continue;
            WeaponBoxPose grip_box = held;
            grip_box.half_extents = weaponFrameVec(weaponGripHalfExtents(w));
            bool const found = leftSteadyPoint(detail::steadyBox(hc.suit, grip_box, w, carrier),
                                               shoulder, reach * k_steady_reach_fraction)
                                   .has_value();
            EXPECT_EQ(found, margin > 0.0 * mm) << suit::name(hc.suit) << " " << weapon::name(w);
            ++compared;
        }
    }
    EXPECT_GT(compared, 0);
}

// settledHoldArms with an explicit interval: an empty interval leaves the left arm the ready pose
// for every small and medium gun, and the right hand's grip does not depend on the interval.
TEST(SettledHoldArmsTest, AnEmptySteadyIntervalLeavesTheLeftArmReadyAndTheRightGripUnchanged) {
    int checked = 0;
    for (HoldCase const& hc : holdCases()) {
        PlayerState const state = holding(hc.suit, hc.weapons, hc.slot);
        weapon::WeaponCategoryType const carrier = carrierClass(hc.suit, hc.weapons, hc.slot);
        if (carrier != weapon::WeaponCategoryType::k_small &&
            carrier != weapon::WeaponCategoryType::k_medium) {
            continue;
        }
        for (Vec3<double> const& view : aimClasses()) {
            WeaponAim const aim = aimAlong(state, view);
            WeaponBoxPose const held = firingWeaponPose(state, aim, hc.slot);
            HumanArmPoses const none = settledHoldArms(state, aim, held, k_no_steady_pitch);
            HumanArmPoses const all = settledHoldArms(
                state, aim, held, SteadyPitchInterval{.min_deg = -90, .max_deg = 90});
            expectReadyArm(none.left, bodyPartPoses(state, aim.frame), BodySide::k_left);
            EXPECT_EQ(none.right.hold, HandHold::k_grip);
            EXPECT_EQ(all.right.hold, HandHold::k_grip);
            expectVecNear(none.right.wrist, all.right.wrist, k_tol);
            expectVecNear(none.right.elbow, all.right.elbow, k_tol);
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

// settledHoldArms without an interval is the explicit overload with the suit's own interval of the
// current gun, and equals humanArmPoses on a settled hold at the firing pose.
TEST(SettledHoldArmsTest, TheDefaultIntervalIsTheSuitsOwnAndMatchesHumanArmPoses) {
    for (HoldCase const& hc : holdCases()) {
        PlayerState const state = holding(hc.suit, hc.weapons, hc.slot);
        weapon::WeaponType const w = hc.weapons[static_cast<std::size_t>(hc.slot)];
        for (Vec3<double> const& view : aimClasses()) {
            WeaponAim const aim = aimAlong(state, view);
            WeaponBoxPose const held = firingWeaponPose(state, aim, hc.slot);
            HumanArmPoses const own = settledHoldArms(state, aim, held);
            HumanArmPoses const explicit_own =
                settledHoldArms(state, aim, held, steadyPitchInterval(hc.suit, w));
            HumanArmPoses const runtime = humanArmPoses(state, aim, k_now);
            bool const carried = carriedHandSlot(state, AgentPresentation{}).has_value();
            for (HumanArmPoses const* other : {&explicit_own, &runtime}) {
                EXPECT_EQ(own.left.hold, other->left.hold);
                expectVecNear(own.left.wrist, other->left.wrist, k_tol);
                expectVecNear(own.left.elbow, other->left.elbow, k_tol);
                if (other == &runtime && carried) continue;
                EXPECT_EQ(own.right.hold, other->right.hold);
                expectVecNear(own.right.wrist, other->right.wrist, k_tol);
                expectVecNear(own.right.elbow, other->right.elbow, k_tol);
            }
        }
    }
}

// k_hold_reach_fraction is documented as the steadying hand's own k_steady_reach_fraction.
TEST(HoldReachFractionTest, IsTheSteadyReachFraction) {
    EXPECT_EQ(k_hold_reach_fraction, k_steady_reach_fraction);
    EXPECT_LT(k_hold_reach_fraction, 1.0);
}

void expectVecEq(Vec3<Length> const& a, Vec3<Length> const& b) {
    EXPECT_QUANTITY_EQ(a.x, b.x);
    EXPECT_QUANTITY_EQ(a.y, b.y);
    EXPECT_QUANTITY_EQ(a.z, b.z);
}

void expectDirEq(Vec3<double> const& a, Vec3<double> const& b) {
    EXPECT_EQ(a.x, b.x);
    EXPECT_EQ(a.y, b.y);
    EXPECT_EQ(a.z, b.z);
}

void expectArmEq(HumanArmPose const& a, HumanArmPose const& b) {
    expectVecEq(a.shoulder, b.shoulder);
    expectVecEq(a.elbow, b.elbow);
    expectVecEq(a.wrist, b.wrist);
    expectDirEq(a.hand_forward, b.hand_forward);
    expectDirEq(a.hand_up, b.hand_up);
    EXPECT_EQ(a.hold, b.hold);
    EXPECT_EQ(a.grip, b.grip);
}

PlayerState atPitch(HoldCase const& hc, double pitch_deg) {
    PlayerState state = holding(hc.suit, hc.weapons, hc.slot);
    state.live.look.view_pitch = pitchToQuantum(pitch_deg * k_deg);
    return state;
}

WeaponAim viewAimAt(PlayerState const& state, double pitch_deg) {
    return aimAlong(state, aimDirFromYawPitch(0.0, pitch_deg * k_deg));
}

// settledHoldArms on the firing pose is humanArmPoses bit for bit on a settled hold, and
// skeletonWithArms of it is posedSkeleton bit for bit: at the pitch extremes and level, laser
// shown and not, with the zero motion and the standing motion.
TEST(SettledHoldArmsTest, OnTheFiringPoseIsHumanArmPosesAndPosedSkeletonBitForBit) {
    for (HoldCase const& hc : holdCases()) {
        for (double const pitch : {-89.0, 0.0, 89.0}) {
            for (bool const laser : {false, true}) {
                PlayerState state = atPitch(hc, pitch);
                state.live.look.laser_on = laser;
                WeaponAim const aim = viewAimAt(state, pitch);
                for (BodyMotion const& motion : {BodyMotion{}, bodyMotionTarget(state, aim)}) {
                    SCOPED_TRACE(::testing::Message()
                                 << suit::name(hc.suit) << " slot " << static_cast<int>(hc.slot)
                                 << " pitch " << pitch << " laser " << laser);
                    WeaponBoxPose const held = firingWeaponPose(state, aim, hc.slot);
                    HumanArmPoses const settled = settledHoldArms(state, aim, held, motion);
                    HumanArmPoses const runtime = humanArmPoses(state, aim, k_now, motion);
                    expectArmEq(settled.left, runtime.left);
                    if (carriedHandSlot(state, AgentPresentation{}).has_value()) continue;
                    expectArmEq(settled.right, runtime.right);
                    SkeletonPose const a = detail::skeletonWithArms(state, aim, settled, motion);
                    SkeletonPose const b = posedSkeleton(state, aim, k_now, motion);
                    for (std::size_t i = 0; i < a.bones.size(); ++i) {
                        expectVecEq(a.bones[i].origin, b.bones[i].origin);
                        expectDirEq(a.bones[i].right, b.bones[i].right);
                        expectDirEq(a.bones[i].forward, b.bones[i].forward);
                        expectDirEq(a.bones[i].up, b.bones[i].up);
                    }
                }
            }
        }
    }
}

// For a k_large, k_arm, k_melee or k_none carrier settledHoldArms ignores `held`.
TEST(SettledHoldArmsTest, IgnoresTheHeldBoxWithoutAHandHeldCarrier) {
    WeaponBoxPose const a{.center = {0.0 * mm, 0.0 * mm, 0.0 * mm},
                          .forward = {1.0, 0.0, 0.0},
                          .right = {0.0, -1.0, 0.0},
                          .up = {0.0, 0.0, 1.0},
                          .half_extents = {30.0 * mm, 30.0 * mm, 200.0 * mm}};
    WeaponBoxPose const b{.center = {1300.0 * mm, -600.0 * mm, 1500.0 * mm},
                          .forward = {0.0, 1.0, 0.0},
                          .right = {1.0, 0.0, 0.0},
                          .up = {0.0, 0.0, 1.0},
                          .half_extents = {10.0 * mm, 10.0 * mm, 50.0 * mm}};
    std::array<int, 4> seen{};
    std::vector<HoldCase> cases = holdCases();
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = emptyWeapons();
        cases.push_back({suit, weapons, InventorySlot::k_melee});
        cases.push_back({suit, weapons, InventorySlot::k_weapon_1});
    }
    for (HoldCase const& hc : cases) {
        Category const carrier = carrierClass(hc.suit, hc.weapons, hc.slot);
        std::size_t index = 0;
        switch (carrier) {
            case Category::k_large:
                index = 0;
                break;
            case Category::k_arm:
                index = 1;
                break;
            case Category::k_melee:
                index = 2;
                break;
            case Category::k_none:
                index = 3;
                break;
            default:
                continue;
        }
        ++seen[index];
        for (double const pitch : {-60.0, 0.0, 60.0}) {
            for (bool const laser : {false, true}) {
                PlayerState state = atPitch(hc, pitch);
                state.live.look.laser_on = laser;
                WeaponAim const aim = viewAimAt(state, pitch);
                BodyMotion const motion = bodyMotionTarget(state, aim);
                HumanArmPoses const with_a = settledHoldArms(state, aim, a, motion);
                HumanArmPoses const with_b = settledHoldArms(state, aim, b, motion);
                expectArmEq(with_a.left, with_b.left);
                expectArmEq(with_a.right, with_b.right);
                EXPECT_NE(with_a.right.hold, HandHold::k_grip);
            }
        }
    }
    for (std::size_t i = 0; i < seen.size(); ++i) EXPECT_GT(seen[i], 0) << "carrier class " << i;
}

// A gun whose steady interval is empty is held one-handed at every pitch: the left arm is the
// ready pose.
TEST(SettledHoldArmsTest, AGunWithAnEmptySteadyIntervalIsHeldOneHandedAtEveryPitch) {
    int checked = 0;
    for (SteadyPitchEntry const& e : k_steady_pitch_intervals) {
        if (e.interval.min_deg <= e.interval.max_deg) continue;
        for (Category const carrier : {Category::k_small, Category::k_medium}) {
            if (carriersOf(e.suit, carrier) == 0) continue;
            if (toUnderlying(weapon::category(e.weapon)) > toUnderlying(carrier)) continue;
            HoldCase const hc = heldBy(e.suit, e.weapon, carrier);
            if (carrierClass(hc.suit, hc.weapons, hc.slot) != carrier) continue;
            for (int pitch = -85; pitch <= 85; pitch += 5) {
                PlayerState const state = atPitch(hc, pitch);
                WeaponAim const aim = viewAimAt(state, pitch);
                HumanArmPoses const arms =
                    settledHoldArms(state, aim, firingWeaponPose(state, aim, hc.slot));
                expectReadyArm(arms.left, bodyPartPoses(state, aim.frame), BodySide::k_left);
                ++checked;
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// The hold cases whose carrier is hand-held (k_side_arm, k_small, k_medium).
std::vector<HoldCase> handHeldCases() {
    std::vector<HoldCase> out;
    for (HoldCase const& hc : holdCases()) {
        Category const carrier = carrierClass(hc.suit, hc.weapons, hc.slot);
        if (carrier == Category::k_side_arm || carrier == Category::k_small ||
            carrier == Category::k_medium) {
            out.push_back(hc);
        }
    }
    return out;
}

// humanArmPoses' tube-switch rule at steep aim: the right hand grips through the whole switch
// (k_grip, not eased off, even where the settled hold lets the grip go), and a left arm off the
// ready pose in the settled hold (steadying or easing) is the ready pose while t < k_tube_in_end.
TEST(HumanArmPosesTest, ThroughATubeSwitchTheRightHandGripsAtEveryPitch) {
    int eased_settled = 0;
    int checked = 0;
    for (HoldCase const& hc : holdCases()) {
        Category const carrier = carrierClass(hc.suit, hc.weapons, hc.slot);
        if (carrier != Category::k_small && carrier != Category::k_medium) continue;
        std::int64_t const duration = toNanos(slotSwitchDuration(hc.suit, hc.weapons, hc.slot));
        for (double const pitch : {-89.0, -60.0, 45.0, 70.0, 80.0, 89.0}) {
            PlayerState state = atPitch(hc, pitch);
            WeaponAim const aim = viewAimAt(state, pitch);
            HumanArmPoses const settled = humanArmPoses(state, aim, k_now);
            if (settled.right.hold != HandHold::k_grip) ++eased_settled;
            for (double const t : {0.25, 0.5, 0.75, 0.95}) {
                state.live.slots.switched_at =
                    k_now -
                    static_cast<std::int64_t>(std::llround(static_cast<double>(duration) * t)) * ns;
                ASSERT_NEAR(slotSwitchProgress(state, k_now), t, 1e-9);
                SCOPED_TRACE(::testing::Message()
                             << suit::name(hc.suit) << " slot " << static_cast<int>(hc.slot)
                             << " pitch " << pitch << " t " << t);
                HumanArmPoses const arms = humanArmPoses(state, aim, k_now);
                EXPECT_EQ(arms.right.hold, HandHold::k_grip);
                if (t < k_tube_in_end) {
                    BodyPartPoses const body = bodyPartPoses(state, aim.frame);
                    if (settled.left.hold == HandHold::k_ready) {
                        // Ready, or an easing steady: the ready pose itself.
                        expectReadyArm(arms.left, body, BodySide::k_left);
                    } else {
                        // A steadying arm keeps its hold, its target the ready target.
                        EXPECT_EQ(arms.left.hold, settled.left.hold);
                        expectVecNear(partOf(body, BodyPartKind::k_forearm, BodySide::k_left).b,
                                      arms.left.wrist, k_on_target);
                    }
                }
                ++checked;
            }
        }
    }
    EXPECT_GT(checked, 0);
    std::printf("[measured] tube-switch cases whose settled right hand is off the grip: %d\n",
                eased_settled);
}

// --- the elbow hint at the right hand-over key ---

// A chest bone off the world axes: a turned heading with a bent torso.
BoneFrame bentChest() {
    PlayerState const state =
        holding(suit::SuitType::k_medium, emptyWeapons(), InventorySlot::k_melee);
    WeaponAim const aim = aimAlong(state, aimDirFromYawPitch(0.7, 0.2));
    SkeletonPose const torso =
        torsoSkeletonPose(state, aim.frame, BodyMotion{.root_roll = 0.1, .torso_pitch = 0.3});
    return torso.bones[toUnderlying(Bone::k_chest)];
}

void expectVecNear(Vec3<double> const& got, Vec3<double> const& want, double tol) {
    EXPECT_NEAR(got.x, want.x, tol);
    EXPECT_NEAR(got.y, want.y, tol);
    EXPECT_NEAR(got.z, want.z, tol);
}

TEST(DefaultElbowHintTest, IsOutAndDownOnEachSide) {
    BoneFrame const chest = bentChest();
    expectVecNear(detail::defaultElbowHint(chest, BodySide::k_right),
                  normalized(chest.right - chest.up), 1e-12);
    expectVecNear(detail::defaultElbowHint(chest, BodySide::k_left),
                  normalized(chest.right * -1.0 - chest.up), 1e-12);
}

TEST(KeyElbowHintTest, IsStraightBackOfTheChest) {
    BoneFrame const chest = bentChest();
    expectVecNear(detail::keyElbowHint(chest), chest.forward * -1.0, 1e-12);
}

TEST(BlendedHintTest, IsFromAtZeroToAtOneAndClampsOutside) {
    BoneFrame const chest = bentChest();
    Vec3<double> const from = detail::defaultElbowHint(chest, BodySide::k_right);
    Vec3<double> const to = detail::keyElbowHint(chest);
    for (double const s : {-1.0, 0.0}) expectVecNear(detail::blendedHint(from, to, s), from, 0.0);
    for (double const s : {1.0, 2.5}) expectVecNear(detail::blendedHint(from, to, s), to, 0.0);
}

TEST(BlendedHintTest, InBetweenIsTheUnitWeightedSum) {
    BoneFrame const chest = bentChest();
    Vec3<double> const from = detail::defaultElbowHint(chest, BodySide::k_left);
    Vec3<double> const to = detail::keyElbowHint(chest);
    for (double const s : {0.1, 0.5, 0.9}) {
        Vec3<double> const got = detail::blendedHint(from, to, s);
        EXPECT_NEAR(magnitude(got), 1.0, 1e-12);
        expectVecNear(got, normalized(from * (1.0 - s) + to * s), 1e-12);
    }
}

TEST(BlendedHintTest, OppositeHintsHalfwayGiveTheTarget) {
    Vec3<double> const from{1.0, 0.0, 0.0};
    Vec3<double> const to{-1.0, 0.0, 0.0};
    expectVecNear(detail::blendedHint(from, to, 0.5), to, 0.0);
}

void expectSameArm(HumanArmPose const& got, HumanArmPose const& want) {
    EXPECT_LE(magnitude(got.shoulder - want.shoulder).numerical_value_in(mm), 1e-6);
    EXPECT_LE(magnitude(got.elbow - want.elbow).numerical_value_in(mm), 1e-6);
    EXPECT_LE(magnitude(got.wrist - want.wrist).numerical_value_in(mm), 1e-6);
}

// At the right hand-over (`t = k_tube_in_end`) of a tube-stowed equip from the melee slot the right
// arm grips the gun on the incoming box: it is the arm solved with the key hint (straight back),
// at a bent and an upright torso.
TEST(HumanArmKeyHintTest, AtTheRightHandOverTheRightArmIsSolvedWithTheKeyHint) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = defaultLoadout(suit).weapons;
        std::int64_t const duration = toNanos(suit::describe(suit).slot_switch_duration);
        for (InventorySlot const slot : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                         InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
            weapon::WeaponCategoryType const c = carrierClass(suit, weapons, slot);
            if (c != weapon::WeaponCategoryType::k_small &&
                c != weapon::WeaponCategoryType::k_medium) {
                continue;
            }
            weapon::WeaponType const w = weapons[static_cast<std::size_t>(slot)];
            PlayerState state = holding(suit, weapons, slot);
            AgentPresentation presentation;
            presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_melee);
            state.live.slots.switched_at =
                k_now - static_cast<std::int64_t>(
                            std::llround(static_cast<double>(duration) * k_tube_in_end)) *
                            ns;
            ASSERT_EQ(slotSwitchProgress(state, k_now), k_tube_in_end);
            for (double const pitch : {-30.0, 0.0, 30.0}) {
                for (double const torso_pitch : {0.0, 0.2}) {
                    SCOPED_TRACE(std::string(suit::name(suit)) + " slot " +
                                 std::to_string(static_cast<int>(slot)) + " pitch " +
                                 std::to_string(pitch) + " torso " + std::to_string(torso_pitch));
                    WeaponAim const aim = aimAlong(state, aimDirFromYawPitch(0.4, pitch * k_deg));
                    BodyMotion const motion{.torso_pitch = torso_pitch};
                    SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, motion);
                    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
                    std::optional<SwitchGunPose> const incoming =
                        tubeSwitchPoses(state, aim, k_now, motion, presentation).incoming;
                    ASSERT_TRUE(incoming.has_value());
                    HumanArmPose const want = detail::solvedArmPose(
                        state, detail::readyArmPose(torso, BodySide::k_right),
                        detail::gripTarget(incoming->box, w, suit, BodySide::k_right),
                        detail::keyElbowHint(chest), HandHold::k_grip, chest.right);
                    HumanArmPoses const arms =
                        humanArmPoses(state, aim, k_now, motion, presentation);
                    EXPECT_EQ(arms.right.hold, HandHold::k_grip);
                    expectSameArm(arms.right, want);
                    ++checked;
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// At the identity pose (centre the origin, axes the world's) the trigger grip point is the
// simulation's grip `weaponGripPoint` carried from the muzzle anchor to the envelope's centre, and
// that is the trigger box's own offset, for every gun a hand carrier holds.
TEST(TriggerGripPointTest, AtTheIdentityPoseIsTheSimulationsGripAndTheTriggerBoxsCentre) {
    WeaponBoxPose box{};
    box.center = Vec3<Length>{0.0 * mm, 0.0 * mm, 0.0 * mm};
    box.right = Vec3<double>{1.0, 0.0, 0.0};
    box.up = Vec3<double>{0.0, 1.0, 0.0};
    box.forward = Vec3<double>{0.0, 0.0, 1.0};
    int checked = 0;
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        Category const c = weapon::describe(type).category;
        if (c != Category::k_side_arm && c != Category::k_small && c != Category::k_medium) {
            continue;
        }
        FrameOffsetMm const g = weaponGripPoint(type, c);
        FrameOffsetMm const a = weaponMuzzleAnchor(type);
        FrameOffsetMm const e = weaponBoxHalfExtents(type);
        Vec3<Length> const from_grip =
            weaponFrameVec(FrameOffsetMm{.right = g.right + a.right,
                                         .forward = g.forward + a.forward + e.forward,
                                         .up = g.up + a.up});
        std::optional<WeaponPart> const trigger = weaponTriggerBox(type, c);
        ASSERT_TRUE(trigger.has_value()) << weapon::name(type);
        Vec3<Length> const from_box = weaponFrameVec(trigger->offset);
        Vec3<Length> const p = triggerGripPoint(box, type);
        SCOPED_TRACE(std::string(weapon::name(type)));
        EXPECT_QUANTITY_EQ(from_grip.x, p.x);
        EXPECT_QUANTITY_EQ(from_grip.y, p.y);
        EXPECT_QUANTITY_EQ(from_grip.z, p.z);
        EXPECT_QUANTITY_EQ(from_box.x, p.x);
        EXPECT_QUANTITY_EQ(from_box.y, p.y);
        EXPECT_QUANTITY_EQ(from_box.z, p.z);
        ++checked;
    }
    EXPECT_GT(checked, 0);
}

}  // namespace
}  // namespace unbound
