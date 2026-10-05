// PLAN-movable-rig: the motion relations the changed pose functions document (body-attached parts
// follow the torso skeleton rigidly, world-referenced ones do not move), per suit, for the four
// motions of acceptance criterion 3, plus the stepWorld smoke. `C` and `V` are built here from
// torsoSkeletonPose and restSkeletonPose: the rigid maps that take the rest chest (pelvis) frame
// onto the posed one. Reach and clearance under a non-zero motion are not promised and not tested.
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/carrier_arm_pose.hpp"
#include "src/unbound/animation/flag_grip.hpp"
#include "src/unbound/animation/flag_pose.hpp"
#include "src/unbound/animation/gripper_pose.hpp"
#include "src/unbound/animation/handover_pose.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/agent_action.hpp"
#include "src/unbound/physics/agent_input.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/deployable.hpp"
#include "src/unbound/physics/events.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/physics/wrist_laser.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/magazine.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using Category = weapon::WeaponCategoryType;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr double k_deg = std::numbers::pi / 180.0;
// A test input, not a tuning value (criterion 3's magnitude).
constexpr double k_angle = 0.3;
constexpr Length k_point_tol = 1e-6 * mm;
constexpr double k_axis_tol = 1e-9;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

// Criterion 3's four motions.
std::array<BodyMotion, 5> const k_motions = {
    BodyMotion{.root_pitch = k_angle}, BodyMotion{.root_roll = k_angle},
    BodyMotion{.torso_pitch = k_angle},
    BodyMotion{.root_pitch = k_angle, .root_roll = k_angle, .torso_pitch = k_angle},
    // PLAN-body-motion: the ski crouch's drop with a bend and a lean.
    BodyMotion{.root_pitch = -k_angle, .torso_pitch = k_angle, .drop = 80.0 * mm}};

std::array<Vec3<double>, 2> const k_aim_dirs = {aimDirFromYawPitch(30.0 * k_deg, 0.0),
                                                aimDirFromYawPitch(200.0 * k_deg, 20.0 * k_deg)};

constexpr std::array<InventorySlot, 4> k_numbered = {
    InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3,
    InventorySlot::k_weapon_4};

constexpr std::array<Bone, 8> k_root_bones = {
    Bone::k_pelvis,    Bone::k_abdomen,     Bone::k_left_thigh, Bone::k_left_shin,
    Bone::k_left_foot, Bone::k_right_thigh, Bone::k_right_shin, Bone::k_right_foot};

bool isRootBone(Bone b) {
    for (Bone const r : k_root_bones) {
        if (r == b) return true;
    }
    return false;
}

std::size_t idx(InventorySlot slot) { return static_cast<std::size_t>(slot); }

// --- expectations ---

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

void expectBoxNear(WeaponBoxPose const& expected, WeaponBoxPose const& actual) {
    expectVecNear(expected.center, actual.center, k_point_tol);
    expectDirNear(expected.forward, actual.forward, k_axis_tol);
    expectDirNear(expected.right, actual.right, k_axis_tol);
    expectDirNear(expected.up, actual.up, k_axis_tol);
    expectVecEq(expected.half_extents, actual.half_extents);
}

void expectBoxEq(WeaponBoxPose const& expected, WeaponBoxPose const& actual) {
    expectVecEq(expected.center, actual.center);
    expectDirEq(expected.forward, actual.forward);
    expectDirEq(expected.right, actual.right);
    expectDirEq(expected.up, actual.up);
    expectVecEq(expected.half_extents, actual.half_extents);
}

bool finite(Vec3<Length> const& v) {
    return std::isfinite(v.x.numerical_value_in(mm)) && std::isfinite(v.y.numerical_value_in(mm)) &&
           std::isfinite(v.z.numerical_value_in(mm));
}

void expectFiniteOrthonormal(WeaponBoxPose const& box) {
    EXPECT_TRUE(finite(box.center));
    EXPECT_NEAR(magnitude(box.forward), 1.0, k_axis_tol);
    EXPECT_NEAR(magnitude(box.right), 1.0, k_axis_tol);
    EXPECT_NEAR(magnitude(box.up), 1.0, k_axis_tol);
    EXPECT_NEAR(dot(box.forward, box.right), 0.0, k_axis_tol);
    EXPECT_NEAR(dot(box.forward, box.up), 0.0, k_axis_tol);
    EXPECT_NEAR(dot(box.right, box.up), 0.0, k_axis_tol);
}

// --- the rigid maps C (chest) and V (pelvis) ---

// Takes `from` onto `to`: a point's coordinates in `from` become the same coordinates in `to`.
struct RigidMap {
    BoneFrame from;
    BoneFrame to;

    [[nodiscard]] Vec3<double> dir(Vec3<double> const& v) const {
        return boneDirection(to, {dot(v, from.right), dot(v, from.forward), dot(v, from.up)});
    }
    [[nodiscard]] Vec3<Length> point(Vec3<Length> const& x) const {
        Vec3<Length> const d = x - from.origin;
        return to.origin + to.right * dot(from.right, d) + to.forward * dot(from.forward, d) +
               to.up * dot(from.up, d);
    }
    [[nodiscard]] WeaponBoxPose box(WeaponBoxPose const& b) const {
        return WeaponBoxPose{.center = point(b.center),
                             .forward = dir(b.forward),
                             .right = dir(b.right),
                             .up = dir(b.up),
                             .half_extents = b.half_extents};
    }
};

RigidMap boneMap(PlayerState const& state, Vec3<double> const& aim_dir, BodyMotion const& m,
                 Bone bone) {
    return RigidMap{restSkeletonPose(state, aim_dir).bones[toUnderlying(bone)],
                    torsoSkeletonPose(state, aim_dir, m).bones[toUnderlying(bone)]};
}

RigidMap chestMap(PlayerState const& state, Vec3<double> const& aim_dir, BodyMotion const& m) {
    return boneMap(state, aim_dir, m, Bone::k_chest);
}

RigidMap pelvisMap(PlayerState const& state, Vec3<double> const& aim_dir, BodyMotion const& m) {
    return boneMap(state, aim_dir, m, Bone::k_pelvis);
}

// --- states ---

WeaponAim along(PlayerState const& state, Vec3<double> const& dir) {
    return WeaponAim{dir, eyePoint(state) + dir * k_view_aim_distance_mm};
}

