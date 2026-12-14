/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// gripper_pose.hpp: gripperCurl's signs and bounds, gripperPose's documented
// construction (hub, count, orthonormal boxes, hinges, cradle axes, closing order, rigid motion),
// utilityGripperPose's grip table and axis rule, largeGripperPose's grips and axis rule,
// and a stepWorld smoke per suit (grenade throw, then a weapon switch).

#include "src/unbound/animation/gripper_pose.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/flag_pose.hpp"
#include "src/unbound/animation/large_arm_pose.hpp"
#include "src/unbound/animation/rail_arm.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/magazine.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/gripper.hpp"
#include "unbound/modelling/suit/rail_claw.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using Category = weapon::WeaponCategoryType;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<GripperGrip, 3> k_grips = {GripperGrip::k_open, GripperGrip::k_cradle,
                                                GripperGrip::k_closed};
constexpr double k_tol_mm = 1e-6;

double lengthMm(Length v) { return v.numerical_value_in(mm); }
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

void expectOrthonormal(WeaponBoxPose const& b) {
    EXPECT_NEAR(magnitude(b.forward), 1.0, 1e-9);
    EXPECT_NEAR(magnitude(b.right), 1.0, 1e-9);
    EXPECT_NEAR(magnitude(b.up), 1.0, 1e-9);
    EXPECT_NEAR(dot(b.forward, b.right), 0.0, 1e-9);
    EXPECT_NEAR(dot(b.forward, b.up), 0.0, 1e-9);
    EXPECT_NEAR(dot(b.right, b.up), 0.0, 1e-9);
    EXPECT_NEAR(magnitude(b.up - cross(b.right, b.forward)), 0.0, 1e-9);
}

void expectEveryBoxOrthonormal(GripperPose const& g) {
    for (std::size_t i = 0; i < g.count; ++i) {
        SCOPED_TRACE("part " + std::to_string(i));
        expectOrthonormal(g.parts[i]);
    }
}

// Distance of `p` from the line through `origin` along unit `dir`.
double distanceToLineMm(Vec3<Length> const& p, Vec3<Length> const& origin,
                        Vec3<double> const& dir) {
    Vec3<Length> const w = p - origin;
    return lengthMm(magnitude(w - dir * dot(w, dir)));
}

Vec3<Length> tipOf(WeaponBoxPose const& b) { return b.center + b.forward * b.half_extents.z; }
Vec3<Length> rootOf(WeaponBoxPose const& b) { return b.center - b.forward * b.half_extents.z; }

struct Frame {
    Vec3<Length> grasp;
    Vec3<double> forward;
    Vec3<double> up;
};

Frame axisAligned() {
    return Frame{Vec3<Length>{0 * mm, 0 * mm, 0 * mm}, Vec3<double>{1.0, 0.0, 0.0},
                 Vec3<double>{0.0, 0.0, 1.0}};
}

Frame rotatedAndTranslated() {
    Vec3<double> const f = normalized(Vec3<double>{1.0, 2.0, 0.5});
    Vec3<double> const seed{0.3, -0.2, 1.0};
    Vec3<double> const u = normalized(seed - f * dot(seed, f));
    return Frame{Vec3<Length>{123.0 * mm, -456.0 * mm, 789.0 * mm}, f, u};
}

// `p` in `frame`'s local coordinates (right, forward, up), mm, relative to the grasp.
Vec3<double> localMm(Frame const& frame, Vec3<Length> const& p) {
    Vec3<double> const right = cross(frame.forward, frame.up);
    Vec3<Length> const w = p - frame.grasp;
    return Vec3<double>{lengthMm(dot(w, right)), lengthMm(dot(w, frame.forward)),
                        lengthMm(dot(w, frame.up))};
}

Vec3<double> localDir(Frame const& frame, Vec3<double> const& d) {
    Vec3<double> const right = cross(frame.forward, frame.up);
    return Vec3<double>{dot(d, right), dot(d, frame.forward), dot(d, frame.up)};
}

std::array<GripperGeometry, 2> const k_geometries = {handGripper(35 * mm), handGripper(20 * mm)};

// --- gripperCurl ---

TEST(GripperCurlTest, SignsAndBoundsPerGrip) {
    for (GripperKind const kind : {GripperKind::k_hand}) {
        GripperCurl const cradle = gripperCurl(kind, GripperGrip::k_cradle);
        EXPECT_EQ(cradle.proximal, 0.0);
        EXPECT_EQ(cradle.distal, 0.0);
        EXPECT_LT(gripperCurl(kind, GripperGrip::k_open).proximal, 0.0);
        EXPECT_GT(gripperCurl(kind, GripperGrip::k_closed).proximal, 0.0);
        for (GripperGrip const grip : k_grips) {
            GripperCurl const c = gripperCurl(kind, grip);
            EXPECT_GE(c.distal, 0.0);
            EXPECT_LT(std::abs(c.proximal), std::numbers::pi / 2);
            EXPECT_LT(std::abs(c.distal), std::numbers::pi / 2);
        }
    }
}

// --- gripperPose ---

TEST(GripperPoseTest, HubCountGripAndOrthonormalBoxesOnBothFrames) {
    for (Frame const& frame : {axisAligned(), rotatedAndTranslated()}) {
        for (GripperGeometry const& g : k_geometries) {
            for (GripperGrip const grip : k_grips) {
                GripperPose const p = gripperPose(g, frame.grasp, frame.forward, frame.up, grip);
                EXPECT_EQ(p.count, std::size_t{g.digit_count} * g.segment_count);
                EXPECT_EQ(p.grip, grip);
                EXPECT_QUANTITY_NEAR(p.hub_radius, MilliMeterF64{g.hub_radius}, 1e-9 * mm);
                Vec3<Length> const hub =
                    frame.grasp - frame.forward * MilliMeterF64{g.grasp_offset};
                EXPECT_LT(lengthMm(magnitude(p.hub_center - hub)), k_tol_mm);
                expectEveryBoxOrthonormal(p);
                for (std::size_t i = 0; i < p.count; ++i) {
                    // Every box keeps the gripper's right and the documented half extents.
                    EXPECT_NEAR(dot(p.parts[i].right, cross(frame.forward, frame.up)), 1.0, 1e-9);
                    EXPECT_QUANTITY_NEAR(p.parts[i].half_extents.x, MilliMeterF64{g.half_width},
                                         1e-9 * mm);
                    EXPECT_QUANTITY_NEAR(p.parts[i].half_extents.y, MilliMeterF64{g.half_thickness},
                                         1e-9 * mm);
                    EXPECT_NEAR(2.0 * lengthMm(p.parts[i].half_extents.z), mmOf(g.segment_length),
                                1e-9);
                }
            }
        }
    }
}