// A settled agent (no switch in progress) with its default loadout, `current` drawn and grenades
// on the utility arm.
PlayerState settled(suit::SuitType suit, InventorySlot current) {
    PlayerState state;
    state.agent_id = 7;
    state.suit_type = suit;
    state.body.position = Vec3Point<ExactLength>{800 * mm, -450 * mm, 120 * mm};
    state.body.prev_position = state.body.position;
    state.body.grounded = true;
    state.arm.item = ArmItem::k_grenade;
    state.arm.items_ready = armCapacity(suit, ArmItem::k_grenade);
    state.loadout.weapons = defaultLoadout(suit).weapons;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        state.slots.magazine_rounds[i] = magazineRounds(state.loadout.weapons[i]);
    }
    state.slots.current = static_cast<std::uint8_t>(current);
    state.slots.previous = state.slots.current;
    state.look.laser_warmup_ns = k_laser_warmup_ns;
    return state;
}

bool occupied(PlayerState const& state, InventorySlot slot) {
    return state.loadout.weapons[idx(slot)] != weapon::WeaponType::k_none;
}

Category classOf(PlayerState const& state, InventorySlot slot) {
    return carrierClass(state.suit_type, state.loadout.weapons, slot);
}

bool pairCarried(PlayerState const& state, InventorySlot slot) {
    Category const c = classOf(state, slot);
    return c == Category::k_small || c == Category::k_medium;
}

bool hasLargeArm(suit::SuitType suit) {
    return suitGeometry(suit).carriers.large_arm.segment_count > 0;
}

// --- weaponBoxPoses, idleWeaponPose ---

TEST(MotionRelationsTest, EveryStowedPairOrLargeGunRidesOnTheChestAndTheHeldGunDoesNotMove) {
    for (suit::SuitType const suit : k_suits) {
        for (InventorySlot const current : k_numbered) {
            PlayerState const state = settled(suit, current);
            if (!occupied(state, current)) continue;
            for (Vec3<double> const& dir : k_aim_dirs) {
                WeaponAim const aim = along(state, dir);
                auto const rest = weaponBoxPoses(state, aim, k_now);
                for (BodyMotion const& m : k_motions) {
                    RigidMap const c = chestMap(state, dir, m);
                    auto const moved = weaponBoxPoses(state, aim, k_now, m);
                    for (InventorySlot const slot : k_numbered) {
                        if (!occupied(state, slot)) continue;
                        SCOPED_TRACE(::testing::Message() << suit::name(suit) << " current "
                                                          << idx(current) << " slot " << idx(slot));
                        ASSERT_TRUE(rest[idx(slot)].has_value());
                        ASSERT_TRUE(moved[idx(slot)].has_value());
                        if (slot == current) {
                            WeaponBoxPose const held = heldWeaponPose(state, aim);
                            expectBoxEq(held, *rest[idx(slot)]);
                            expectBoxEq(held, *moved[idx(slot)]);
                            continue;
                        }
                        Category const cls = classOf(state, slot);
                        if (cls != Category::k_small && cls != Category::k_medium &&
                            cls != Category::k_large) {
                            continue;
                        }
                        expectBoxNear(c.box(*rest[idx(slot)]), *moved[idx(slot)]);
                        expectBoxNear(c.box(idleWeaponPose(state, aim, k_now, slot)),
                                      idleWeaponPose(state, aim, k_now, slot, m));
                    }
                }
            }
        }
    }
}

// --- swingKeyframe ---

TEST(MotionRelationsTest, TheChestSwingKeysRideOnTheChestAndTheHipKeysOnThePelvis) {
    constexpr std::array<SwingKey, 5> k_keys = {SwingKey::k_stow, SwingKey::k_hand_over,
                                                SwingKey::k_front_turned, SwingKey::k_hand_back,
                                                SwingKey::k_hip_up};
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = settled(suit, InventorySlot::k_melee);
        for (Vec3<double> const& dir : k_aim_dirs) {
            WeaponAim const aim = along(state, dir);
            for (BodyMotion const& m : k_motions) {
                RigidMap const c = chestMap(state, dir, m);
                RigidMap const v = pelvisMap(state, dir, m);
                for (InventorySlot const slot : k_numbered) {
                    if (!occupied(state, slot) || !pairCarried(state, slot)) continue;
                    for (SwingKey const key : k_keys) {
                        SCOPED_TRACE(::testing::Message()
                                     << suit::name(suit) << " slot " << idx(slot) << " key "
                                     << static_cast<int>(key));
                        bool const hip = key == SwingKey::k_hand_over || key == SwingKey::k_hip_up;
                        RigidMap const& map = hip ? v : c;
                        expectBoxNear(map.box(swingKeyframe(state, aim, slot, key)),
                                      swingKeyframe(state, aim, slot, key, m));
                    }
                }
            }
        }
    }
}

// Criterion 6: a bend of the torso alone leaves the hip keys where they are; a lean of the root
// moves them.
TEST(MotionRelationsTest, TheHipKeysStayUnderATorsoBendAndMoveUnderARootLean) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = settled(suit, InventorySlot::k_melee);
        WeaponAim const aim = along(state, k_aim_dirs[0]);
        for (InventorySlot const slot : k_numbered) {
            if (!occupied(state, slot) || !pairCarried(state, slot)) continue;
            for (SwingKey const key : {SwingKey::k_hand_over, SwingKey::k_hip_up}) {
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " slot " << idx(slot));
                WeaponBoxPose const rest = swingKeyframe(state, aim, slot, key);
                WeaponBoxPose const bent =
                    swingKeyframe(state, aim, slot, key, {.torso_pitch = k_angle});
                expectBoxNear(rest, bent);
                WeaponBoxPose const leant =
                    swingKeyframe(state, aim, slot, key, {.root_pitch = k_angle});
                EXPECT_GT(magnitude(leant.center - rest.center), 1.0 * mm);
            }
        }
    }
}

// --- weaponArmRoot, hangingWeaponPose ---

TEST(MotionRelationsTest, TheWeaponArmRootAndTheHangingGunRideOnTheChest) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = settled(suit, InventorySlot::k_melee);
        for (double const side : {1.0, -1.0}) {
            if (side < 0.0 && !hasLargeArm(suit)) continue;
            for (Vec3<double> const& dir : k_aim_dirs) {
                for (BodyMotion const& m : k_motions) {
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " side " << side);
                    RigidMap const c = chestMap(state, dir, m);
                    expectVecNear(c.point(weaponArmRoot(state, dir, side)),
                                  weaponArmRoot(state, dir, side, m), k_point_tol);
                    weapon::WeaponType const gun =
                        side > 0.0 ? weapon::WeaponType::k_railgun : weapon::WeaponType::k_mortar;
                    expectBoxNear(c.box(hangingWeaponPose(state, dir, side, gun)),
                                  hangingWeaponPose(state, dir, side, gun, m));
                }
            }
        }
    }
}

// --- carrierArmPoses ---

// Roots and pair waypoints ride on the chest; the large arm too while its gun hangs (the large slot
// neither current nor just left, or no large weapon).
TEST(MotionRelationsTest, CarrierArmRootsWaypointsAndTheHangingLargeArmRideOnTheChest) {
    for (suit::SuitType const suit : k_suits) {
        for (InventorySlot const current :
             {InventorySlot::k_melee, InventorySlot::k_weapon_1, InventorySlot::k_weapon_2}) {
            PlayerState const state = settled(suit, current);
            if (!occupied(state, current)) continue;
            bool const large_drawn = occupied(state, current) &&
                                     current != InventorySlot::k_melee &&
                                     classOf(state, current) == Category::k_large;
            for (Vec3<double> const& dir : k_aim_dirs) {
                WeaponAim const aim = along(state, dir);
                CarrierArmPoses const rest = carrierArmPoses(state, aim, k_now);
                for (BodyMotion const& m : k_motions) {
                    RigidMap const c = chestMap(state, dir, m);
                    CarrierArmPoses const moved = carrierArmPoses(state, aim, k_now, m);
                    ASSERT_EQ(rest.count, moved.count);
                    for (std::size_t a = 0; a < rest.count; ++a) {
                        CarrierArmPose const& r = rest.arms[a];
                        CarrierArmPose const& p = moved.arms[a];
                        SCOPED_TRACE(::testing::Message() << suit::name(suit) << " current "
                                                          << idx(current) << " arm " << a);
                        ASSERT_EQ(r.segment_count, p.segment_count);
                        expectVecNear(c.point(r.joint[0]), p.joint[0], k_point_tol);
                        if (r.carrier == Category::k_large) {
                            if (large_drawn) continue;
                            expectVecNear(c.point(r.joint[1]), p.joint[1], k_point_tol);
                            expectVecNear(c.point(r.joint[2]), p.joint[2], k_point_tol);
                        } else {
                            expectVecNear(c.point(r.joint[1]), p.joint[1], k_point_tol);
                        }
                    }
                }
            }
        }
    }
}

// --- armPose ---

TEST(MotionRelationsTest, TheIdleUtilityArmRidesOnTheChest) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = settled(suit, InventorySlot::k_weapon_1);
        ASSERT_EQ(armMotion(state).phase, ArmPhase::k_idle);
        for (Vec3<double> const& dir : k_aim_dirs) {
            WeaponAim const aim = along(state, dir);
            ArmPose const rest = armPose(state, aim, k_now, {});
            for (BodyMotion const& m : k_motions) {
                RigidMap const c = chestMap(state, dir, m);
                ArmPose const moved = armPose(state, aim, k_now, {}, m);
                ASSERT_EQ(rest.segment_count, moved.segment_count);
                for (std::size_t j = 0; j <= rest.segment_count; ++j) {
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " joint " << j);
                    expectVecNear(c.point(rest.joint[j]), moved.joint[j], k_point_tol);
                }
            }
        }
    }
}

// At k_return progress 0 of a throw (armMotion: elapsed == the swing) the hand is on throwOrigin
// whatever the motion, while throwOrigin is within the arm's reach of the moved root.
TEST(MotionRelationsTest, AtTheReleaseTheHandIsOnThrowOriginForEveryMotionWithinReach) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = settled(suit, InventorySlot::k_weapon_1);
        state.arm.cooldown_remaining = armFireCooldownNs(state.arm.item) - k_arm_throw_swing_ns;
        ASSERT_EQ(armMotion(state).phase, ArmPhase::k_return);
        ASSERT_EQ(armMotion(state).progress, 0.0);
        auto const lengths = suitGeometry(suit).arm.segment_lengths;
        Length const reach =
            MilliMeterF64{lengths[0]} + MilliMeterF64{lengths[1]} + MilliMeterF64{lengths[2]};
        int checked = 0;
        for (Vec3<double> const& dir : k_aim_dirs) {
            WeaponAim const aim = along(state, dir);
            Vec3<Length> const origin = throwOrigin(state, dir);
            for (BodyMotion const& m : k_motions) {
                ArmPose const arm = armPose(state, aim, k_now, {}, m);
                if (magnitude(origin - arm.joint[0]) > reach) continue;
                ++checked;
                SCOPED_TRACE(::testing::Message() << suit::name(suit));
                expectVecNear(origin, arm.joint[arm.segment_count], k_point_tol);
            }
        }
        EXPECT_GT(checked, 0);
    }
}

// --- humanArmPoses ---

TEST(MotionRelationsTest, TheShouldersAreTheTorsoSkeletonsUpperArmOrigins) {
    for (suit::SuitType const suit : k_suits) {
        for (InventorySlot const current : {InventorySlot::k_melee, InventorySlot::k_weapon_1}) {
            PlayerState const state = settled(suit, current);
            for (Vec3<double> const& dir : k_aim_dirs) {
                for (BodyMotion const& m : k_motions) {
                    SkeletonPose const t = torsoSkeletonPose(state, dir, m);
                    HumanArmPoses const arms = humanArmPoses(state, along(state, dir), k_now, m);
                    SCOPED_TRACE(::testing::Message() << suit::name(suit));
                    expectVecNear(t.bones[toUnderlying(Bone::k_left_upper_arm)].origin,
                                  arms.left.shoulder, 1e-9 * mm);
                    expectVecNear(t.bones[toUnderlying(Bone::k_right_upper_arm)].origin,
                                  arms.right.shoulder, 1e-9 * mm);
                }
            }
        }
    }
}