TEST(GripperPoseTest, EachDigitStartsAtItsKnuckleAndTwoSegmentDigitsMeetAtTheHinge) {
    for (Frame const& frame : {axisAligned(), rotatedAndTranslated()}) {
        Vec3<double> const right = cross(frame.forward, frame.up);
        for (GripperGeometry const& g : k_geometries) {
            for (GripperGrip const grip : k_grips) {
                GripperPose const p = gripperPose(g, frame.grasp, frame.forward, frame.up, grip);
                for (std::size_t d = 0; d < g.digit_count; ++d) {
                    FrameOffsetMm const& k = g.knuckle[d];
                    Vec3<Length> const knuckle = p.hub_center + right * MilliMeterF64{k.right} +
                                                 frame.forward * MilliMeterF64{k.forward} +
                                                 frame.up * MilliMeterF64{k.up};
                    WeaponBoxPose const& first = p.parts[d * g.segment_count];
                    EXPECT_LT(lengthMm(magnitude(rootOf(first) - knuckle)), k_tol_mm) << d;
                    if (g.segment_count == 2) {
                        WeaponBoxPose const& second = p.parts[d * g.segment_count + 1];
                        EXPECT_LT(lengthMm(magnitude(tipOf(first) - rootOf(second))), k_tol_mm)
                            << d;
                    }
                }
            }
        }
    }
}

TEST(GripperPoseTest, CradleBoxesHaveTheGrippersAxes) {
    for (Frame const& frame : {axisAligned(), rotatedAndTranslated()}) {
        for (GripperGeometry const& g : k_geometries) {
            GripperPose const p =
                gripperPose(g, frame.grasp, frame.forward, frame.up, GripperGrip::k_cradle);
            for (std::size_t i = 0; i < p.count; ++i) {
                EXPECT_LT(magnitude(p.parts[i].forward - frame.forward), 1e-12) << i;
                EXPECT_LT(magnitude(p.parts[i].up - frame.up), 1e-12) << i;
                EXPECT_LT(magnitude(p.parts[i].right - cross(frame.forward, frame.up)), 1e-12) << i;
            }
        }
    }
}

TEST(GripperPoseTest, DigitTipsCloseOnTheAxisFromOpenThroughCradleToClosed) {
    for (Frame const& frame : {axisAligned(), rotatedAndTranslated()}) {
        for (GripperGeometry const& g : k_geometries) {
            auto const tip_distance = [&](GripperGrip grip, std::size_t d) {
                GripperPose const p = gripperPose(g, frame.grasp, frame.forward, frame.up, grip);
                WeaponBoxPose const& last = p.parts[d * g.segment_count + g.segment_count - 1];
                return distanceToLineMm(tipOf(last), p.hub_center, frame.forward);
            };
            for (std::size_t d = 0; d < g.digit_count; ++d) {
                EXPECT_LT(tip_distance(GripperGrip::k_closed, d),
                          tip_distance(GripperGrip::k_cradle, d))
                    << d;
                EXPECT_LT(tip_distance(GripperGrip::k_cradle, d),
                          tip_distance(GripperGrip::k_open, d))
                    << d;
            }
        }
    }
}

TEST(GripperPoseTest, MovesRigidlyWithGraspForwardAndUp) {
    Frame const a = axisAligned();
    Frame const b = rotatedAndTranslated();
    for (GripperGeometry const& g : k_geometries) {
        for (GripperGrip const grip : k_grips) {
            GripperPose const pa = gripperPose(g, a.grasp, a.forward, a.up, grip);
            GripperPose const pb = gripperPose(g, b.grasp, b.forward, b.up, grip);
            ASSERT_EQ(pa.count, pb.count);
            EXPECT_LT(magnitude(localMm(a, pa.hub_center) - localMm(b, pb.hub_center)), 1e-6);
            for (std::size_t i = 0; i < pa.count; ++i) {
                EXPECT_LT(
                    magnitude(localMm(a, pa.parts[i].center) - localMm(b, pb.parts[i].center)),
                    1e-6)
                    << i;
                EXPECT_LT(
                    magnitude(localDir(a, pa.parts[i].forward) - localDir(b, pb.parts[i].forward)),
                    1e-9)
                    << i;
                EXPECT_LT(magnitude(localDir(a, pa.parts[i].up) - localDir(b, pb.parts[i].up)),
                          1e-9)
                    << i;
            }
        }
    }
}

// --- gripperAxes fallback (detail, documented) ---

TEST(GripperAxesTest, AnAxisAlongTheSegmentFallsBackToFiniteOrthonormalAxes) {
    Vec3<Length> const from{0 * mm, 0 * mm, 0 * mm};
    for (Vec3<double> const dir :
         {Vec3<double>{1.0, 0.0, 0.0}, Vec3<double>{0.0, 0.0, 1.0}, Vec3<double>{0.0, 0.0, -1.0}}) {
        Vec3<Length> const grasp = from + dir * (300.0 * mm);
        detail::GripperAxes const axes =
            detail::gripperAxes(from, grasp, dir, Vec3<double>{0.0, 1.0, 0.0});
        EXPECT_TRUE(std::isfinite(axes.up.x) && std::isfinite(axes.up.y) &&
                    std::isfinite(axes.up.z));
        EXPECT_NEAR(magnitude(axes.forward), 1.0, 1e-9);
        EXPECT_NEAR(magnitude(axes.up), 1.0, 1e-9);
        EXPECT_NEAR(dot(axes.forward, axes.up), 0.0, 1e-9);
        EXPECT_LT(magnitude(axes.forward - dir), 1e-9);
    }
}

// --- utilityGripperPose ---

PlayerState stateOf(suit::SuitType suit) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.spawn.agent_id = 4;
    state.live.body.position = Vec3Point<ExactLength>{500 * mm, -250 * mm, 0 * mm};
    return state;
}

WeaponAim aimOf(PlayerState const& state, Vec3<double> const& dir) {
    return WeaponAim{dir, eyePoint(state) + dir * k_view_aim_distance_mm};
}

NanosecondI64 const k_reload = weapon::describe(weapon::k_default_arm_throw).cooldown;

// The documented hold axis of the grip table's first four rows, or nullopt.
std::optional<Vec3<double>> documentedUtilityAxis(PlayerState const& state, WeaponAim const& aim,
                                                  std::span<FlagState const> flags) {
    for (FlagState const& f : flags) {
        if (f.live.phase == FlagPhase::k_carried && f.live.holder == state.spawn.agent_id &&
            state.live.arm.item == ArmItem::k_flag) {
            FlagPose const pole = heldFlagPose(state, f, FlagPresentation{}, aim.frame, k_now);
            return normalized(pole.pole_top - pole.pole_bottom);
        }
    }
    if (std::optional<WeaponBoxPose> const b = heldPlaceablePose(state, aim, k_now)) {
        return b->right;
    }
    return std::nullopt;
}

// Hub on the arm's last segment, grasp_offset short of the effector; with an axis the gripper's
// right is the axis made orthogonal to forward.
void expectOnArmWithAxis(GripperPose const& g, Vec3<Length> const& before, Vec3<Length> const& end,
                         GripperGeometry const& geometry, std::optional<Vec3<double>> const& axis) {
    Vec3<double> const forward = normalized(end - before);
    EXPECT_LT(distanceToLineMm(g.hub_center, end, forward), k_tol_mm);
    EXPECT_NEAR(lengthMm(dot(end - g.hub_center, forward)), mmOf(geometry.grasp_offset), k_tol_mm);
    expectEveryBoxOrthonormal(g);
    if (axis.has_value()) {
        Vec3<double> const h = *axis - forward * dot(*axis, forward);
        if (magnitude(h) >= 1e-3) {
            EXPECT_NEAR(dot(g.parts[0].right, normalized(h)), 1.0, 1e-9);
        }
    }
}