// With the melee slot drawn and no swing both arms are k_ready: the torso skeleton's arm bones.
TEST(MotionRelationsTest, AReadyArmIsTheTorsoSkeletonsArmBones) {
    struct Side {
        HumanArmPose HumanArmPoses::* arm;
        Bone upper;
        Bone fore;
        Bone hand;
    };
    constexpr std::array<Side, 2> k_sides = {
        Side{&HumanArmPoses::left, Bone::k_left_upper_arm, Bone::k_left_forearm, Bone::k_left_hand},
        Side{&HumanArmPoses::right, Bone::k_right_upper_arm, Bone::k_right_forearm,
             Bone::k_right_hand}};
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = settled(suit, InventorySlot::k_melee);
        for (Vec3<double> const& dir : k_aim_dirs) {
            for (BodyMotion const& m : k_motions) {
                SkeletonPose const t = torsoSkeletonPose(state, dir, m);
                HumanArmPoses const arms = humanArmPoses(state, along(state, dir), k_now, m);
                for (Side const& s : k_sides) {
                    HumanArmPose const& arm = arms.*(s.arm);
                    SCOPED_TRACE(::testing::Message() << suit::name(suit));
                    ASSERT_EQ(arm.hold, HandHold::k_ready);
                    expectVecNear(t.bones[toUnderlying(s.upper)].origin, arm.shoulder, 1e-9 * mm);
                    expectVecNear(t.bones[toUnderlying(s.fore)].origin, arm.elbow, 1e-9 * mm);
                    expectVecNear(t.bones[toUnderlying(s.hand)].origin, arm.wrist, 1e-9 * mm);
                }
            }
        }
    }
}

// A settled gripping right hand keeps its palm on the gun (the palm target is world-referenced),
// checked where the wrist target stays clear of both reach limits from the moved shoulder.
TEST(MotionRelationsTest, AGrippingPalmOnTheHeldGunDoesNotMoveWithTheBody) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        auto const& p = suitGeometry(suit).body_proportions;
        Length const upper = MilliMeterF64{p.upper_arm_length};
        Length const fore = MilliMeterF64{p.forearm_length};
        Length const outer = upper + fore;
        Length const inner = upper > fore ? upper - fore : fore - upper;
        Length const o = detail::wristToPalm(suit);
        for (InventorySlot const current : k_numbered) {
            PlayerState const state = settled(suit, current);
            if (!occupied(state, current) || classOf(state, current) == Category::k_large) {
                continue;
            }
            for (Vec3<double> const& dir : k_aim_dirs) {
                WeaponAim const aim = along(state, dir);
                HumanArmPose const rest = humanArmPoses(state, aim, k_now).right;
                if (rest.hold != HandHold::k_grip) continue;
                Vec3<Length> const palm = palmCenter(suit, rest);
                for (BodyMotion const& m : k_motions) {
                    HumanArmPose const moved = humanArmPoses(state, aim, k_now, m).right;
                    Length const d = magnitude(palm - moved.shoulder);
                    if (d + o > outer - 1.0 * mm || d - o < inner + 1.0 * mm) continue;
                    ++checked;
                    SCOPED_TRACE(::testing::Message()
                                 << suit::name(suit) << " slot " << idx(current));
                    EXPECT_EQ(moved.hold, HandHold::k_grip);
                    expectVecNear(palm, palmCenter(suit, moved), k_point_tol);
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// --- posedBodyPartPoses ---

void expectSamePart(BodyPartPose const& expected, BodyPartPose const& actual) {
    EXPECT_EQ(expected.kind, actual.kind);
    EXPECT_EQ(expected.side, actual.side);
    expectVecEq(expected.a, actual.a);
    expectVecEq(expected.b, actual.b);
    expectVecEq(expected.box.center, actual.box.center);
    expectDirEq(expected.box.forward, actual.box.forward);
    expectDirEq(expected.box.right, actual.box.right);
    expectDirEq(expected.box.up, actual.box.up);
}

bool isArmPart(BodyPartKind kind) {
    return kind == BodyPartKind::k_shoulder_joint || kind == BodyPartKind::k_upper_arm ||
           kind == BodyPartKind::k_elbow_joint || kind == BodyPartKind::k_forearm ||
           kind == BodyPartKind::k_hand;
}

TEST(MotionRelationsTest, EveryNonArmBodyPartIsPlacedOnTheTorsoSkeleton) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = settled(suit, InventorySlot::k_weapon_1);
        for (Vec3<double> const& dir : k_aim_dirs) {
            WeaponAim const aim = along(state, dir);
            for (BodyMotion const& m : k_motions) {
                BodyPartPoses const posed = posedBodyPartPoses(state, aim, k_now, m);
                BodyPartPoses const on = bodyPartPosesOn(state, torsoSkeletonPose(state, dir, m));
                ASSERT_EQ(posed.count, on.count);
                for (std::size_t i = 0; i < posed.count; ++i) {
                    if (isArmPart(posed.parts[i].kind)) continue;
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " part " << i);
                    expectSamePart(on.parts[i], posed.parts[i]);
                }
            }
        }
    }
}

// Criterion 4: head_pitch moves the parts on the head bone and nothing else.
TEST(MotionRelationsTest, HeadPitchMovesOnlyThePartsOnTheHead) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = settled(suit, InventorySlot::k_weapon_1);
        WeaponAim const aim = along(state, k_aim_dirs[1]);
        BodyPartPoses const rest = posedBodyPartPoses(state, aim, k_now);
        for (double const pitch : {k_angle, -k_angle}) {
            BodyPartPoses const looked =
                posedBodyPartPoses(state, aim, k_now, {.head_pitch = pitch});
            ASSERT_EQ(rest.count, looked.count);
            int head_parts_moved = 0;
            for (std::size_t i = 0; i < rest.count; ++i) {
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " part " << i);
                BodyPartBones const bones = bodyPartBones(rest.parts[i].kind, rest.parts[i].side);
                if (bones.bone == Bone::k_head) {
                    if (rest.parts[i].shape == BodyPartShape::k_box) {
                        head_parts_moved += magnitude(rest.parts[i].box.forward -
                                                      looked.parts[i].box.forward) > 1e-6;
                    } else {
                        head_parts_moved += magnitude(rest.parts[i].a - looked.parts[i].a) +
                                                magnitude(rest.parts[i].b - looked.parts[i].b) >
                                            1e-6 * mm;
                    }
                    continue;
                }
                expectSamePart(rest.parts[i], looked.parts[i]);
            }
            EXPECT_GT(head_parts_moved, 0) << suit::name(suit);
        }
    }
}