TEST(UtilityGripperPoseTest, EachRowOfTheGripTableGivesItsGripOnTheArmsEffector) {
    for (suit::SuitType const suit : k_suits) {
        for (Vec3<double> const dir :
             {Vec3<double>{1.0, 0.0, 0.0}, normalized(Vec3<double>{0.0, 1.0, 0.6})}) {
            PlayerState const base = stateOf(suit);

            PlayerState grapple = base;
            grapple.live.arm.item = ArmItem::k_grapple;

            PlayerState arm_gun = base;
            arm_gun.live.arm.item = ArmItem::k_weapon;
            arm_gun.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
                weapon::WeaponType::k_railgun;

            PlayerState flag_carrier = base;
            flag_carrier.live.arm.item = ArmItem::k_flag;
            FlagState flag;
            flag.live.phase = FlagPhase::k_carried;
            flag.live.holder = base.spawn.agent_id;
            flag.live.position = base.live.body.position;

            PlayerState placing = base;
            placing.live.arm.item = ArmItem::k_protector_turret;
            placing.spawn.arm_weapon = weapon::WeaponType::k_protector;
            placing.live.arm.charge_ns = toNanos(k_arm_spinup_ns) / 2 * ns;

            PlayerState throwing = base;
            throwing.live.arm.item = ArmItem::k_grenade;
            throwing.spawn.arm_weapon = weapon::k_default_arm_throw;
            throwing.live.arm.charge_ns = toNanos(k_arm_spinup_ns) / 2 * ns;

            PlayerState returning = base;
            returning.live.arm.item = ArmItem::k_grenade;
            returning.spawn.arm_weapon = weapon::k_default_arm_throw;
            returning.live.arm.cooldown_remaining = k_reload - k_arm_throw_swing_ns;

            PlayerState idle = base;
            idle.live.arm.item = ArmItem::k_grenade;
            idle.spawn.arm_weapon = weapon::k_default_arm_throw;

            struct Case {
                char const* name;
                PlayerState state;
                bool with_flag;
                GripperGrip grip;
            };
            for (Case const& c : {Case{"arm weapon", arm_gun, false, GripperGrip::k_closed},
                                  Case{"grapple", grapple, false, GripperGrip::k_closed},
                                  Case{"flag", flag_carrier, true, GripperGrip::k_closed},
                                  Case{"placeable", placing, false, GripperGrip::k_closed},
                                  Case{"throwable", throwing, false, GripperGrip::k_cradle},
                                  Case{"return", returning, false, GripperGrip::k_open},
                                  Case{"idle", idle, false, GripperGrip::k_cradle}}) {
                SCOPED_TRACE(std::string(suit::name(suit)) + " " + c.name);
                std::span<FlagState const> const flags = c.with_flag
                                                             ? std::span<FlagState const>(&flag, 1)
                                                             : std::span<FlagState const>();
                WeaponAim const aim = aimOf(c.state, dir);
                // The documented predicates put this state on its row.
                if (std::string(c.name) == "placeable") {
                    ASSERT_TRUE(heldPlaceablePose(c.state, aim, k_now).has_value());
                } else if (std::string(c.name) == "throwable") {
                    ASSERT_FALSE(heldPlaceablePose(c.state, aim, k_now).has_value());
                    ASSERT_TRUE(heldThrowableCenter(c.state, aim, k_now).has_value());
                } else if (std::string(c.name) == "return") {
                    ASSERT_FALSE(heldThrowableCenter(c.state, aim, k_now).has_value());
                    ASSERT_EQ(armMotion(c.state).phase, ArmPhase::k_return);
                } else if (std::string(c.name) == "idle") {
                    ASSERT_FALSE(heldThrowableCenter(c.state, aim, k_now).has_value());
                    ASSERT_NE(armMotion(c.state).phase, ArmPhase::k_return);
                }
                GripperPose const g = utilityGripperPose(c.state, aim, k_now, flags);
                EXPECT_EQ(g.grip, c.grip);
                if (c.state.live.arm.item == ArmItem::k_weapon ||
                    c.state.live.arm.item == ArmItem::k_grapple) {
                    ArmPose const arm = armPose(c.state, aim, k_now, flags);
                    WeaponBoxPose const box = armWeaponBoxPose(c.state, aim, k_now);
                    EXPECT_EQ(g.count, 5u);
                    EXPECT_LT(lengthMm(magnitude(g.hub_center - arm.joint[2])), k_tol_mm);
                    for (std::size_t k = 0; k < g.count; ++k) {
                        EXPECT_NEAR(dot(g.parts[k].forward, box.forward), 1.0, 1e-12);
                        EXPECT_NEAR(dot(g.parts[k].right, box.right), 1.0, 1e-12);
                        EXPECT_NEAR(dot(g.parts[k].up, box.up), 1.0, 1e-12);
                    }
                    continue;
                }
                GripperGeometry const geometry = utilityGripper(suit);
                EXPECT_EQ(g.count, std::size_t{geometry.digit_count} * geometry.segment_count);
                ArmPose const arm = armPose(c.state, aim, k_now, flags);
                std::size_t const n = arm.segment_count;
                expectOnArmWithAxis(g, arm.joint[n - 1], arm.joint[n], geometry,
                                    documentedUtilityAxis(c.state, aim, flags));
            }
        }
    }
}

// --- largeGripperPose ---

PlayerState loadoutState(suit::SuitType suit, InventorySlot current) {
    PlayerState state = stateOf(suit);
    state.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    state.live.slots.current = static_cast<std::uint8_t>(current);
    return state;
}

std::optional<WeaponBoxPose> carriedBox(PlayerState const& state, WeaponAim const& aim,
                                        Category carrier) {
    auto const boxes = weaponBoxPoses(state, aim, k_now);
    for (auto s = static_cast<std::size_t>(InventorySlot::k_weapon_1);
         s <= static_cast<std::size_t>(InventorySlot::k_weapon_4); ++s) {
        if (carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons,
                         static_cast<InventorySlot>(s)) == carrier) {
            return boxes[s];
        }
    }
    return std::nullopt;
}

// True when `carrier` is the large carrier and its slot holds a weapon (the arm ends in the rail
// claws, largeGripperPose's detail).
bool clampsARail(PlayerState const& state, Category carrier) {
    if (carrier != Category::k_large) return false;
    for (auto s = static_cast<std::size_t>(InventorySlot::k_weapon_1);
         s <= static_cast<std::size_t>(InventorySlot::k_weapon_4); ++s) {
        if (carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons,
                         static_cast<InventorySlot>(s)) == carrier) {
            return state.spawn.loadout.weapons[s] != weapon::WeaponType::k_none;
        }
    }
    return false;
}

void expectDocumentedCarrierGrippers(PlayerState const& state, WeaponAim const& aim) {
    std::optional<LargeArmPose> const arm = largeArmPose(state, aim, k_now);
    std::optional<GripperPose> const gripper = largeGripperPose(state, aim, k_now);
    ASSERT_EQ(gripper.has_value(), arm.has_value());
    if (!arm.has_value()) return;
    GripperPose const& g = *gripper;
    // The overload on the solved arm gives the same gripper.
    GripperPose const shared = largeGripperPose(*arm, state, aim, k_now);
    EXPECT_EQ(shared.count, g.count);
    EXPECT_EQ(shared.grip, g.grip);
    EXPECT_LT(lengthMm(magnitude(shared.hub_center - g.hub_center)), k_tol_mm);
    for (std::size_t k = 0; k < g.count && k < shared.count; ++k) {
        EXPECT_LT(lengthMm(magnitude(shared.parts[k].center - g.parts[k].center)), k_tol_mm);
    }
    if (clampsARail(state, Category::k_large)) {
        std::optional<WeaponBoxPose> const box = carriedBox(state, aim, Category::k_large);
        ASSERT_TRUE(box.has_value());
        GripperPose const claws =
            railClawPose(railClaw(k_utility_arm_segment_radius, k_weapon_rail_half_section),
                         arm->joint[2], *box);
        EXPECT_EQ(g.count, 5u);
        EXPECT_EQ(g.grip, GripperGrip::k_closed);
        EXPECT_LT(lengthMm(magnitude(g.hub_center - arm->joint[2])), k_tol_mm);
        for (std::size_t k = 0; k < claws.count; ++k) {
            EXPECT_LT(lengthMm(magnitude(g.parts[k].center - claws.parts[k].center)), k_tol_mm);
        }
        expectEveryBoxOrthonormal(g);
        return;
    }
    GripperGeometry const geometry = largeCarrierGripper(state.spawn.suit_type);
    EXPECT_EQ(g.count, std::size_t{geometry.digit_count} * geometry.segment_count);
    EXPECT_EQ(g.grip, GripperGrip::k_cradle);
    expectOnArmWithAxis(g, arm->joint[1], arm->joint[2], geometry, std::nullopt);
}

TEST(LargeGripperPoseTest, TheLargeArmsGripperHasTheTablesGripAndAxis) {
    for (suit::SuitType const suit : k_suits) {
        std::int64_t const duration = toNanos(suit::describe(suit).slot_switch_duration);
        for (InventorySlot const slot :
             {InventorySlot::k_melee, InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
              InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
            for (double const t : {0.25, 1.0}) {
                SCOPED_TRACE(std::string(suit::name(suit)) + " slot " +
                             std::to_string(static_cast<int>(slot)) + " t " + std::to_string(t));
                PlayerState state = loadoutState(suit, slot);
                AgentPresentation presentation;
                presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_melee);
                state.live.slots.switched_at =
                    k_now - static_cast<std::int64_t>(static_cast<double>(duration) * t) * ns;
                expectDocumentedCarrierGrippers(state, aimOf(state, Vec3<double>{1.0, 0.0, 0.0}));
            }
        }
        // An empty large carrier: the cradled hand.
        PlayerState bare = stateOf(suit);
        bare.spawn.loadout.weapons.fill(weapon::WeaponType::k_none);
        bare.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
            weapon::WeaponType::k_sword;
        bare.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
        expectDocumentedCarrierGrippers(bare, aimOf(bare, Vec3<double>{0.0, 1.0, 0.0}));
    }
}

// --- railClawAnchor, railClawPose, the large arm's claws ---

std::vector<weapon::WeaponType> largeWeapons() {
    std::vector<weapon::WeaponType> out;
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (weapon::describe(w).category == weapon::WeaponCategoryType::k_large) out.push_back(w);
    }
    return out;
}

// A posed box with the envelope's half extents for `w` on `frame`'s axes.
WeaponBoxPose boxOn(Frame const& frame, weapon::WeaponType w) {
    return WeaponBoxPose{frame.grasp, frame.forward, cross(frame.forward, frame.up), frame.up,
                         weaponFrameVec(weaponBoxHalfExtents(w))};
}

// `p` relative to `box.center` along (right, up, forward), mm.
Vec3<double> inBoxMm(WeaponBoxPose const& box, Vec3<Length> const& p) {
    Vec3<Length> const w = p - box.center;
    return Vec3<double>{lengthMm(dot(w, box.right)), lengthMm(dot(w, box.up)),
                        lengthMm(dot(w, box.forward))};
}

WeaponBoxPose railOn(WeaponBoxPose const& box, weapon::WeaponType w) {
    WeaponPartPoses const parts =
        weaponPartPoses(box, w, 0.0, 0.0, 0.0, weapon::WeaponCategoryType::k_large);
    return parts.parts[parts.count - 1].pose;
}

RailClawGeometry theClaws() {
    return railClaw(k_utility_arm_segment_radius, k_weapon_rail_half_section);
}

// railClawAnchor moves rigidly with `box`: its coordinates in the box's frame do not change.
TEST(RailClawAnchorTest, MovesRigidlyWithTheBox) {
    ASSERT_FALSE(largeWeapons().empty());
    for (weapon::WeaponType const w : largeWeapons()) {
        SCOPED_TRACE(std::string(weapon::name(w)));
        WeaponBoxPose const a = boxOn(axisAligned(), w);
        WeaponBoxPose const b = boxOn(rotatedAndTranslated(), w);
        for (double const g : {-60.0, 0.0, 45.0}) {
            Vec3<double> const pa = inBoxMm(
                a, railClawAnchor(a, *weaponRail(w, weapon::WeaponCategoryType::k_large), g * mm));
            Vec3<double> const pb = inBoxMm(
                b, railClawAnchor(b, *weaponRail(w, weapon::WeaponCategoryType::k_large), g * mm));
            EXPECT_LT(magnitude(pa - pb), 1e-6) << g;
        }
    }
}

// The anchor lies on the rail's bottom-face centre line, `-hub_offset.up` below it, `g` along it.
TEST(RailClawAnchorTest, LiesBelowTheRailsBottomFaceOnItsCentreLine) {
    RailClawGeometry const c = theClaws();
    for (weapon::WeaponType const w : largeWeapons()) {
        SCOPED_TRACE(std::string(weapon::name(w)));
        WeaponBoxPose const box = boxOn(rotatedAndTranslated(), w);
        WeaponBoxPose const rail = railOn(box, w);
        for (double const g : {-30.0, 0.0, 30.0}) {
            Vec3<Length> const anchor =
                railClawAnchor(box, *weaponRail(w, weapon::WeaponCategoryType::k_large), g * mm);
            Vec3<Length> const rel = anchor - rail.center;
            EXPECT_NEAR(lengthMm(dot(rel, box.right)), 0.0, 1e-6);
            EXPECT_NEAR(lengthMm(dot(rel, box.forward)), g, 1e-6);
            double const bottom = -lengthMm(rail.half_extents.y);
            EXPECT_NEAR(lengthMm(dot(rel, box.up)), bottom + mmOf(c.hub_offset.up), 1e-6);
            EXPECT_LT(lengthMm(dot(rel, box.up)), bottom) << "below the rail, away from the gun";
        }
    }
}