// Criterion 6: a torso bend alone leaves the pelvis and leg parts (the abdomen bends with it at the
// waist, PLAN-body-motion fix round 1); a root lean moves them all.
TEST(MotionRelationsTest, TheLowerBodyStaysUnderATorsoBendAndMovesUnderARootLean) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = settled(suit, InventorySlot::k_weapon_1);
        WeaponAim const aim = along(state, k_aim_dirs[0]);
        BodyPartPoses const rest = posedBodyPartPoses(state, aim, k_now);
        BodyPartPoses const bent = posedBodyPartPoses(state, aim, k_now, {.torso_pitch = k_angle});
        BodyPartPoses const leant = posedBodyPartPoses(state, aim, k_now, {.root_pitch = k_angle});
        int lower = 0;
        for (std::size_t i = 0; i < rest.count; ++i) {
            BodyPartBones const bones = bodyPartBones(rest.parts[i].kind, rest.parts[i].side);
            if (!isRootBone(bones.bone) || !isRootBone(bones.end_bone)) continue;
            ++lower;
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " part " << i);
            if (bones.bone != Bone::k_abdomen) expectSamePart(rest.parts[i], bent.parts[i]);
            EXPECT_GT(magnitude(rest.parts[i].a - leant.parts[i].a) +
                          magnitude(rest.parts[i].box.center - leant.parts[i].box.center),
                      1.0 * mm);
        }
        EXPECT_GT(lower, 0);
    }
}

// --- heldFlagPose, armWeaponBoxPose ---

// The pole, bar and patch are world-referenced: the moved pose is the rest pose carried by the
// hand's displacement, and the grip is the moved arm's hand.
TEST(MotionRelationsTest, TheHeldFlagDiffersOnlyByTheMovedHand) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState holder = settled(suit, InventorySlot::k_weapon_1);
        holder.arm.item = ArmItem::k_flag;
        FlagState flag;
        flag.phase = FlagPhase::k_carried;
        flag.holder = holder.agent_id;
        for (Vec3<double> const& dir : k_aim_dirs) {
            WeaponAim const aim{dir, eyePoint(holder) + dir * k_view_aim_distance_mm};
            FlagPose const rest = heldFlagPose(holder, flag, dir, k_now);
            for (BodyMotion const& m : k_motions) {
                FlagPose const moved = heldFlagPose(holder, flag, dir, k_now, m);
                ArmPose const arm =
                    armPose(holder, aim, k_now, std::span<FlagState const>(&flag, 1), m);
                Vec3<Length> const hand = arm.joint[arm.segment_count];
                Vec3<double> const grip = flagGripPoint(moved);
                Vec3<double> const shift = flagGripPoint(moved) - flagGripPoint(rest);
                SCOPED_TRACE(::testing::Message() << suit::name(suit));
                EXPECT_NEAR(grip.x, hand.x.numerical_value_in(mm), 1e-6);
                EXPECT_NEAR(grip.y, hand.y.numerical_value_in(mm), 1e-6);
                EXPECT_NEAR(grip.z, hand.z.numerical_value_in(mm), 1e-6);
                expectDirNear(rest.pole_top + shift, moved.pole_top, 1e-6);
                expectDirNear(rest.pole_bottom + shift, moved.pole_bottom, 1e-6);
                expectDirNear(rest.patch_center + shift, moved.patch_center, 1e-6);
                expectDirNear(rest.tbar_axis, moved.tbar_axis, k_axis_tol);
                expectDirNear(rest.patch_normal, moved.patch_normal, k_axis_tol);
            }
        }
    }
}

// The arm-slot gun hangs from the utility arm while unselected: only that hanging box follows the
// chest.
TEST(MotionRelationsTest, TheHangingArmSlotGunRidesOnTheChest) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = settled(suit, InventorySlot::k_weapon_1);
        state.arm.item = ArmItem::k_weapon;
        state.loadout.weapons[idx(InventorySlot::k_arm)] = weapon::WeaponType::k_railgun;
        for (Vec3<double> const& dir : k_aim_dirs) {
            WeaponAim const aim = along(state, dir);
            for (BodyMotion const& m : k_motions) {
                SCOPED_TRACE(::testing::Message() << suit::name(suit));
                expectBoxNear(chestMap(state, dir, m).box(armWeaponBoxPose(state, aim, k_now)),
                              armWeaponBoxPose(state, aim, k_now, m));
            }
        }
    }
}

// --- fix round 1: folded and holding pair members, held items, head pitch, grippers ---

CarrierArmGeometry const& carrierGeometryOf(suit::SuitType suit, Category carrier) {
    CarrierArms const& arms = suitGeometry(suit).carriers;
    if (carrier == Category::k_small) return arms.small_pair;
    if (carrier == Category::k_medium) return arms.medium_pair;
    return arms.large_arm;
}

// The first numbered slot `carrier` carries (carrierArmPoses' "carrier's slot").
std::optional<InventorySlot> carrierSlot(PlayerState const& state, Category carrier) {
    for (InventorySlot const slot : k_numbered) {
        if (occupied(state, slot) && classOf(state, slot) == carrier) return slot;
    }
    return std::nullopt;
}

// A folded pair member (`holding == false`) rides on the chest joint for joint.
TEST(MotionRelationsTest, EveryJointOfAFoldedPairMemberRidesOnTheChest) {
    int folded = 0;
    for (suit::SuitType const suit : k_suits) {
        for (InventorySlot const current : {InventorySlot::k_melee, InventorySlot::k_weapon_1,
                                            InventorySlot::k_weapon_2, InventorySlot::k_weapon_3}) {
            PlayerState const state = settled(suit, current);
            if (!occupied(state, current)) continue;
            for (Vec3<double> const& dir : k_aim_dirs) {
                WeaponAim const aim = along(state, dir);
                CarrierArmPoses const rest = carrierArmPoses(state, aim, k_now);
                for (BodyMotion const& m : k_motions) {
                    RigidMap const c = chestMap(state, dir, m);
                    CarrierArmPoses const moved = carrierArmPoses(state, aim, k_now, m);
                    for (std::size_t a = 0; a < rest.count; ++a) {
                        CarrierArmPose const& r = rest.arms[a];
                        if (r.carrier == Category::k_large || r.holding) continue;
                        ASSERT_FALSE(moved.arms[a].holding);
                        ++folded;
                        for (std::size_t j = 0; j <= r.segment_count; ++j) {
                            SCOPED_TRACE(::testing::Message()
                                         << suit::name(suit) << " arm " << a << " joint " << j);
                            expectVecNear(c.point(r.joint[j]), moved.arms[a].joint[j], k_point_tol);
                        }
                    }
                }
            }
        }
    }
    EXPECT_GT(folded, 0);
}