// `g` beyond `±g_max` (g_max = railSlideLimit(rail)) clamps to the rail's ends.
TEST(RailClawAnchorTest, ClampsTheGripParameterSoTheSaddleStaysOnTheRail) {
    for (weapon::WeaponType const w : largeWeapons()) {
        SCOPED_TRACE(std::string(weapon::name(w)));
        WeaponBoxPose const box = boxOn(rotatedAndTranslated(), w);
        Length const g_max = railSlideLimit(*weaponRail(w, weapon::WeaponCategoryType::k_large));
        Vec3<Length> const front =
            railClawAnchor(box, *weaponRail(w, weapon::WeaponCategoryType::k_large), g_max);
        Vec3<Length> const rear =
            railClawAnchor(box, *weaponRail(w, weapon::WeaponCategoryType::k_large), -g_max);
        EXPECT_LT(lengthMm(magnitude(
                      railClawAnchor(box, *weaponRail(w, weapon::WeaponCategoryType::k_large),
                                     g_max + 500.0 * mm) -
                      front)),
                  1e-6);
        EXPECT_LT(lengthMm(magnitude(
                      railClawAnchor(box, *weaponRail(w, weapon::WeaponCategoryType::k_large),
                                     -g_max - 500.0 * mm) -
                      rear)),
                  1e-6);
        EXPECT_GT(lengthMm(magnitude(
                      railClawAnchor(box, *weaponRail(w, weapon::WeaponCategoryType::k_large),
                                     g_max - 10.0 * mm) -
                      front)),
                  1.0);
        EXPECT_GT(lengthMm(dot(front - rear, box.forward)), 0.0);
    }
}

TEST(RailClawPoseTest, FiveClosedPartsOnTheAnchorInTheBoxsAxes) {
    RailClawGeometry const c = theClaws();
    for (weapon::WeaponType const w : largeWeapons()) {
        SCOPED_TRACE(std::string(weapon::name(w)));
        WeaponBoxPose const box = boxOn(rotatedAndTranslated(), w);
        Vec3<Length> const anchor =
            railClawAnchor(box, *weaponRail(w, weapon::WeaponCategoryType::k_large), 20.0 * mm);
        GripperPose const p = railClawPose(c, anchor, box);
        EXPECT_EQ(p.count, 5u);
        EXPECT_EQ(p.grip, GripperGrip::k_closed);
        EXPECT_LT(lengthMm(magnitude(p.hub_center - anchor)), k_tol_mm);
        EXPECT_QUANTITY_NEAR(p.hub_radius, MilliMeterF64{c.hub_radius}, 1e-9 * mm);
        for (std::size_t i = 0; i < p.count; ++i) {
            SCOPED_TRACE("part " + std::to_string(i));
            EXPECT_NEAR(dot(p.parts[i].forward, box.forward), 1.0, 1e-12);
            EXPECT_NEAR(dot(p.parts[i].right, box.right), 1.0, 1e-12);
            EXPECT_NEAR(dot(p.parts[i].up, box.up), 1.0, 1e-12);
        }
    }
}

// The claws clamp the rail weaponPartPoses draws on the same box: the saddle's top face on the
// rail's bottom face, each jaw's inner face on a rail side plane.
TEST(RailClawPoseTest, ClampsTheRailWeaponPartPosesDraws) {
    for (weapon::WeaponType const w : largeWeapons()) {
        SCOPED_TRACE(std::string(weapon::name(w)));
        WeaponBoxPose const box = boxOn(rotatedAndTranslated(), w);
        WeaponBoxPose const rail = railOn(box, w);
        double const rail_half_right = lengthMm(rail.half_extents.x);
        double const rail_bottom = -lengthMm(rail.half_extents.y);
        for (double const g : {-40.0, 0.0, 40.0}) {
            GripperPose const p = railClawPose(
                theClaws(),
                railClawAnchor(box, *weaponRail(w, weapon::WeaponCategoryType::k_large), g * mm),
                box);
            ASSERT_EQ(p.count, 5u);
            WeaponBoxPose const& saddle = p.parts[0];
            double const saddle_top = lengthMm(dot(saddle.center - rail.center, box.up)) +
                                      lengthMm(saddle.half_extents.y);
            EXPECT_NEAR(saddle_top, rail_bottom, 1e-6);
            for (std::size_t k = 1; k < 5; ++k) {
                WeaponBoxPose const& jaw = p.parts[k];
                double const side = lengthMm(dot(jaw.center - rail.center, box.right));
                double const inner = std::abs(side) - lengthMm(jaw.half_extents.x);
                EXPECT_NEAR(inner, rail_half_right, 1e-6) << "jaw " << k;
            }
            EXPECT_GT(lengthMm(dot(p.parts[1].center - rail.center, box.right)), 0.0);
            EXPECT_LT(lengthMm(dot(p.parts[3].center - rail.center, box.right)), 0.0);
        }
    }
}

TEST(RailClawPoseTest, MovesRigidlyWithTheBox) {
    for (weapon::WeaponType const w : largeWeapons()) {
        SCOPED_TRACE(std::string(weapon::name(w)));
        WeaponBoxPose const a = boxOn(axisAligned(), w);
        WeaponBoxPose const b = boxOn(rotatedAndTranslated(), w);
        GripperPose const pa = railClawPose(
            theClaws(),
            railClawAnchor(a, *weaponRail(w, weapon::WeaponCategoryType::k_large), 15.0 * mm), a);
        GripperPose const pb = railClawPose(
            theClaws(),
            railClawAnchor(b, *weaponRail(w, weapon::WeaponCategoryType::k_large), 15.0 * mm), b);
        ASSERT_EQ(pa.count, pb.count);
        for (std::size_t i = 0; i < pa.count; ++i) {
            EXPECT_LT(magnitude(inBoxMm(a, pa.parts[i].center) - inBoxMm(b, pb.parts[i].center)),
                      1e-6)
                << i;
        }
    }
}

// The slot the large carrier documents, if any.
std::optional<std::size_t> largeCarrierSlot(PlayerState const& state) {
    for (auto s = static_cast<std::size_t>(InventorySlot::k_weapon_1);
         s <= static_cast<std::size_t>(InventorySlot::k_weapon_4); ++s) {
        if (carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons,
                         static_cast<InventorySlot>(s)) == Category::k_large) {
            return s;
        }
    }
    return std::nullopt;
}

// The large-arm gripper of `state`, and that arm's effector.
std::optional<std::pair<GripperPose, Vec3<Length>>> largeGripper(PlayerState const& state,
                                                                 WeaponAim const& aim) {
    std::optional<LargeArmPose> const arm = largeArmPose(state, aim, k_now);
    std::optional<GripperPose> const gripper = largeGripperPose(state, aim, k_now);
    if (!arm.has_value() || !gripper.has_value()) return std::nullopt;
    return std::pair{*gripper, arm->joint[2]};
}

// The heavy's large arm with a k_large weapon ends in the claws at rest, through the draw and
// settled; its hub is the arm's effector.
TEST(LargeGripperPoseTest, TheHeavysLargeArmEndsInTheClawsThroughoutTheDraw) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    std::int64_t const duration = toNanos(suit::describe(suit).slot_switch_duration);
    PlayerState base = loadoutState(suit, InventorySlot::k_melee);
    std::optional<std::size_t> const slot = largeCarrierSlot(base);
    ASSERT_TRUE(slot.has_value());
    for (weapon::WeaponType const w : largeWeapons()) {
        SCOPED_TRACE(std::string(weapon::name(w)));
        base.spawn.loadout.weapons[*slot] = w;
        ASSERT_EQ(largeCarrierSlot(base), slot);
        std::vector<PlayerState> states{base};
        for (double const t : {0.25, 0.5, 0.75, 1.0}) {
            PlayerState s = base;
            s.live.slots.current = static_cast<std::uint8_t>(*slot);
            AgentPresentation s_presentation;
            s_presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_melee);
            s.live.slots.switched_at =
                k_now - static_cast<std::int64_t>(static_cast<double>(duration) * t) * ns;
            states.push_back(s);
        }
        for (PlayerState const& s : states) {
            WeaponAim const aim = aimOf(s, Vec3<double>{1.0, 0.0, 0.0});
            auto const got = largeGripper(s, aim);
            ASSERT_TRUE(got.has_value());
            EXPECT_EQ(got->first.count, 5u);
            EXPECT_EQ(got->first.grip, GripperGrip::k_closed);
            EXPECT_LT(lengthMm(magnitude(got->first.hub_center - got->second)), k_tol_mm);
        }
    }
}