// At rest (the pair's slot neither current nor just left) the front member holds `front = B.center
// + B.forward * z` and the aft member `aft = B.center - B.forward * z` of the moved stow box; the
// front member is the small pair's left and the medium pair's right. A member on its target at
// zero motion stays on it within the chain tolerance while the target is within 4L of joint[1].
TEST(MotionRelationsTest, AHoldingPairMemberStaysOnItsTarget) {
    int held = 0;
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = settled(suit, InventorySlot::k_melee);
        for (Vec3<double> const& dir : k_aim_dirs) {
            WeaponAim const aim = along(state, dir);
            auto const target = [&](CarrierArmPose const& arm, BodyMotion const& m) {
                std::optional<InventorySlot> const slot = carrierSlot(state, arm.carrier);
                WeaponBoxPose const b = *weaponBoxPoses(state, aim, k_now, m)[idx(*slot)];
                bool const front =
                    (arm.carrier == Category::k_small) == (arm.side == BodySide::k_left);
                return b.center + b.forward * (front ? b.half_extents.z : -b.half_extents.z);
            };
            CarrierArmPoses const rest = carrierArmPoses(state, aim, k_now);
            for (BodyMotion const& m : k_motions) {
                CarrierArmPoses const moved = carrierArmPoses(state, aim, k_now, m);
                for (std::size_t a = 0; a < rest.count; ++a) {
                    CarrierArmPose const& r = rest.arms[a];
                    if (r.carrier == Category::k_large || !r.holding) continue;
                    CarrierArmPose const& p = moved.arms[a];
                    Length const four_l =
                        4.0 * MilliMeterF64{carrierGeometryOf(suit, r.carrier).segment_length};
                    if (magnitude(target(r, {}) - r.joint[r.segment_count]) >
                        k_arm_chain_target_tolerance_mm) {
                        continue;
                    }
                    Vec3<Length> const t = target(r, m);
                    if (magnitude(t - p.joint[1]) > four_l) continue;
                    ++held;
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " arm " << a);
                    EXPECT_LE(magnitude(t - p.joint[p.segment_count]),
                              k_arm_chain_target_tolerance_mm);
                }
            }
        }
    }
    EXPECT_GT(held, 0);
}

// A placing arm in its windup holds the deployable by the documented formula of the moved hand.
TEST(MotionRelationsTest, TheHeldPlaceableIsTheDocumentedBoxOfTheMovedHand) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = settled(suit, InventorySlot::k_weapon_1);
        state.arm.item = ArmItem::k_protector_turret;
        state.arm.items_ready = armCapacity(suit, state.arm.item);
        state.arm.charge_ns = k_arm_spinup_ns / 2;
        Vec3<ExactLength> const ext = deployableHalfExtents(armPlacedKind(state.arm.item));
        for (Vec3<double> const& dir : k_aim_dirs) {
            WeaponAim const aim = along(state, dir);
            detail::HeadingBasis const h = detail::headingBasis(dir);
            Vec3<double> const up_w{0.0, 0.0, 1.0};
            for (BodyMotion const& m : k_motions) {
                std::optional<WeaponBoxPose> const box = heldPlaceablePose(state, aim, k_now, m);
                ASSERT_TRUE(box.has_value());
                Vec3<Length> const hand = armPose(state, aim, k_now, {}, m).joint[3];
                Vec3<Length> const s = hand - eyePoint(state);
                double const e = std::atan2(dot(up_w, s).numerical_value_in(mm),
                                            dot(h.horizontal, s).numerical_value_in(mm));
                Vec3<double> const fwd = h.horizontal * std::cos(e) + up_w * std::sin(e);
                Vec3<double> const up = h.horizontal * -std::sin(e) + up_w * std::cos(e);
                SCOPED_TRACE(::testing::Message() << suit::name(suit));
                expectDirNear(fwd, box->forward, k_axis_tol);
                expectDirNear(up, box->up, k_axis_tol);
                expectDirNear(h.right, box->right, k_axis_tol);
                expectVecNear(hand + fwd * Length{ext.y} - up * Length{ext.z}, box->center,
                              k_point_tol);
                std::optional<DeployableState> const d = heldDeployableState(state, aim, k_now, m);
                EXPECT_TRUE(d.has_value());
            }
        }
    }
}

TEST(MotionRelationsTest, TheHeldThrowableIsTheMovedHand) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = settled(suit, InventorySlot::k_weapon_1);
        state.arm.charge_ns = k_arm_spinup_ns / 2;
        for (Vec3<double> const& dir : k_aim_dirs) {
            WeaponAim const aim = along(state, dir);
            for (BodyMotion const& m : k_motions) {
                std::optional<Vec3<Length>> const c = heldThrowableCenter(state, aim, k_now, m);
                ASSERT_TRUE(c.has_value());
                expectVecEq(armPose(state, aim, k_now, {}, m).joint[3], *c);
            }
        }
    }
}

// The left hand's steadying palm stays on the gun's world-referenced steadying edge line and
// within the steady reach of the posed left shoulder; the laser wrist target is measured from the
// posed left shoulder (PLAN-body-motion, developer decision D15 2).
TEST(MotionRelationsTest, TheSteadyPalmStaysOnItsEdgeAndTheLaserWristFollowsThePosedShoulder) {
    int steady = 0;
    int laser = 0;
    for (suit::SuitType const suit : k_suits) {
        auto const& p = suitGeometry(suit).body_proportions;
        Length const upper = MilliMeterF64{p.upper_arm_length};
        Length const fore = MilliMeterF64{p.forearm_length};
        Length const outer = upper + fore;
        for (InventorySlot const current : k_numbered) {
            for (bool const laser_on : {false, true}) {
                PlayerState state = settled(suit, current);
                if (!occupied(state, current) || classOf(state, current) == Category::k_large) {
                    continue;
                }
                state.look.laser_on = laser_on;
                for (Vec3<double> const& dir : k_aim_dirs) {
                    WeaponAim const aim = along(state, dir);
                    HumanArmPose const rest = humanArmPoses(state, aim, k_now).left;
                    for (BodyMotion const& m : k_motions) {
                        HumanArmPose const moved = humanArmPoses(state, aim, k_now, m).left;
                        Vec3<Length> const posed_shoulder =
                            torsoSkeletonPose(state, dir, m)
                                .bones[toUnderlying(Bone::k_left_upper_arm)]
                                .origin;
                        SCOPED_TRACE(::testing::Message() << suit::name(suit) << " slot "
                                                          << idx(current) << " laser " << laser_on);
                        expectVecNear(posed_shoulder, moved.shoulder, k_point_tol);
                        if (rest.hold == HandHold::k_laser) {
                            ++laser;
                            EXPECT_EQ(moved.hold, HandHold::k_laser);
                            expectVecNear(posed_shoulder + dir * (outer * k_laser_reach_fraction),
                                          moved.wrist, k_point_tol);
                        } else if (rest.hold == HandHold::k_steady &&
                                   moved.hold == HandHold::k_steady) {
                            ++steady;
                            EXPECT_LE(magnitude(moved.wrist - moved.shoulder),
                                      outer * k_steady_reach_fraction + k_point_tol);
                            Vec3<double> const along_gun =
                                firingWeaponPose(state, aim, current).forward;
                            Vec3<Length> const shift =
                                palmCenter(suit, moved) - palmCenter(suit, rest);
                            expectVecNear(along_gun * dot(shift, along_gun), shift, k_point_tol);
                        }
                    }
                }
            }
        }
    }
    EXPECT_GT(steady, 0);
    EXPECT_GT(laser, 0);
}

void expectSameArm(HumanArmPose const& a, HumanArmPose const& b) {
    expectVecEq(a.shoulder, b.shoulder);
    expectVecEq(a.elbow, b.elbow);
    expectVecEq(a.wrist, b.wrist);
    expectDirEq(a.hand_forward, b.hand_forward);
    expectDirEq(a.hand_up, b.hand_up);
    EXPECT_EQ(a.hold, b.hold);
    EXPECT_EQ(a.grip, b.grip);
}

// Criterion 4, "nothing else": head_pitch leaves the gun boxes, the carrier arms, the utility arm
// and the human arms bit for bit.
TEST(MotionRelationsTest, HeadPitchMovesNoGunNoArm) {
    for (suit::SuitType const suit : k_suits) {
        for (InventorySlot const current : {InventorySlot::k_melee, InventorySlot::k_weapon_1}) {
            PlayerState const state = settled(suit, current);
            for (Vec3<double> const& dir : k_aim_dirs) {
                WeaponAim const aim = along(state, dir);
                for (double const pitch : {k_angle, -k_angle}) {
                    BodyMotion const m{.head_pitch = pitch};
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " pitch " << pitch);
                    auto const b0 = weaponBoxPoses(state, aim, k_now);
                    auto const b1 = weaponBoxPoses(state, aim, k_now, m);
                    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
                        ASSERT_EQ(b0[i].has_value(), b1[i].has_value());
                        if (b0[i].has_value()) expectBoxEq(*b0[i], *b1[i]);
                    }
                    CarrierArmPoses const c0 = carrierArmPoses(state, aim, k_now);
                    CarrierArmPoses const c1 = carrierArmPoses(state, aim, k_now, m);
                    ASSERT_EQ(c0.count, c1.count);
                    for (std::size_t a = 0; a < c0.count; ++a) {
                        for (std::size_t j = 0; j < c0.arms[a].joint.size(); ++j) {
                            expectVecEq(c0.arms[a].joint[j], c1.arms[a].joint[j]);
                        }
                    }
                    ArmPose const u0 = armPose(state, aim, k_now, {});
                    ArmPose const u1 = armPose(state, aim, k_now, {}, m);
                    for (std::size_t j = 0; j < u0.joint.size(); ++j) {
                        expectVecEq(u0.joint[j], u1.joint[j]);
                    }
                    HumanArmPoses const h0 = humanArmPoses(state, aim, k_now);
                    HumanArmPoses const h1 = humanArmPoses(state, aim, k_now, m);
                    expectSameArm(h0.left, h1.left);
                    expectSameArm(h0.right, h1.right);
                }
            }
        }
    }
}

void expectGripperNear(RigidMap const& c, GripperPose const& rest, GripperPose const& moved) {
    expectVecNear(c.point(rest.hub_center), moved.hub_center, k_point_tol);
    ASSERT_EQ(rest.count, moved.count);
    for (std::size_t i = 0; i < rest.count; ++i)
        expectBoxNear(c.box(rest.parts[i]), moved.parts[i]);
}

// D1: a gripper with no hold axis on a chest-riding arm rides on the chest: the idle utility
// gripper, folded pair members' grippers, the large arm's without a large weapon.
TEST(MotionRelationsTest, AGripperWithoutAHoldAxisOnAChestRidingArmRidesOnTheChest) {
    int carriers = 0;
    for (suit::SuitType const suit : k_suits) {
        for (InventorySlot const current : k_numbered) {
            PlayerState const state = settled(suit, current);
            if (!occupied(state, current)) continue;
            bool const has_large = carrierSlot(state, Category::k_large).has_value();
            for (Vec3<double> const& dir : k_aim_dirs) {
                WeaponAim const aim = along(state, dir);
                GripperPose const u0 = utilityGripperPose(state, aim, k_now, {});
                CarrierArmPoses const arms = carrierArmPoses(state, aim, k_now);
                CarrierGripperPoses const g0 = carrierGripperPoses(state, aim, k_now);
                for (BodyMotion const& m : k_motions) {
                    RigidMap const c = chestMap(state, dir, m);
                    SCOPED_TRACE(::testing::Message() << suit::name(suit));
                    expectGripperNear(c, u0, utilityGripperPose(state, aim, k_now, {}, m));
                    CarrierGripperPoses const g1 = carrierGripperPoses(state, aim, k_now, m);
                    ASSERT_EQ(g0.count, arms.count);
                    ASSERT_EQ(g1.count, arms.count);
                    for (std::size_t a = 0; a < arms.count; ++a) {
                        CarrierArmPose const& arm = arms.arms[a];
                        bool const pair_folded = arm.carrier != Category::k_large && !arm.holding;
                        bool const large_idle = arm.carrier == Category::k_large && !has_large;
                        if (!pair_folded && !large_idle) continue;
                        ++carriers;
                        SCOPED_TRACE(::testing::Message() << "arm " << a);
                        expectGripperNear(c, g0.grippers[a], g1.grippers[a]);
                    }
                }
            }
        }
    }
    EXPECT_GT(carriers, 0);
}