// A smaller gun on the heavy's large carrier rides a rail too, so the large arm ends in the claws.
TEST(LargeGripperPoseTest, AMediumGunOnTheLargeCarrierRidesTheClaws) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    PlayerState s = loadoutState(suit, InventorySlot::k_melee);
    s.spawn.loadout.weapons.fill(weapon::WeaponType::k_none);
    s.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_sword;
    s.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_chaingun_m;
    s.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_disc_launcher_m;
    ASSERT_EQ(carrierClass(suit, s.spawn.loadout.weapons, InventorySlot::k_weapon_4),
              Category::k_large);
    ASSERT_EQ(largeCarrierSlot(s), static_cast<std::size_t>(InventorySlot::k_weapon_4));
    for (InventorySlot const current : {InventorySlot::k_melee, InventorySlot::k_weapon_4}) {
        SCOPED_TRACE("current slot " + std::to_string(static_cast<int>(current)));
        PlayerState state = s;
        state.live.slots.current = static_cast<std::uint8_t>(current);
        WeaponAim const aim = aimOf(state, Vec3<double>{1.0, 0.0, 0.0});
        auto const got = largeGripper(state, aim);
        ASSERT_TRUE(got.has_value());
        EXPECT_EQ(got->first.count, 5u);
        EXPECT_EQ(got->first.grip, GripperGrip::k_closed);
        EXPECT_LT(lengthMm(magnitude(got->first.hub_center - got->second)), k_tol_mm);
        expectDocumentedCarrierGrippers(state, aim);
    }
}

// The claws stay on the gun they hold when the body moves: the large arm's claws (and the
// utility arm's around the grapple launcher) are railClawPose on the moved arm's effector and the
// moved gun box.
void expectClawsOn(GripperPose const& g, Vec3<Length> const& effector, WeaponBoxPose const& box) {
    GripperPose const claws = railClawPose(
        railClaw(k_utility_arm_segment_radius, k_weapon_rail_half_section), effector, box);
    EXPECT_EQ(g.count, 5u);
    EXPECT_EQ(g.grip, GripperGrip::k_closed);
    EXPECT_LT(lengthMm(magnitude(g.hub_center - effector)), k_tol_mm);
    for (std::size_t k = 0; k < claws.count && k < g.count; ++k) {
        SCOPED_TRACE("part " + std::to_string(k));
        EXPECT_LT(lengthMm(magnitude(g.parts[k].center - claws.parts[k].center)), k_tol_mm);
        EXPECT_LT(magnitude(g.parts[k].forward - claws.parts[k].forward), 1e-9);
        EXPECT_LT(magnitude(g.parts[k].right - claws.parts[k].right), 1e-9);
    }
}

BodyMotion const k_moved_body{.root_pitch = 0.12, .root_roll = -0.08, .torso_pitch = 0.05};

TEST(LargeGripperPoseTest, UnderBodyMotionTheClawsHoldTheMovedLargeCarrierGun) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    PlayerState const state = loadoutState(suit, InventorySlot::k_melee);
    std::optional<std::size_t> const slot = largeCarrierSlot(state);
    ASSERT_TRUE(slot.has_value());
    for (Vec3<double> const dir :
         {Vec3<double>{1.0, 0.0, 0.0}, normalized(Vec3<double>{0.0, 1.0, -0.5})}) {
        WeaponAim const aim = aimOf(state, dir);
        std::optional<LargeArmPose> const arm = largeArmPose(state, aim, k_now, k_moved_body);
        std::optional<GripperPose> const g = largeGripperPose(state, aim, k_now, k_moved_body);
        ASSERT_TRUE(arm.has_value());
        ASSERT_TRUE(g.has_value());
        std::optional<WeaponBoxPose> const moved =
            weaponBoxPoses(state, aim, k_now, k_moved_body)[*slot];
        std::optional<WeaponBoxPose> const rest = weaponBoxPoses(state, aim, k_now)[*slot];
        ASSERT_TRUE(moved.has_value());
        ASSERT_TRUE(rest.has_value());
        EXPECT_GT(lengthMm(magnitude(moved->center - rest->center)), 1.0) << "the motion moves it";
        expectClawsOn(*g, arm->joint[2], *moved);
    }
}

TEST(UtilityGripperPoseTest, UnderBodyMotionTheClawsHoldTheMovedGrappleLauncher) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(std::string(suit::name(suit)));
        PlayerState state = stateOf(suit);
        state.live.arm.item = ArmItem::k_grapple;
        WeaponAim const aim = aimOf(state, Vec3<double>{0.0, 1.0, 0.0});
        ArmPose const arm = armPose(state, aim, k_now, {}, k_moved_body);
        GripperPose const g = utilityGripperPose(state, aim, k_now, {}, k_moved_body);
        expectClawsOn(g, arm.joint[2], armWeaponBoxPose(state, aim, k_now, k_moved_body));
    }
}

// --- largeGripperPose on solved weapon boxes and torso ---

void expectSameVec(Vec3<Length> const& a, Vec3<Length> const& b) {
    EXPECT_QUANTITY_EQ(a.x, b.x);
    EXPECT_QUANTITY_EQ(a.y, b.y);
    EXPECT_QUANTITY_EQ(a.z, b.z);
}

void expectSameDir(Vec3<double> const& a, Vec3<double> const& b) {
    EXPECT_EQ(a.x, b.x);
    EXPECT_EQ(a.y, b.y);
    EXPECT_EQ(a.z, b.z);
}

// Bit for bit: every double field and every flag.
void expectSameGripper(GripperPose const& want, GripperPose const& got) {
    expectSameVec(want.hub_center, got.hub_center);
    EXPECT_QUANTITY_EQ(want.hub_radius, got.hub_radius);
    ASSERT_EQ(want.count, got.count);
    EXPECT_EQ(want.grip, got.grip);
    for (std::size_t k = 0; k < want.count; ++k) {
        SCOPED_TRACE("part " + std::to_string(k));
        expectSameVec(want.parts[k].center, got.parts[k].center);
        expectSameVec(want.parts[k].half_extents, got.parts[k].half_extents);
        expectSameDir(want.parts[k].forward, got.parts[k].forward);
        expectSameDir(want.parts[k].right, got.parts[k].right);
        expectSameDir(want.parts[k].up, got.parts[k].up);
    }
}

// The cradle grip the header documents on `torso`'s chest.
GripperPose documentedCradle(LargeArmPose const& arm, suit::SuitType suit,
                             SkeletonPose const& torso) {
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    detail::GripperAxes const axes =
        detail::gripperAxes(arm.joint[1], arm.joint[2], std::nullopt, chest.right, chest.up);
    return gripperPose(largeCarrierGripper(suit), arm.joint[2], axes.forward, axes.up,
                       GripperGrip::k_cradle);
}

struct SolvedCase {
    std::string name;
    PlayerState state;
    AgentPresentation presentation;
};