// --- smoke ---

constexpr std::uint64_t k_agent = 7;

// Per suit: one agent with its default loadout on the flat test map switches from the blade to its
// first gun and then throws a grenade, stepped by stepWorld as the app steps it. At every tick the
// poses are taken with the zero motion and with a fixed non-zero one: the settled held gun box is
// the same in both, and every box and joint is finite (every box orthonormal) in both.
TEST(MovableRigSmokeTest, ASwitchAndAThrowPoseFinitelyUnderAnyMotionAndTheHeldGunStays) {
    GameMap const map = flatFloor();
    BodyMotion const motion{
        .root_pitch = 0.2, .root_roll = -0.15, .torso_pitch = 0.25, .head_pitch = 0.1};
    std::int64_t const spinup_ticks =
        (k_arm_spinup_ns.numerical_value_in(ns) + k_physics_tick_ns - 1) / k_physics_tick_ns;
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(::testing::Message() << suit::name(suit));
        PlayerState agent = settled(suit, InventorySlot::k_melee);
        agent.agent_id = k_agent;
        agent.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
        agent.body.prev_position = agent.body.position;
        agent.vitals.energy = suit::describe(suit).energy;
        agent.vitals.armor = suit::describe(suit).armor;
        ASSERT_TRUE(occupied(agent, InventorySlot::k_weapon_1));
        WorldState world;
        world.agents.push_back(agent);

        PlayerInputState in;
        in.controls.view_yaw = yawToQuantum(35.0 * k_deg);
        in.controls.view_pitch = pitchToQuantum(10.0 * k_deg);
        in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
        bool switched = false;
        bool thrown = false;
        std::int64_t throw_start = -1;
        int settled_held = 0;
        for (std::int64_t t = 0; t < 600 && !thrown; ++t) {
            in.controls.tick = world.tick + k_physics_tick_ns * ns;
            in.intents.throw_held = throw_start >= 0 && t - throw_start < spinup_ticks + 5;
            WorldInput wi;
            wi.agent_inputs.push_back(AgentInput(in));
            WorldStepEvents events;
            world = stepWorld(world, wi, map, nullptr, &events);
            in.intents.select_slot.reset();
            PlayerState const* author = nullptr;
            for (PlayerState const& a : world.agents) {
                if (a.agent_id == k_agent) author = &a;
            }
            ASSERT_NE(author, nullptr);
            for (AgentActionRecord const& r : events.actions) {
                if (r.agent_id == k_agent && r.action.kind == ActionKind::k_arm_throw) {
                    thrown = true;
                }
            }
            bool const settled_now = author->slots.current == idx(InventorySlot::k_weapon_1) &&
                                     slotSwitchProgress(*author, world.tick) >= 1.0;
            if (settled_now && !switched) {
                switched = true;
                throw_start = t + 1;
            }

            WeaponAim const aim = weaponAimOf(*author);
            for (BodyMotion const& m : {BodyMotion{}, motion}) {
                SCOPED_TRACE(::testing::Message()
                             << "tick " << t << " moved " << (m != BodyMotion{}));
                for (auto const& box : weaponBoxPoses(*author, aim, world.tick, m)) {
                    if (box.has_value()) expectFiniteOrthonormal(*box);
                }
                CarrierArmPoses const carriers = carrierArmPoses(*author, aim, world.tick, m);
                for (std::size_t a = 0; a < carriers.count; ++a) {
                    for (std::size_t j = 0; j <= carriers.arms[a].segment_count; ++j) {
                        EXPECT_TRUE(finite(carriers.arms[a].joint[j]));
                    }
                }
                ArmPose const arm = armPose(*author, aim, world.tick, world.flags, m);
                for (std::size_t j = 0; j <= arm.segment_count; ++j) {
                    EXPECT_TRUE(finite(arm.joint[j]));
                }
                HumanArmPoses const arms = humanArmPoses(*author, aim, world.tick, m);
                for (HumanArmPose const* h : {&arms.left, &arms.right}) {
                    EXPECT_TRUE(finite(h->shoulder));
                    EXPECT_TRUE(finite(h->elbow));
                    EXPECT_TRUE(finite(h->wrist));
                }
                BodyPartPoses const body = posedBodyPartPoses(*author, aim, world.tick, m);
                for (std::size_t i = 0; i < body.count; ++i) {
                    EXPECT_TRUE(finite(body.parts[i].a));
                    EXPECT_TRUE(finite(body.parts[i].b));
                    if (body.parts[i].shape == BodyPartShape::k_box) {
                        expectFiniteOrthonormal(body.parts[i].box);
                    }
                }
                SkeletonPose const skeleton = posedSkeleton(*author, aim, world.tick, m);
                for (BoneFrame const& b : skeleton.bones) EXPECT_TRUE(finite(b.origin));
            }
            if (settled_now) {
                ++settled_held;
                auto const rest = weaponBoxPoses(*author, aim, world.tick);
                auto const moved = weaponBoxPoses(*author, aim, world.tick, motion);
                std::size_t const cur = author->slots.current;
                ASSERT_TRUE(rest[cur].has_value() && moved[cur].has_value());
                WeaponBoxPose const held = heldWeaponPose(*author, aim);
                expectBoxEq(held, *rest[cur]);
                expectBoxEq(held, *moved[cur]);
            }
        }
        EXPECT_TRUE(switched);
        EXPECT_TRUE(thrown);
        EXPECT_GT(settled_held, 0);
    }
}

}  // namespace
}  // namespace unbound