// A heavy with its large carrier occupied: settled on melee (the claws), mid-switch onto and off
// the large weapon; plus the heavy with an empty large carrier.
std::vector<SolvedCase> heavyLargeCases() {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    std::int64_t const half = toNanos(suit::describe(suit).slot_switch_duration) / 2;
    PlayerState const base = loadoutState(suit, InventorySlot::k_melee);
    std::optional<std::size_t> const slot = largeCarrierSlot(base);
    std::vector<SolvedCase> out;
    if (!slot.has_value()) return out;
    auto const melee = static_cast<std::uint8_t>(InventorySlot::k_melee);
    auto const large = static_cast<std::uint8_t>(*slot);
    {
        SolvedCase c{"settled melee", base, {}};
        c.presentation.previous_slot = melee;
        out.push_back(c);
    }
    {
        SolvedCase c{"settled large", base, {}};
        c.state.live.slots.current = large;
        c.presentation.previous_slot = large;
        out.push_back(c);
    }
    {
        SolvedCase c{"onto large", base, {}};
        c.state.live.slots.current = large;
        c.state.live.slots.switched_at = k_now - half * ns;
        c.presentation.previous_slot = melee;
        out.push_back(c);
    }
    {
        SolvedCase c{"off large", base, {}};
        c.state.live.slots.switched_at = k_now - half * ns;
        c.presentation.previous_slot = large;
        out.push_back(c);
    }
    {
        SolvedCase c{"empty large carrier", stateOf(suit), {}};
        c.state.spawn.loadout.weapons.fill(weapon::WeaponType::k_none);
        c.state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
            weapon::WeaponType::k_sword;
        c.state.live.slots.current = melee;
        out.push_back(c);
    }
    return out;
}

TEST(LargeGripperPoseOnSolvedTest, EqualsTheSolvingOverloadOnTheSameArguments) {
    std::vector<SolvedCase> const cases = heavyLargeCases();
    ASSERT_FALSE(cases.empty());
    for (SolvedCase const& c : cases) {
        for (BodyMotion const& motion : {BodyMotion{}, k_moved_body}) {
            SCOPED_TRACE(c.name + (motion.root_pitch != 0.0 ? " moved" : " still"));
            WeaponAim const aim = aimOf(c.state, normalized(Vec3<double>{1.0, 0.4, 0.1}));
            std::optional<LargeArmPose> const arm =
                largeArmPose(c.state, aim, k_now, motion, c.presentation);
            ASSERT_TRUE(arm.has_value());
            GripperPose const want =
                largeGripperPose(*arm, c.state, aim, k_now, motion, c.presentation);
            GripperPose const got = largeGripperPose(
                *arm, c.state, weaponBoxPoses(c.state, aim, k_now, motion, c.presentation),
                torsoSkeletonPose(c.state, aim.frame, motion));
            expectSameGripper(want, got);
        }
    }
}

// The large slot set but its box empty: the cradle on the given torso's chest, not the claws.
TEST(LargeGripperPoseOnSolvedTest, AnEmptyLargeBoxGivesTheCradleOnTheGivenTorso) {
    std::vector<SolvedCase> const cases = heavyLargeCases();
    ASSERT_FALSE(cases.empty());
    SolvedCase const& c = cases.front();
    std::optional<std::size_t> const slot = largeCarrierSlot(c.state);
    ASSERT_TRUE(slot.has_value());
    for (BodyMotion const& motion : {BodyMotion{}, k_moved_body}) {
        WeaponAim const aim = aimOf(c.state, Vec3<double>{1.0, 0.0, 0.0});
        std::optional<LargeArmPose> const arm =
            largeArmPose(c.state, aim, k_now, motion, c.presentation);
        ASSERT_TRUE(arm.has_value());
        auto boxes = weaponBoxPoses(c.state, aim, k_now, motion, c.presentation);
        ASSERT_TRUE(boxes[*slot].has_value());
        boxes[*slot].reset();
        SkeletonPose const torso = torsoSkeletonPose(c.state, aim.frame, motion);
        GripperPose const got = largeGripperPose(*arm, c.state, boxes, torso);
        EXPECT_EQ(got.grip, GripperGrip::k_cradle);
        expectSameGripper(documentedCradle(*arm, c.state.spawn.suit_type, torso), got);
    }
}

// With every box empty the cradle sits on the torso passed in, even one from another aim: the
// overload solves no torso of its own.
TEST(LargeGripperPoseOnSolvedTest, AllBoxesEmptyGiveTheCradleOnAnotherAimsTorso) {
    std::vector<SolvedCase> const cases = heavyLargeCases();
    ASSERT_FALSE(cases.empty());
    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const empty{};
    for (SolvedCase const& c : cases) {
        SCOPED_TRACE(c.name);
        WeaponAim const aim = aimOf(c.state, Vec3<double>{1.0, 0.0, 0.0});
        std::optional<LargeArmPose> const arm =
            largeArmPose(c.state, aim, k_now, k_moved_body, c.presentation);
        ASSERT_TRUE(arm.has_value());
        SkeletonPose const own = torsoSkeletonPose(c.state, aim.frame, k_moved_body);
        SkeletonPose const other =
            torsoSkeletonPose(c.state, normalized(Vec3<double>{-0.3, 1.0, 0.0}), k_moved_body);
        GripperPose const got = largeGripperPose(*arm, c.state, empty, other);
        expectSameGripper(documentedCradle(*arm, c.state.spawn.suit_type, other), got);
        // The other aim really gives another chest.
        BoneFrame const& a = own.bones[toUnderlying(Bone::k_chest)];
        BoneFrame const& b = other.bones[toUnderlying(Bone::k_chest)];
        EXPECT_GT(magnitude(a.right - b.right), 1e-6);
    }
}

// --- smoke ---

constexpr std::uint64_t k_agent = 5;

PlayerState const* agentIn(WorldState const& world) {
    for (PlayerState const& a : world.agents) {
        if (a.spawn.agent_id == k_agent) return &a;
    }
    return nullptr;
}

WorldState worldOf(suit::SuitType suit) {
    PlayerState agent;
    agent.spawn.agent_id = k_agent;
    agent.spawn.suit_type = suit;
    agent.live.vitals.energy = suit::describe(suit).energy;
    agent.live.vitals.armor = suit::describe(suit).armor;
    agent.live.body.grounded = true;
    agent.live.arm.item = ArmItem::k_grenade;
    agent.live.arm.items_ready = armCapacity(suit, ArmItem::k_grenade);
    agent.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        agent.live.slots.magazine_rounds[i] = magazineRounds(agent.spawn.loadout.weapons[i]);
    }
    agent.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
    WorldState world;
    world.agents.push_back(agent);
    return world;
}

struct SmokeCounts {
    int cradle = 0;
    int open = 0;
};

void checkTick(WorldState const& world, SmokeCounts* counts) {
    PlayerState const* agent = agentIn(world);
    ASSERT_NE(agent, nullptr);
    WeaponAim const aim = weaponAimOf(*agent);
    GripperPose const utility = utilityGripperPose(*agent, aim, world.tick, world.flags);
    GripperGeometry const hand = utilityGripper(agent->spawn.suit_type);
    EXPECT_EQ(utility.count, std::size_t{hand.digit_count} * hand.segment_count);
    expectEveryBoxOrthonormal(utility);
    if (heldThrowableCenter(*agent, aim, world.tick).has_value()) {
        EXPECT_EQ(utility.grip, GripperGrip::k_cradle);
        ++counts->cradle;
    } else if (armMotion(*agent).phase == ArmPhase::k_return) {
        EXPECT_EQ(utility.grip, GripperGrip::k_open);
        ++counts->open;
    }
    std::optional<GripperPose> const large = largeGripperPose(*agent, aim, world.tick);
    if (large.has_value()) {
        GripperGeometry const g = largeCarrierGripper(agent->spawn.suit_type);
        std::size_t const expected_count = clampsARail(*agent, Category::k_large)
                                               ? 5u
                                               : std::size_t{g.digit_count} * g.segment_count;
        EXPECT_EQ(large->count, expected_count);
        expectEveryBoxOrthonormal(*large);
    }
}

TEST(GripperSmokeTest, EverySuitThrowsAGrenadeThenSwitchesWeaponsWithDocumentedGrippers) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        WorldState world = worldOf(suit);
        std::int64_t const spinup_ticks =
            (k_arm_spinup_ns.numerical_value_in(ns) + k_physics_tick_ns - 1) / k_physics_tick_ns;
        SmokeCounts counts;
        PlayerInputState in;
        for (std::int64_t t = 0; t < spinup_ticks + 200; ++t) {
            in.controls.tick = world.tick + k_physics_tick_ns * ns;
            in.intents.throw_held = t < spinup_ticks + 5;
            WorldInput wi;
            wi.agent_inputs.push_back(AgentInput(in));
            world = stepWorld(world, wi, map, nullptr, nullptr);
            checkTick(world, &counts);
            if (HasFatalFailure()) return;
        }
        EXPECT_GT(counts.cradle, 0) << "the windup was seen";
        EXPECT_GT(counts.open, 0) << "the return was seen";

        in = PlayerInputState{};
        in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
        for (int t = 0; t < 200; ++t) {
            in.controls.tick = world.tick + k_physics_tick_ns * ns;
            WorldInput wi;
            wi.agent_inputs.push_back(AgentInput(in));
            world = stepWorld(world, wi, map, nullptr, nullptr);
            in = PlayerInputState{};
            checkTick(world, &counts);
            if (HasFatalFailure()) return;
        }
        PlayerState const* agent = agentIn(world);
        ASSERT_NE(agent, nullptr);
        EXPECT_EQ(agent->live.slots.current, static_cast<std::uint8_t>(InventorySlot::k_weapon_1));
    }
}

// Smoke, through stepWorld: a heavy with the mortar on the large carrier and
// the chaingun S in the arm slot draws the arm slot. Every tick of the draw the weapon arm is two
// segments of exact lengths ending in the closed claws on its effector, the arm-held gun's parts
// end in its rail, and the large arm keeps its claws on the hanging mortar's rail at the rest
// slide.
TEST(GripperSmokeTest, AHeavyDrawsTheArmSlotGunOnItsRailBesideTheHangingMortar) {
    GameMap const map = flatFloor();
    suit::SuitType const suit = suit::SuitType::k_heavy;
    WorldState world = worldOf(suit);
    PlayerState& start = world.agents.front();
    start.live.arm.item = ArmItem::k_weapon;
    start.live.arm.items_ready = 0;
    Loadout loadout = defaultLoadout(suit);
    ASSERT_TRUE(weaponFitsLoadout(loadout, InventorySlot::k_arm, weapon::WeaponType::k_chaingun_s));
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_chaingun_s;
    start.spawn.loadout.weapons = loadout.weapons;
    std::optional<std::size_t> mortar_slot;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        start.live.slots.magazine_rounds[i] = magazineRounds(start.spawn.loadout.weapons[i]);
        if (start.spawn.loadout.weapons[i] == weapon::WeaponType::k_mortar) mortar_slot = i;
    }
    ASSERT_TRUE(mortar_slot.has_value());
    std::array<Length, 2> const lengths = detail::weaponArmSegmentLengths(suit);
    WeaponPart const arm_rail = *weaponRail(weapon::WeaponType::k_chaingun_s, Category::k_arm);
    WeaponPart const mortar_rail = *weaponRail(weapon::WeaponType::k_mortar, Category::k_large);

    PlayerInputState in;
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_arm);
    bool drawn = false;
    int mid_draw = 0;
    for (int t = 0; t < 200 && !drawn; ++t) {
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        world = stepWorld(world, wi, map, nullptr, nullptr);
        in = PlayerInputState{};
        PlayerState const* agent = agentIn(world);
        ASSERT_NE(agent, nullptr);
        WeaponAim const aim = weaponAimOf(*agent);
        double const progress = slotSwitchProgress(*agent, world.tick);
        if (agent->live.slots.current == static_cast<std::uint8_t>(InventorySlot::k_arm) &&
            progress > 0.0 && progress < 1.0) {
            ++mid_draw;
        }
        drawn = agent->live.slots.current == static_cast<std::uint8_t>(InventorySlot::k_arm) &&
                progress >= 1.0;

        ArmPose const arm = armPose(*agent, aim, world.tick, world.flags);
        ASSERT_EQ(arm.segment_count, 2u);
        EXPECT_NEAR(lengthMm(magnitude(arm.joint[1] - arm.joint[0])) / lengthMm(lengths[0]), 1.0,
                    1e-9);
        EXPECT_NEAR(lengthMm(magnitude(arm.joint[2] - arm.joint[1])) / lengthMm(lengths[1]), 1.0,
                    1e-9);
        GripperPose const claws = utilityGripperPose(*agent, aim, world.tick, world.flags);
        EXPECT_EQ(claws.count, 5u);
        EXPECT_EQ(claws.grip, GripperGrip::k_closed);
        EXPECT_LT(lengthMm(magnitude(claws.hub_center - arm.joint[2])), k_tol_mm);
        WeaponPartPoses const parts =
            weaponPartPoses(armWeaponBoxPose(*agent, aim, world.tick),
                            weapon::WeaponType::k_chaingun_s, 0.0, 0.0, 0.0, Category::k_arm);
        ASSERT_GT(parts.count, 0u);
        EXPECT_LT(lengthMm(magnitude(parts.parts[parts.count - 1].pose.half_extents -
                                     weaponFrameVec(arm_rail.half_extents))),
                  1e-9);

        std::optional<WeaponBoxPose> const mortar =
            weaponBoxPoses(*agent, aim, world.tick)[*mortar_slot];
        ASSERT_TRUE(mortar.has_value());
        std::optional<LargeArmPose> const large_arm = largeArmPose(*agent, aim, world.tick);
        ASSERT_TRUE(large_arm.has_value());
        LargeArmPose const& large = *large_arm;
        EXPECT_LT(lengthMm(magnitude(
                      large.joint[2] -
                      railClawAnchor(
                          *mortar, mortar_rail,
                          railHangSlide(
                              mortar_rail,
                              weaponFrameVec(weaponFoldedHalfExtents(weapon::WeaponType::k_mortar)),
                              suitGeometry(agent->spawn.suit_type).arm.hang.rear_drop)))),
                  1e-6);
        if (HasFatalFailure()) return;
    }
    EXPECT_TRUE(drawn);
    EXPECT_GT(mid_draw, 0);
}

}  // namespace
}  // namespace unbound
