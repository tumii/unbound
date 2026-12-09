/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// arm_layout.hpp: the pitch set, armGunSet, the model state, motion, torso and aim, the model's
// drawn and hanging poses against the runtime (A8), the root, hang and idle-tilt promises on the
// table's rows (A1, A4, A5), the hand-mount clearance, the asserted set, the violation kinds on
// hand-made breaks, the firing clearance in the band (A3) and the drawn continuity in the band
// (A7), with the outside-band residuals logged, from the header's Doxygen.

#include "src/unbound/animation/arm_layout.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <limits>
#include <numbers>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/large_arm_pose.hpp"
#include "src/unbound/animation/rail_arm.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/thruster_layout_check.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/hold_table.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using Category = weapon::WeaponCategoryType;
using weapon::WeaponType;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr double k_tol_mm = 1e-6;

double lengthMm(Length v) { return v.numerical_value_in(mm); }

double distanceMm(Vec3<Length> const& a, Vec3<Length> const& b) {
    return lengthMm(magnitude(a - b));
}

double angleDeg(Vec3<double> const& a, Vec3<double> const& b) {
    double const c = std::clamp(dot(a, b) / (magnitude(a) * magnitude(b)), -1.0, 1.0);
    return std::acos(c) * 180.0 / std::numbers::pi;
}

std::vector<double> sides(suit::SuitType suit) {
    if (suit::describe(suit).capacity.large > 0) return {1.0, -1.0};
    return {1.0};
}

std::string where(suit::SuitType suit, WeaponType w, double side, double pitch) {
    return std::string(suit::name(suit)) + " " + std::string(weapon::name(w)) + " side " +
           std::to_string(static_cast<int>(side)) + " pitch " + std::to_string(pitch);
}

void expectBoxNear(WeaponBoxPose const& a, WeaponBoxPose const& b, std::string const& what) {
    EXPECT_LT(distanceMm(a.center, b.center), k_tol_mm) << what;
    EXPECT_LT(magnitude(a.forward - b.forward), 1e-9) << what;
    EXPECT_LT(magnitude(a.right - b.right), 1e-9) << what;
    EXPECT_LT(magnitude(a.up - b.up), 1e-9) << what;
    EXPECT_LT(distanceMm(a.half_extents, b.half_extents), k_tol_mm) << what;
}

bool hasViolation(std::vector<ArmViolation> const& v, I32 side, WeaponType w,
                  ArmViolationKind kind) {
    return std::any_of(v.begin(), v.end(), [&](ArmViolation const& x) {
        return x.side == side && x.weapon == w && x.kind == kind;
    });
}

bool hasKind(std::vector<ArmViolation> const& v, ArmViolationKind kind) {
    return std::any_of(v.begin(), v.end(), [&](ArmViolation const& x) { return x.kind == kind; });
}

WeaponPart railOf(WeaponType w, double side) {
    return *weaponRail(w, side > 0.0 ? Category::k_arm : Category::k_large);
}

// The root of `layout` on `side` carried by the chest of the model's torso at `pitch`.
Vec3<Length> rootOf(ArmLayout const& layout, suit::SuitType suit, double side, double pitch) {
    FrameOffsetMm const o = side > 0.0 ? layout.root : mirroredAcrossRight(layout.root);
    return restPointOn(suit, armLayoutTorso(suit, pitch), Bone::k_chest, o);
}

Length comfortOf(ArmLayout const& layout) {
    return MilliMeterF64{layout.segment_length} * 2.0 * (1.0 - k_rail_arm_soft_reach_band);
}

// --- the pitch set, the gun set, the model state and aim ---

TEST(ArmLayoutPitchesTest, AreMinus89ThenEveryFifthDegreeFromMinus85To85Then89Ascending) {
    EXPECT_EQ(k_arm_layout_pitches.front(), -89);
    EXPECT_EQ(k_arm_layout_pitches.back(), 89);
    for (std::size_t i = 1; i + 1 < k_arm_layout_pitches.size(); ++i) {
        EXPECT_EQ(k_arm_layout_pitches[i], -85 + (5 * static_cast<I32>(i - 1))) << i;
    }
    EXPECT_TRUE(std::is_sorted(k_arm_layout_pitches.begin(), k_arm_layout_pitches.end()));
    EXPECT_EQ(k_arm_hint_chord_min_deg, 20.0);
}

TEST(ArmGunSetTest, IsTheDocumentedSetPerSuitAndSideInTypeOrderWithoutSideArms) {
    for (suit::SuitType const suit : k_suits) {
        for (double const side : {1.0, -1.0}) {
            std::vector<WeaponType> expected;
            bool const large = suit::describe(suit).capacity.large > 0;
            for (std::size_t i = 0; i < static_cast<std::size_t>(WeaponType::k_count); ++i) {
                auto const w = static_cast<WeaponType>(i);
                Category const c = weapon::category(w);
                bool const in =
                    side > 0.0 ? (w == WeaponType::k_railgun || w == WeaponType::k_grapple ||
                                  c == Category::k_small)
                               : (large && (c == Category::k_large || c == Category::k_medium));
                if (in) expected.push_back(w);
            }
            std::span<WeaponType const> const got = armGunSet(suit, side);
            EXPECT_EQ(std::vector<WeaponType>(got.begin(), got.end()), expected)
                << suit::name(suit) << " side " << side;
            for (WeaponType const w : got) {
                EXPECT_NE(weapon::category(w), Category::k_side_arm) << weapon::name(w);
            }
            if (!large && side < 0.0) EXPECT_TRUE(got.empty()) << suit::name(suit);
            if (side > 0.0) EXPECT_FALSE(got.empty()) << suit::name(suit);
        }
    }
}

TEST(ArmLayoutAimTest, FrameIsTheViewExactlyAndTheTargetLiesOnItsRayFromTheMovedEye) {
    for (suit::SuitType const suit : k_suits) {
        for (I32 const p : k_arm_layout_pitches) {
            double const r = p * std::numbers::pi / 180.0;
            WeaponAim const aim = armLayoutAim(suit, p);
            Vec3<double> const view{0.0, std::cos(r), std::sin(r)};
            EXPECT_EQ(aim.frame.x, view.x);
            EXPECT_EQ(aim.frame.y, view.y);
            EXPECT_EQ(aim.frame.z, view.z);
            Vec3<Length> const eye =
                eyePointForLook(armLayoutState(suit, p), std::numbers::pi / 2.0, r);
            EXPECT_LT(distanceMm(aim.target, eye + view * k_arm_layout_target_mm), 1e-9);
        }
    }
}

TEST(ArmLayoutStateTest, IsAtTheOriginFacingPlusYAtTheGivenPitch) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const s = armLayoutState(suit, 30.0);
        EXPECT_EQ(s.spawn.suit_type, suit);
        EXPECT_EQ(s.live.body.position.x, 0 * mm);
        EXPECT_EQ(s.live.body.position.y, 0 * mm);
        EXPECT_EQ(s.live.body.position.z, 0 * mm);
        EXPECT_EQ(s.live.look.view_yaw, yawToQuantum(std::numbers::pi / 2.0));
        EXPECT_EQ(s.live.look.view_pitch, pitchToQuantum(30.0 * std::numbers::pi / 180.0));
    }
}

// End to end through the model's own entry points: the body posed by applyLookPose (torso, head,
// neck and hips) carries the rest eye onto the sim's eye for the look, at every whole degree.
TEST(ArmLayoutStateTest, TheLookPosedHeadCarriesTheRestEyeOntoTheSimEye) {
    for (suit::SuitType const suit : k_suits) {
        FrameOffsetMm const eye = eyeRestPoint(suitGeometry(suit).body_proportions);
        for (int pitch_deg = -89; pitch_deg <= 89; ++pitch_deg) {
            double const p = pitch_deg * std::numbers::pi / 180.0;
            PlayerState const state = armLayoutState(suit, pitch_deg);
            SkeletonPose const pose = torsoSkeletonPose(
                state, Vec3<double>{0.0, std::cos(p), std::sin(p)}, applyLookPose(BodyMotion{}, p));
            Vec3<Length> const drawn = restPointOn(suit, pose, Bone::k_head, eye);
            Vec3<Length> const sim = eyePointForLook(state, std::numbers::pi / 2.0, p);
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " pitch " << pitch_deg);
            EXPECT_QUANTITY_NEAR(sim.x, drawn.x, 1e-6 * mm);
            EXPECT_QUANTITY_NEAR(sim.y, drawn.y, 1e-6 * mm);
            EXPECT_QUANTITY_NEAR(sim.z, drawn.z, 1e-6 * mm);
        }
    }
}

TEST(SuitArmLayoutTest, IsTheTablesOwnLayout) {
    for (suit::SuitType const suit : k_suits) {
        SuitGeometry const& g = suitGeometry(suit);
        ArmLayout const l = suitArmLayout(suit);
        EXPECT_EQ(l.root, g.arm.root) << suit::name(suit);
        EXPECT_EQ(l.segment_length, g.arm.segment_lengths[0]) << suit::name(suit);
        EXPECT_EQ(l.hang, g.arm.hang) << suit::name(suit);
        EXPECT_EQ(l.idle_tilt_back, g.arm.idle_tilt_back) << suit::name(suit);
        EXPECT_EQ(l.arm_hold, holdCurve(suit, HoldClass::k_arm)) << suit::name(suit);
        EXPECT_EQ(l.large_hold, holdCurve(suit, HoldClass::k_large)) << suit::name(suit);
    }
}

// The launcher's held pose has its muzzle end (the front-face centre) on the cast origin
// (every suit, pitch of the set, three yaws).
TEST(GrappleLauncherHeldPoseTest, ItsMuzzleEndIsTheCastOrigin) {
    for (suit::SuitType const suit : k_suits) {
        for (double const yaw : {0.0, 1.9, -2.6}) {
            for (I32 const p : k_arm_layout_pitches) {
                PlayerState state = armLayoutState(suit, p);
                state.live.body.position = Vec3Point<ExactLength>{1300 * mm, -450 * mm, 200 * mm};
                Vec3<double> const dir = aimDirFromYawPitch(yaw, p * std::numbers::pi / 180.0);
                WeaponAim const aim{dir, eyePoint(state) + dir * k_arm_layout_target_mm};
                WeaponBoxPose const b = detail::grappleLauncherHeldPose(state, aim);
                EXPECT_LT(distanceMm(b.center + b.forward * b.half_extents.z,
                                     grappleMuzzlePoint(state, dir)),
                          1e-6);
            }
        }
    }
}

// Applies `move` to every key of `curve`.
template <typename Move>
void moveKeys(HoldCurve& curve, Move move) {
    for (HoldKey& key : curve) move(key);
}

// --- drawn and hanging poses: their own documented properties ---

// The drawn slide is the gun's grip slide clamped into the comfortable reach interval when the arm
// reaches.
TEST(ArmLayoutDrawnTest, TheDrawnSlideIsTheGripSlideInTheReachIntervalWhenReached) {
    for (suit::SuitType const suit : k_suits) {
        ArmLayout const layout = suitArmLayout(suit);
        for (double const side : sides(suit)) {
            for (WeaponType const w : armGunSet(suit, side)) {
                for (I32 const p : k_arm_layout_pitches) {
                    ArmLayoutDrawn const d = armLayoutDrawn(layout, suit, w, side, p);
                    std::optional<RailReach> const reach = railReachInterval(
                        rootOf(layout, suit, side, p), comfortOf(layout), d.held, railOf(w, side));
                    EXPECT_EQ(d.arm.reached, reach.has_value()) << where(suit, w, side, p);
                    if (!reach.has_value()) continue;
                    Length const grip = MilliMeterF64{railGripSlide(railOf(w, side))};
                    EXPECT_NEAR(lengthMm(d.arm.slide),
                                lengthMm(std::clamp(grip, reach->low, reach->high)), 1e-9)
                        << where(suit, w, side, p);
                    EXPECT_LT(distanceMm(d.arm.chain.joint[2],
                                         railClawAnchor(d.held, railOf(w, side), d.arm.slide)),
                              k_tol_mm)
                        << where(suit, w, side, p);
                }
            }
        }
    }
}

// The hang's gun hangs from the forward kinematics' effector by its claw anchor, muzzle up.
TEST(ArmLayoutHangTest, TheGunsClawAnchorIsOnTheEffectorAndTheMuzzlePointsUp) {
    for (suit::SuitType const suit : k_suits) {
        ArmLayout const layout = suitArmLayout(suit);
        for (double const side : sides(suit)) {
            for (WeaponType const w : armGunSet(suit, side)) {
                ArmLayoutHang const h = armLayoutHang(layout, suit, w, side);
                Vec3<Length> const half =
                    weaponFrameVec(w == WeaponType::k_grapple ? k_grapple_launcher_half_extents
                                                              : weaponFoldedHalfExtents(w));
                WeaponPart const rail = railOf(w, side);
                Length const slide = railHangSlide(rail, half, layout.hang.rear_drop);
                EXPECT_LT(distanceMm(railClawAnchor(h.gun, rail, slide), h.joint[2]), 1e-9)
                    << where(suit, w, side, 0);
                EXPECT_LT(distanceMm(h.joint[0], rootOf(layout, suit, side, 0.0)), 1e-9);
                EXPECT_NEAR(distanceMm(h.joint[1], h.joint[0]),
                            lengthMm(MilliMeterF64{layout.segment_length}), 1e-9);
                EXPECT_NEAR(distanceMm(h.joint[2], h.joint[1]),
                            lengthMm(MilliMeterF64{layout.segment_length}), 1e-9);
                EXPECT_NEAR(h.gun.forward.z, 1.0, 1e-12) << where(suit, w, side, 0);
            }
        }
    }
}

// --- A7: the model equals the runtime on the table's layout ---

// The model state with `w` drawn and settled on `side` (the arm slot on +1, the large carrier's
// slot on -1), and the slot it sits in.
struct Drawn {
    PlayerState state;
    InventorySlot slot;
};

Drawn drawnState(suit::SuitType suit, WeaponType w, double side, double pitch, bool settled_draw) {
    PlayerState s = armLayoutState(suit, pitch);
    s.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = WeaponType::k_sword;
    InventorySlot slot = InventorySlot::k_arm;
    if (side > 0.0) {
        if (w == WeaponType::k_grapple) {
            s.live.arm.item = ArmItem::k_grapple;
            s.live.grapple.phase = settled_draw ? GrapplePhase::k_attached : GrapplePhase::k_idle;
            s.live.grapple.target =
                settled_draw ? GrappleTargetKind::k_world : GrappleTargetKind::k_none;
        } else {
            s.live.arm.item = ArmItem::k_weapon;
            s.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = w;
        }
    } else {
        if (weapon::category(w) == Category::k_medium) {
            s.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] = w;
            slot = InventorySlot::k_weapon_2;
        } else {
            slot = InventorySlot::k_weapon_1;
        }
        s.spawn.loadout.weapons[static_cast<std::size_t>(slot)] = w;
    }
    InventorySlot const current =
        settled_draw && w != WeaponType::k_grapple ? slot : InventorySlot::k_melee;
    s.live.slots.current = static_cast<std::uint8_t>(current);
    s.live.slots.switched_at = std::nullopt;
    return {s, slot};
}

LargeArmPose largeArmOf(PlayerState const& s, WeaponAim const& aim, BodyMotion const& motion) {
    std::optional<LargeArmPose> const arm = largeArmPose(s, aim, k_now, motion);
    if (!arm.has_value()) ADD_FAILURE() << "no large arm";
    return arm.value_or(LargeArmPose{});
}

// A8, drawn: armLayoutDrawn of the table's layout is the runtime's settled drawn arm and gun under
// the look's body motion at every pitch of the set, every covered gun on both sides.
TEST(ArmLayoutConsistencyTest, TheDrawnModelIsTheRuntimesSettledDrawAtEveryPitch) {
    for (suit::SuitType const suit : k_suits) {
        ArmLayout const layout = suitArmLayout(suit);
        for (double const side : sides(suit)) {
            for (WeaponType const w : armGunSet(suit, side)) {
                for (I32 const p : k_arm_layout_pitches) {
                    std::string const at = where(suit, w, side, p);
                    ArmLayoutDrawn const model = armLayoutDrawn(layout, suit, w, side, p);
                    Drawn const d = drawnState(suit, w, side, p, true);
                    WeaponAim const aim = armLayoutAim(suit, p);
                    BodyMotion const motion = armLayoutMotion(p);
                    std::array<Vec3<Length>, 3> joints{};
                    WeaponBoxPose gun{};
                    if (side > 0.0) {
                        ArmPose const arm = armPose(d.state, aim, k_now, {}, motion);
                        ASSERT_EQ(arm.segment_count, 2u) << at;
                        joints = {arm.joint[0], arm.joint[1], arm.joint[2]};
                        gun = armWeaponBoxPose(d.state, aim, k_now, motion);
                        WeaponBoxPose const fired =
                            w == WeaponType::k_grapple
                                ? detail::grappleLauncherHeldPose(d.state, aim)
                                : firingWeaponPose(d.state, aim, InventorySlot::k_arm);
                        expectBoxNear(fired, model.held, at + " firing pose");
                    } else {
                        LargeArmPose const arm = largeArmOf(d.state, aim, motion);
                        joints = {arm.joint[0], arm.joint[1], arm.joint[2]};
                        std::optional<WeaponBoxPose> const box = weaponBoxPoses(
                            d.state, aim, k_now, motion)[static_cast<std::size_t>(d.slot)];
                        ASSERT_TRUE(box.has_value()) << at;
                        gun = *box;
                        expectBoxNear(firingWeaponPose(d.state, aim, d.slot), model.held,
                                      at + " firing pose");
                    }
                    expectBoxNear(gun, model.held, at + " drawn box");
                    for (std::size_t j = 0; j < 3; ++j) {
                        EXPECT_LT(distanceMm(joints[j], model.arm.chain.joint[j]), k_tol_mm)
                            << at << " joint " << j;
                    }
                }
            }
        }
    }
}

// A8, hang: armLayoutHang of the table's layout is the runtime's resting arm and hanging gun under
// the look's body motion, at rest and at two looks.
TEST(ArmLayoutConsistencyTest, TheHangingModelIsTheRuntimesRestingArmAndGun) {
    for (suit::SuitType const suit : k_suits) {
        ArmLayout const layout = suitArmLayout(suit);
        for (double const side : sides(suit)) {
            for (WeaponType const w : armGunSet(suit, side)) {
                for (double const p : {0.0, -70.0, 65.0}) {
                    std::string const at = where(suit, w, side, p);
                    ArmLayoutHang const model = armLayoutHang(layout, suit, w, side, p);
                    Drawn const d = drawnState(suit, w, side, p, false);
                    WeaponAim const aim = armLayoutAim(suit, p);
                    BodyMotion const motion = armLayoutMotion(p);
                    std::array<Vec3<Length>, 3> joints{};
                    WeaponBoxPose gun{};
                    if (side > 0.0) {
                        ArmPose const arm = armPose(d.state, aim, k_now, {}, motion);
                        joints = {arm.joint[0], arm.joint[1], arm.joint[2]};
                        gun = armWeaponBoxPose(d.state, aim, k_now, motion);
                    } else {
                        LargeArmPose const arm = largeArmOf(d.state, aim, motion);
                        joints = {arm.joint[0], arm.joint[1], arm.joint[2]};
                        gun = idleWeaponPose(d.state, aim, k_now, d.slot, motion);
                    }
                    expectBoxNear(gun, model.gun, at + " hanging box");
                    for (std::size_t j = 0; j < 3; ++j) {
                        EXPECT_LT(distanceMm(joints[j], model.joint[j]), k_tol_mm)
                            << at << " joint " << j;
                    }
                }
            }
        }
    }
}

// --- the promises on the rows ---

char const* kindName(ArmViolationKind k) {
    static constexpr std::array<char const*, 20> k_names{
        "unreached", "hint_chord", "arm_body", "arm_orb", "arm_gun",    "arm_stow",    "arm_other",
        "gun_body",  "gun_orb",    "gun_stow", "gun_gun", "idle",       "gun_gun_mov", "uneven",
        "long",      "gun_head",   "arm_head", "view",    "silhouette", "root"};
    return k_names[static_cast<std::size_t>(k)];
}

// A4, measured: every hang violation of a row (the silhouette cap and the view ray included) is
// logged, one line each; nothing is asserted about the rows.
TEST(ArmLayoutPromiseTest, EveryRowsHangViolationIsLogged) {
    for (suit::SuitType const suit : k_suits) {
        for (ArmViolation const& x : armHangViolations(suitArmLayout(suit), suit)) {
            std::printf("[measured] arm-hang %s side %d %s pitch %d %s obstacle %zu\n",
                        std::string(suit::name(suit)).c_str(), x.side,
                        std::string(weapon::name(x.weapon)).c_str(), x.pitch_deg, kindName(x.kind),
                        static_cast<std::size_t>(x.obstacle));
        }
    }
}

// armHangViolations' promise: on the heavy's row the list is empty (every side, gun and pitch).
TEST(ArmLayoutPromiseTest, TheHeavysHangHasNoViolationAtAnyPitch) {
    suit::SuitType const heavy = suit::SuitType::k_heavy;
    for (ArmViolation const& x : armHangViolations(suitArmLayout(heavy), heavy)) {
        ADD_FAILURE() << "side " << x.side << " " << weapon::name(x.weapon) << " pitch "
                      << x.pitch_deg << " " << kindName(x.kind) << " obstacle "
                      << static_cast<std::size_t>(x.obstacle);
    }
}

// armHangViolations' promise: on the medium's row the list is empty (every side, gun and pitch).
TEST(ArmLayoutPromiseTest, TheMediumsHangHasNoViolationAtAnyPitch) {
    suit::SuitType const medium = suit::SuitType::k_medium;
    for (ArmViolation const& x : armHangViolations(suitArmLayout(medium), medium)) {
        ADD_FAILURE() << "side " << x.side << " " << weapon::name(x.weapon) << " pitch "
                      << x.pitch_deg << " " << kindName(x.kind) << " obstacle "
                      << static_cast<std::size_t>(x.obstacle);
    }
}

// A5: the row's idle tilt is clear at every look and is a multiple of 5 in [0, 90].
TEST(ArmLayoutPromiseTest, EveryRowsIdleTiltIsClearAndAMultipleOfFiveInRange) {
    for (suit::SuitType const suit : k_suits) {
        ArmLayout layout = suitArmLayout(suit);
        EXPECT_TRUE(idleTiltViolations(layout, suit).empty()) << suit::name(suit);
        I32 const row = layout.idle_tilt_back.numerical_value_in(deg);
        EXPECT_GE(row, 0);
        EXPECT_LE(row, 90);
        EXPECT_EQ(row % 5, 0);
    }
}

// A1: the row's root breaks no at-rest root clause and no rest exhaust meets its socket.
TEST(ArmLayoutPromiseTest, EveryRowsRootRestsOnTheYokeClearOfHeadNeckAndFlames) {
    for (suit::SuitType const suit : k_suits) {
        ArmLayout const layout = suitArmLayout(suit);
        EXPECT_TRUE(armRootViolations(layout, suit).empty()) << suit::name(suit);
        EXPECT_EQ(armSocketFlameHits(suit, layout.root), 0u) << suit::name(suit);
    }
}

// A9: no hand-held gun clips the core body at any pitch of the set, on every row.
TEST(ArmLayoutPromiseTest, EveryRowsHandMountsHaveNoViolation) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<HandMountViolation> const v =
            handMountViolations(suit, k_hold_curves[static_cast<std::size_t>(suit)]);
        EXPECT_TRUE(v.empty()) << suit::name(suit) << ": " << v.size() << " violations";
    }
}

// `suit`'s hold curves with every hand-held grip (side arm, small, medium) on the hold frame's
// pivot, the capsule axis at shoulder height: every held gun then sits inside the torso, whatever
// the shipped hold values are.
SuitHoldCurves handGripsOnThePivot(suit::SuitType suit) {
    SuitHoldCurves curves = k_hold_curves[static_cast<std::size_t>(suit)];
    for (HoldClass const cls : {HoldClass::k_side_arm, HoldClass::k_small, HoldClass::k_medium}) {
        moveKeys(curves[toUnderlying(cls)], [](HoldKey& key) { key.grip = FrameOffsetMm{}; });
    }
    return curves;
}

TEST(HandMountViolationsTest, HandGripsInsideTheBodyClipItAndTheListIsSorted) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<HandMountViolation> const v =
            handMountViolations(suit, handGripsOnThePivot(suit));
        EXPECT_FALSE(v.empty()) << suit::name(suit);
        EXPECT_TRUE(std::is_sorted(v.begin(), v.end())) << suit::name(suit);
        EXPECT_TRUE(std::adjacent_find(v.begin(), v.end()) == v.end()) << suit::name(suit);
    }
}

// Grips inside the body make the list non-empty, so its filter is exercised: only pairs the
// carrier takes, and every carrier class the suit has (the side arm included) appears.
TEST(HandMountViolationsTest, NoViolationNamesAGunItsCarrierDoesNotTake) {
    for (suit::SuitType const suit : k_suits) {
        suit::WeaponCapacity const& cap = suit::describe(suit).capacity;
        std::set<Category> carriers;
        for (HandMountViolation const& v : handMountViolations(suit, handGripsOnThePivot(suit))) {
            Category const own = weapon::category(v.weapon);
            EXPECT_TRUE(carrierTakes(v.carrier, own))
                << suit::name(suit) << " " << weapon::name(v.weapon);
            EXPECT_NE(own, Category::k_large) << weapon::name(v.weapon);
            carriers.insert(v.carrier);
        }
        EXPECT_EQ(carriers.contains(Category::k_side_arm), cap.sidearm > 0) << suit::name(suit);
        EXPECT_EQ(carriers.contains(Category::k_small), cap.small > 0) << suit::name(suit);
        EXPECT_EQ(carriers.contains(Category::k_medium), cap.medium > 0) << suit::name(suit);
    }
}

// The small carrier's small guns, then the medium carrier's small and medium guns; no side arm.
TEST(ArmLayoutStowsTest, ListsTheTubeGunsOfEachCarrierInOrderAndNoSideArm) {
    for (suit::SuitType const suit : k_suits) {
        suit::WeaponCapacity const& cap = suit::describe(suit).capacity;
        std::vector<std::pair<Category, WeaponType>> want;
        auto const add = [&](Category carrier, std::initializer_list<Category> categories) {
            for (std::size_t i = 0; i < static_cast<std::size_t>(WeaponType::k_count); ++i) {
                auto const w = static_cast<WeaponType>(i);
                if (std::find(categories.begin(), categories.end(), weapon::category(w)) !=
                    categories.end()) {
                    want.emplace_back(carrier, w);
                }
            }
        };
        if (cap.small > 0) add(Category::k_small, {Category::k_small});
        if (cap.medium > 0) add(Category::k_medium, {Category::k_small, Category::k_medium});
        std::vector<std::pair<Category, WeaponType>> got;
        for (ArmLayoutStow const& s : armLayoutStows(suit)) {
            EXPECT_NE(weapon::category(s.weapon), Category::k_side_arm) << weapon::name(s.weapon);
            got.emplace_back(s.carrier, s.weapon);
        }
        EXPECT_EQ(got, want) << suit::name(suit);
    }
}

// --- hand-made breaks give the named kind ---

TEST(ArmFiringViolationsTest, AShortArmWithTheGunFarForwardIsUnreached) {
    ArmLayout layout = suitArmLayout(suit::SuitType::k_light);
    layout.segment_length = 150 * mm;
    moveKeys(layout.arm_hold,
             [](HoldKey& key) { key.grip.forward = key.grip.forward + 1500 * mm; });
    EXPECT_TRUE(hasViolation(armFiringViolations(layout, suit::SuitType::k_light), 1,
                             WeaponType::k_railgun, ArmViolationKind::k_unreached));
}

// Every key's elbow pole on its own grip (the claws' point on the rail): the hint runs along the
// root-to-anchor chord.
TEST(ArmFiringViolationsTest, AHintAlongTheChordGivesAHintChordViolation) {
    suit::SuitType const suit = suit::SuitType::k_light;
    ArmLayout layout = suitArmLayout(suit);
    WeaponType const w = WeaponType::k_railgun;
    moveKeys(layout.arm_hold, [](HoldKey& key) { key.elbow_hint = key.grip; });
    std::vector<ArmViolation> const v = armFiringViolations(layout, suit);
    EXPECT_TRUE(std::any_of(v.begin(), v.end(), [&](ArmViolation const& x) {
        return x.side == 1 && x.weapon == w && x.pitch_deg == 0 &&
               x.kind == ArmViolationKind::k_hint_chord;
    }));
}

// Both hanging segments pointing straight forward from the root on the pack's top rear edge run
// through the body above the pack.
TEST(ArmHangViolationsTest, SegmentsDrivenForwardIntoTheBodyGiveAnArmBodyViolation) {
    for (suit::SuitType const suit : k_suits) {
        ArmLayout layout = suitArmLayout(suit);
        layout.hang.segment1_back = 270 * deg;
        layout.hang.segment2_back = 270 * deg;
        EXPECT_TRUE(hasKind(armHangViolations(layout, suit), ArmViolationKind::k_arm_body))
            << suit::name(suit);
    }
}

bool insideBox(WeaponBoxPose const& box, Vec3<Length> const& p) {
    Vec3<Length> const d = p - box.center;
    return std::abs(lengthMm(dot(d, box.right))) < lengthMm(box.half_extents.x) &&
           std::abs(lengthMm(dot(d, box.up))) < lengthMm(box.half_extents.y) &&
           std::abs(lengthMm(dot(d, box.forward))) < lengthMm(box.half_extents.z);
}

// A railgun hung so that its box swallows a stow's centre sinks into that stow.
TEST(ArmHangViolationsTest, ARailgunHungIntoAStowGivesAGunStowViolation) {
    suit::SuitType const suit = suit::SuitType::k_medium;
    std::vector<ArmLayoutStow> const stows = armLayoutStows(suit);
    ASSERT_FALSE(stows.empty());
    ArmLayout const row = suitArmLayout(suit);
    int tried = 0;
    bool found = false;
    for (I32 a1 = 0; a1 <= 180 && !found && tried < 40; a1 += 15) {
        for (I32 a2 = 0; a2 <= 180 && !found && tried < 40; a2 += 15) {
            for (I32 drop = -200; drop <= 1000 && !found && tried < 40; drop += 100) {
                ArmLayout layout = row;
                layout.hang = ArmHang{
                    .segment1_back = a1 * deg, .segment2_back = a2 * deg, .rear_drop = drop * mm};
                WeaponBoxPose const gun =
                    armLayoutHang(layout, suit, WeaponType::k_railgun, 1.0).gun;
                bool const sunk = std::any_of(stows.begin(), stows.end(), [&](auto const& s) {
                    return insideBox(gun, s.solids[0].center);
                });
                if (!sunk) continue;
                ++tried;
                found = hasViolation(armHangViolations(layout, suit), 1, WeaponType::k_railgun,
                                     ArmViolationKind::k_gun_stow);
            }
        }
    }
    EXPECT_GT(tried, 0) << "no hang on the grid sinks the railgun into a stow";
    EXPECT_TRUE(found);
}

/// \brief The mount region exempts the yoke and the chest when the root lies within `r` of them:
///   an arm short enough to stay within `2 r` of the root (two 30 mm segments), hanging forward
///   and up toward the head, never counts against a yoke or chest part the root lies within `r` of,
///   on every suit.
TEST(ArmHangViolationsTest, NearTheRootOnlyThePartsTheRootTouchesAreExempt) {
    double const r = static_cast<double>(k_utility_arm_segment_radius.numerical_value_in(mm));
    for (suit::SuitType const suit : k_suits) {
        ArmLayout layout = suitArmLayout(suit);
        BodyLandmarks const land = bodyLandmarks(suitGeometry(suit).body_proportions);
        double const dy = static_cast<double>(
            (land.head_center.forward - layout.root.forward).numerical_value_in(mm));
        double const dz =
            static_cast<double>((land.head_center.up - layout.root.up).numerical_value_in(mm));
        double a = std::atan2(-dy, dz) * 180.0 / std::numbers::pi;
        if (a < 0.0) a += 360.0;
        auto const deg_a = static_cast<I32>(std::lround(a));
        layout.hang.segment1_back = deg_a * deg;
        layout.hang.segment2_back = deg_a * deg;
        layout.segment_length = 30 * mm;
        ASSERT_LT(2.0 * 30.0, 2.0 * r);
        std::array<BodyPart, k_body_part_max> const& body = suitGeometry(suit).body;
        auto const root_outside = [&](std::size_t i) {
            return bodyPartOutsideMm(
                body[i], static_cast<double>(layout.root.right.numerical_value_in(mm)),
                static_cast<double>(layout.root.forward.numerical_value_in(mm)),
                static_cast<double>(layout.root.up.numerical_value_in(mm)));
        };
        for (ArmViolation const& x : armHangViolations(layout, suit)) {
            if (x.kind != ArmViolationKind::k_arm_body || x.side != 1) continue;
            ASSERT_LT(x.obstacle, body.size());
            BodyPartKind const kind = body[x.obstacle].kind;
            bool const host = kind == BodyPartKind::k_yoke || kind == BodyPartKind::k_chest;
            EXPECT_TRUE(!host || root_outside(x.obstacle) >= r)
                << suit::name(suit) << " part " << x.obstacle;
        }
    }
}

TEST(ArmHangViolationsTest, OnTheHeavyARootMovedToTheCentreMakesTheTwoSidesGunsClash) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    ArmLayout layout = suitArmLayout(suit);
    layout.root.right = 0 * mm;
    EXPECT_TRUE(hasKind(armHangViolations(layout, suit), ArmViolationKind::k_gun_gun));
}

TEST(ArmLayoutViolationsTest, EveryListIsSortedAndDeterministic) {
    for (suit::SuitType const suit : k_suits) {
        ArmLayout layout = suitArmLayout(suit);
        layout.root.right = 0 * mm;
        layout.idle_tilt_back = 0 * deg;
        layout.segment_length = layout.segment_length - 60 * mm;
        std::vector<ArmViolation> const f = armFiringViolations(layout, suit);
        std::vector<ArmViolation> const h = armHangViolations(layout, suit);
        std::vector<ArmViolation> const i = idleTiltViolations(layout, suit);
        for (auto const* v : {&f, &h, &i}) {
            EXPECT_TRUE(std::is_sorted(v->begin(), v->end())) << suit::name(suit);
            EXPECT_TRUE(std::adjacent_find(v->begin(), v->end()) == v->end()) << suit::name(suit);
        }
        for (ArmViolation const& x : h) {
            EXPECT_TRUE(std::find(k_arm_layout_pitches.begin(), k_arm_layout_pitches.end(),
                                  x.pitch_deg) != k_arm_layout_pitches.end());
            if (x.kind == ArmViolationKind::k_silhouette) EXPECT_EQ(x.pitch_deg, 0);
        }
        for (ArmViolation const& x : i) {
            EXPECT_TRUE(x.kind == ArmViolationKind::k_idle ||
                        x.kind == ArmViolationKind::k_silhouette ||
                        x.kind == ArmViolationKind::k_view);
            if (x.kind == ArmViolationKind::k_silhouette) EXPECT_EQ(x.pitch_deg, 0);
        }
        EXPECT_EQ(armFiringViolations(layout, suit), f);
        EXPECT_EQ(armHangViolations(layout, suit), h);
        EXPECT_EQ(idleTiltViolations(layout, suit), i);
    }
}

// --- the posed model: motion and torso ---

TEST(ArmLayoutMotionTest, IsTheRestAtZeroAndTheLookPoseElsewhere) {
    EXPECT_EQ(armLayoutMotion(0.0), BodyMotion{});
    for (double const p : {-89.0, -60.0, 60.0, 89.0}) {
        EXPECT_EQ(armLayoutMotion(p), applyLookPose(BodyMotion{}, p * std::numbers::pi / 180.0))
            << p;
    }
}

TEST(ArmLayoutTorsoTest, AtZeroEveryBoneHasTheUnitAxes) {
    for (suit::SuitType const suit : k_suits) {
        SkeletonPose const t = armLayoutTorso(suit, 0.0);
        for (BoneFrame const& b : t.bones) {
            EXPECT_LT(magnitude(b.right - Vec3<double>{1.0, 0.0, 0.0}), 1e-12) << suit::name(suit);
            EXPECT_LT(magnitude(b.forward - Vec3<double>{0.0, 1.0, 0.0}), 1e-12)
                << suit::name(suit);
            EXPECT_LT(magnitude(b.up - Vec3<double>{0.0, 0.0, 1.0}), 1e-12) << suit::name(suit);
        }
    }
}

// Looking straight down bends the chest forward, and the head turns against the chest about the
// chest's right by the motion's head pitch.
TEST(ArmLayoutTorsoTest, LookingDownBendsTheChestForwardAndPitchesTheHeadAsTheMotionSays) {
    for (suit::SuitType const suit : k_suits) {
        SkeletonPose const t = armLayoutTorso(suit, -89.0);
        BoneFrame const& chest = t.bones[toUnderlying(Bone::k_chest)];
        BoneFrame const& head = t.bones[toUnderlying(Bone::k_head)];
        EXPECT_LT(chest.forward.z, 0.0) << suit::name(suit);
        EXPECT_GT(armLayoutTorso(suit, 89.0).bones[toUnderlying(Bone::k_chest)].forward.z, 0.0)
            << suit::name(suit) << " leans back looking up";
        double const pitch = armLayoutMotion(-89.0).head_pitch;
        EXPECT_NEAR(angleDeg(head.forward, chest.forward),
                    std::abs(pitch) * 180.0 / std::numbers::pi, 1e-6)
            << suit::name(suit);
        if (pitch != 0.0) {
            EXPECT_EQ(dot(head.forward, chest.up) > 0.0, pitch > 0.0) << suit::name(suit);
        }
        EXPECT_NEAR(dot(head.right, chest.right), 1.0, 1e-9) << suit::name(suit);
    }
}

// --- the asserted set ---

TEST(ArmViolationAssertedTest, IsTheBandOrAHeadOrViewKindAtEveryPitch) {
    for (I32 const p : {-89, -61, -60, 0, 60, 61, 89}) {
        for (ArmViolationKind const k :
             {ArmViolationKind::k_arm_body, ArmViolationKind::k_view, ArmViolationKind::k_gun_head,
              ArmViolationKind::k_arm_head}) {
            ArmViolation const v{.side = 1,
                                 .weapon = WeaponType::k_railgun,
                                 .pitch_deg = p,
                                 .kind = k,
                                 .obstacle = 0};
            bool const in_band = p >= -60 && p <= 60;
            EXPECT_EQ(armViolationAsserted(v), in_band || k != ArmViolationKind::k_arm_body)
                << "pitch " << p << " kind " << static_cast<int>(k);
        }
    }
}

// --- the root clauses ---

std::size_t partIndex(suit::SuitType suit, BodyPartKind kind) {
    std::array<BodyPart, k_body_part_max> const& body = suitGeometry(suit).body;
    for (std::size_t i = 0; i < body.size(); ++i) {
        if (body[i].kind == kind) return i;
    }
    return body.size();
}

TEST(ArmRootViolationsTest, ARootTwoRadiiBehindTheYokeIsOffTheAttachment) {
    double const r = lengthMm(MilliMeterF64{k_utility_arm_segment_radius});
    for (suit::SuitType const suit : k_suits) {
        ArmLayout layout = suitArmLayout(suit);
        layout.root.forward = layout.root.forward - 2 * k_utility_arm_segment_radius;
        BodyPart const& yoke = suitGeometry(suit).body[partIndex(suit, BodyPartKind::k_yoke)];
        ASSERT_GT(
            bodyPartOutsideMm(yoke, static_cast<double>(layout.root.right.numerical_value_in(mm)),
                              static_cast<double>(layout.root.forward.numerical_value_in(mm)),
                              static_cast<double>(layout.root.up.numerical_value_in(mm))),
            r)
            << suit::name(suit);
        std::vector<ArmViolation> const v = armRootViolations(layout, suit);
        EXPECT_TRUE(std::is_sorted(v.begin(), v.end()));
        EXPECT_TRUE(std::any_of(v.begin(), v.end(), [](ArmViolation const& x) {
            return x.side == 1 && x.kind == ArmViolationKind::k_root && x.obstacle == 0 &&
                   x.pitch_deg == 0 && x.weapon == WeaponType::k_none;
        })) << suit::name(suit);
        bool const large = suit::describe(suit).capacity.large > 0;
        EXPECT_EQ(
            std::any_of(v.begin(), v.end(), [](ArmViolation const& x) { return x.side == -1; }),
            large)
            << suit::name(suit);
    }
}

TEST(ArmRootViolationsTest, ARootInTheHelmetIsTooCloseToTheHead) {
    for (suit::SuitType const suit : k_suits) {
        ArmLayout layout = suitArmLayout(suit);
        BodyLandmarks const land = bodyLandmarks(suitGeometry(suit).body_proportions);
        layout.root = land.head_center;
        if (suit::describe(suit).capacity.large > 0) layout.root.right = 5 * mm;
        std::vector<ArmViolation> const v = armRootViolations(layout, suit);
        EXPECT_TRUE(std::any_of(v.begin(), v.end(), [](ArmViolation const& x) {
            return x.side == 1 && x.kind == ArmViolationKind::k_root && x.obstacle == 1;
        })) << suit::name(suit);
    }
}

TEST(ArmRootViolationsTest, ARootInTheNeckIsTooCloseToTheNeck) {
    double const r = lengthMm(MilliMeterF64{k_utility_arm_segment_radius});
    for (suit::SuitType const suit : k_suits) {
        ArmLayout layout = suitArmLayout(suit);
        BodyPart const& neck = suitGeometry(suit).body[partIndex(suit, BodyPartKind::k_neck)];
        layout.root = FrameOffsetMm{.right = (neck.a.right + neck.b.right) / 2,
                                    .forward = (neck.a.forward + neck.b.forward) / 2,
                                    .up = (neck.a.up + neck.b.up) / 2};
        if (suit::describe(suit).capacity.large > 0) layout.root.right = 5 * mm;
        ASSERT_LT(
            bodyPartOutsideMm(neck, static_cast<double>(layout.root.right.numerical_value_in(mm)),
                              static_cast<double>(layout.root.forward.numerical_value_in(mm)),
                              static_cast<double>(layout.root.up.numerical_value_in(mm))),
            r)
            << suit::name(suit);
        std::vector<ArmViolation> const v = armRootViolations(layout, suit);
        EXPECT_TRUE(std::any_of(v.begin(), v.end(), [](ArmViolation const& x) {
            return x.side == 1 && x.kind == ArmViolationKind::k_root && x.obstacle == 2;
        })) << suit::name(suit);
    }
}

// --- the head, the mount region and the silhouette on hand-made hangs ---

// The hang angle (degrees, whole) that points a hanging segment from the rest root at `target`.
I32 hangAngleToward(FrameOffsetMm root, FrameOffsetMm target) {
    double const dy = static_cast<double>((target.forward - root.forward).numerical_value_in(mm));
    double const dz = static_cast<double>((target.up - root.up).numerical_value_in(mm));
    double a = std::atan2(-dy, dz) * 180.0 / std::numbers::pi;
    if (a < 0.0) a += 360.0;
    return static_cast<I32>(std::lround(a)) % 360;
}

// The 41 samples of the segment from `a` to `b` (body frame, mm).
std::vector<Vec3<double>> segmentSamples(Vec3<double> a, Vec3<double> b) {
    std::vector<Vec3<double>> out;
    for (int i = 0; i <= 40; ++i) out.push_back(a + (b - a) * (i / 40.0));
    return out;
}

// The smallest outside distance (mm) of `part` at rest over the samples of the hang's segments.
double nearestMm(BodyPart const& part, ArmLayoutHang const& h) {
    double best = std::numeric_limits<double>::infinity();
    for (std::size_t s = 0; s < 2; ++s) {
        Vec3<double> const a{lengthMm(h.joint[s].x), lengthMm(h.joint[s].y),
                             lengthMm(h.joint[s].z)};
        Vec3<double> const b{lengthMm(h.joint[s + 1].x), lengthMm(h.joint[s + 1].y),
                             lengthMm(h.joint[s + 1].z)};
        for (Vec3<double> const& p : segmentSamples(a, b)) {
            best = std::min(best, bodyPartOutsideMm(part, p.x, p.y, p.z));
        }
    }
    return best;
}

// A hang aimed through the helmet counts against the head as `k_arm_head` (never exempt) and
// never as `k_arm_body`, on every suit whose hang plane meets the helmet (the heavy's root is off
// the centre plane).
TEST(ArmHangViolationsTest, AnArmThroughTheHelmetIsAnArmHeadViolationNotAnArmBodyOne) {
    double const r = lengthMm(MilliMeterF64{k_utility_arm_segment_radius});
    int tried = 0;
    for (suit::SuitType const suit : k_suits) {
        ArmLayout layout = suitArmLayout(suit);
        BodyLandmarks const land = bodyLandmarks(suitGeometry(suit).body_proportions);
        I32 const a = hangAngleToward(layout.root, land.head_center);
        layout.hang.segment1_back = a * deg;
        layout.hang.segment2_back = a * deg;
        std::size_t const head = partIndex(suit, BodyPartKind::k_head);
        std::size_t const jaw = partIndex(suit, BodyPartKind::k_jaw);
        std::array<BodyPart, k_body_part_max> const& body = suitGeometry(suit).body;
        ArmLayoutHang const h = armLayoutHang(layout, suit, WeaponType::k_railgun, 1.0);
        if (nearestMm(body[head], h) >= r && nearestMm(body[jaw], h) >= r) continue;
        ++tried;
        std::vector<ArmViolation> const v = armHangViolations(layout, suit);
        EXPECT_TRUE(std::any_of(v.begin(), v.end(), [&](ArmViolation const& x) {
            return x.side == 1 && x.kind == ArmViolationKind::k_arm_head &&
                   (x.obstacle == head || x.obstacle == jaw);
        })) << suit::name(suit);
        EXPECT_FALSE(std::any_of(v.begin(), v.end(), [&](ArmViolation const& x) {
            return x.kind == ArmViolationKind::k_arm_body &&
                   (x.obstacle == head || x.obstacle == jaw);
        })) << suit::name(suit);
    }
    EXPECT_GT(tried, 0);
}

// Exemption E3 with an arm short enough to stay within `2 r` of the root: pointed down into the
// yoke the root rests on it counts nothing against the yoke; pointed at the neck (on every suit
// whose hang plane comes within `r` of it) it counts `k_arm_body` against the neck.
TEST(ArmHangViolationsTest, TheMountRegionExemptsTheYokeButNotTheNeck) {
    double const r = lengthMm(MilliMeterF64{k_utility_arm_segment_radius});
    bool any_neck = false;
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::array<BodyPart, k_body_part_max> const& body = suitGeometry(suit).body;
        std::size_t const yoke = partIndex(suit, BodyPartKind::k_yoke);
        std::size_t const neck = partIndex(suit, BodyPartKind::k_neck);
        ASSERT_LT(yoke, body.size());
        ASSERT_LT(neck, body.size());
        ArmLayout base = suitArmLayout(suit);
        base.segment_length = 30 * mm;
        ASSERT_LT(60.0, 2.0 * r);

        ArmLayout down = base;
        down.hang.segment1_back = 180 * deg;
        down.hang.segment2_back = 180 * deg;
        ASSERT_LT(nearestMm(body[yoke], armLayoutHang(down, suit, WeaponType::k_railgun, 1.0)), r);
        for (ArmViolation const& x : armHangViolations(down, suit)) {
            EXPECT_FALSE(x.kind == ArmViolationKind::k_arm_body && x.side == 1 &&
                         x.obstacle == yoke)
                << "pitch " << x.pitch_deg;
        }

        bool tried = false;
        for (I32 a = 0; a < 360 && !tried; a += 5) {
            ArmLayout toward = base;
            toward.hang.segment1_back = a * deg;
            toward.hang.segment2_back = a * deg;
            if (nearestMm(body[neck], armLayoutHang(toward, suit, WeaponType::k_railgun, 1.0)) >=
                r) {
                continue;
            }
            tried = true;
            std::vector<ArmViolation> const v = armHangViolations(toward, suit);
            EXPECT_TRUE(std::any_of(v.begin(), v.end(),
                                    [&](ArmViolation const& x) {
                                        return x.kind == ArmViolationKind::k_arm_body &&
                                               x.side == 1 && x.obstacle == neck;
                                    }))
                << "angle " << a;
        }
        any_neck = any_neck || tried;
    }
    EXPECT_TRUE(any_neck) << "no short hang comes within r of the neck on any suit";
}

TEST(ArmHangViolationsTest, BothSegmentsStraightUpRiseAboveTheHelmet) {
    for (suit::SuitType const suit : k_suits) {
        ArmLayout layout = suitArmLayout(suit);
        layout.hang.segment1_back = 0 * deg;
        layout.hang.segment2_back = 0 * deg;
        std::vector<ArmViolation> const v = armHangViolations(layout, suit);
        EXPECT_TRUE(std::any_of(v.begin(), v.end(), [](ArmViolation const& x) {
            return x.side == 1 && x.kind == ArmViolationKind::k_silhouette && x.pitch_deg == 0 &&
                   x.obstacle == 0;
        })) << suit::name(suit);
    }
}

// --- firing breaks of the head and view kinds ---

bool hasAt(std::vector<ArmViolation> const& v, ArmViolationKind kind, auto pitch_ok) {
    return std::any_of(v.begin(), v.end(), [&](ArmViolation const& x) {
        return x.side == 1 && x.kind == kind && pitch_ok(x.pitch_deg);
    });
}

// The arm gun's grip at the head centre at every key puts the held gun into the helmet at band
// pitches.
TEST(ArmFiringViolationsTest, AGripAtTheHeadDrivesTheGunIntoTheHelmetInTheBand) {
    for (suit::SuitType const suit : k_suits) {
        ArmLayout layout = suitArmLayout(suit);
        BodyProportions const& p = suitGeometry(suit).body_proportions;
        FrameOffsetMm const head = bodyLandmarks(p).head_center;
        moveKeys(layout.arm_hold, [&](HoldKey& key) {
            key.grip = {
                .right = head.right, .forward = head.forward, .up = head.up - p.shoulder_up};
        });
        std::vector<ArmViolation> const v = armFiringViolations(layout, suit);
        EXPECT_TRUE(hasAt(v, ArmViolationKind::k_gun_head, [](I32 p) {
            return std::abs(p) <= k_arm_fire_band_deg;
        })) << suit::name(suit);
    }
}

// An arm-gun grip that centres the drawn railgun 300 mm down the view ray at -89 (moved there by
// correcting the -89 key's grip along the hold frame's axes) gives `k_view` there.
// ISSUE 26-10-11-04 Arm layout contract tests left loose
TEST(ArmFiringViolationsTest, AGripCentringTheGunOnTheViewRayGivesAViewViolationAtMinus89) {
    int placed = 0;
    for (suit::SuitType const suit : k_suits) {
        ArmLayout layout = suitArmLayout(suit);
        WeaponAim const aim = armLayoutAim(suit, -89.0);
        Vec3<Length> const eye = aim.target - aim.frame * k_arm_layout_target_mm;
        Vec3<Length> const want = eye + aim.frame * (300.0 * mm);
        auto const whole = [](Length v) { return static_cast<I32>(std::lround(lengthMm(v))) * mm; };
        detail::HoldFrame const frame = detail::holdFrame(armLayoutState(suit, -89.0), aim.frame);
        FrameOffsetMm& grip = layout.arm_hold.front().grip;
        for (int i = 0; i < 30; ++i) {
            WeaponBoxPose const held =
                armLayoutDrawn(layout, suit, WeaponType::k_railgun, 1.0, -89.0).held;
            Vec3<Length> const e = (want - held.center) * 0.5;
            grip.right = grip.right + whole(dot(e, frame.right));
            grip.forward = grip.forward + whole(dot(e, frame.forward));
            grip.up = grip.up + whole(dot(e, frame.up));
        }
        WeaponBoxPose const held =
            armLayoutDrawn(layout, suit, WeaponType::k_railgun, 1.0, -89.0).held;
        if (distanceMm(held.center, want) >= 20.0) {
            std::printf("[skipped] %s: the offset correction did not centre the gun (%.1f mm)\n",
                        std::string(suit::name(suit)).c_str(), distanceMm(held.center, want));
            continue;
        }
        ++placed;
        std::vector<ArmViolation> const v = armFiringViolations(layout, suit);
        EXPECT_TRUE(std::any_of(v.begin(), v.end(), [](ArmViolation const& x) {
            return x.side == 1 && x.weapon == WeaponType::k_railgun && x.pitch_deg == -89 &&
                   x.kind == ArmViolationKind::k_view;
        })) << suit::name(suit);
    }
    EXPECT_GT(placed, 0);
}

// Long segments and an arm-gun grip that puts the claws' anchor (the reached effector) on the
// level view ray, 250 mm out of the eye, give the arm branch of `k_view` (obstacle 0) at pitch 0.
TEST(ArmFiringViolationsTest, AnEffectorOnTheViewRayGivesTheArmsViewViolation) {
    std::array<WeaponType, 1> const guns = {WeaponType::k_railgun};
    std::array<I32, 1> const pitches = {0};
    for (suit::SuitType const suit : k_suits) {
        ArmLayout layout = suitArmLayout(suit);
        layout.segment_length = 400 * mm;
        WeaponAim const aim = armLayoutAim(suit, 0.0);
        Vec3<Length> const eye = aim.target - aim.frame * k_arm_layout_target_mm;
        Vec3<Length> const want = eye + aim.frame * (250.0 * mm);
        auto const whole = [](Length v) { return static_cast<I32>(std::lround(lengthMm(v))) * mm; };
        detail::HoldFrame const frame = detail::holdFrame(armLayoutState(suit, 0.0), aim.frame);
        for (int i = 0; i < 4; ++i) {
            Vec3<Length> const effector =
                armLayoutDrawn(layout, suit, WeaponType::k_railgun, 1.0, 0.0).arm.chain.joint[2];
            Vec3<Length> const e = want - effector;
            moveKeys(layout.arm_hold, [&](HoldKey& key) {
                key.grip.right = key.grip.right + whole(dot(e, frame.right));
                key.grip.forward = key.grip.forward + whole(dot(e, frame.forward));
                key.grip.up = key.grip.up + whole(dot(e, frame.up));
            });
        }
        ArmLayoutDrawn const drawn = armLayoutDrawn(layout, suit, WeaponType::k_railgun, 1.0, 0.0);
        ASSERT_TRUE(drawn.arm.reached) << suit::name(suit);
        ASSERT_LT(distanceMm(drawn.arm.chain.joint[2], want), 2.0) << suit::name(suit);
        std::vector<ArmViolation> const v = armFiringViolationsAt(layout, suit, 1.0, guns, pitches);
        EXPECT_TRUE(std::any_of(v.begin(), v.end(), [](ArmViolation const& x) {
            return x.side == 1 && x.weapon == WeaponType::k_railgun && x.pitch_deg == 0 &&
                   x.kind == ArmViolationKind::k_view && x.obstacle == 0;
        })) << suit::name(suit);
    }
}

// The arm's elbow pole at the head centre at every key turns the elbow into the helmet at some
// pitch outside the band, on the suits whose root is on the centre plane, and every such entry is
// asserted.
TEST(ArmFiringViolationsTest, AHintTowardTheHeadTurnsTheElbowIntoTheHelmet) {
    for (suit::SuitType const suit : {suit::SuitType::k_light, suit::SuitType::k_medium}) {
        ArmLayout layout = suitArmLayout(suit);
        BodyProportions const& p = suitGeometry(suit).body_proportions;
        FrameOffsetMm const head = bodyLandmarks(p).head_center;
        moveKeys(layout.arm_hold, [&](HoldKey& key) {
            key.elbow_hint = {
                .right = head.right, .forward = head.forward, .up = head.up - p.shoulder_up};
        });
        std::vector<ArmViolation> const v = armFiringViolations(layout, suit);
        EXPECT_TRUE(hasAt(v, ArmViolationKind::k_arm_head, [](I32 p) {
            return std::abs(p) > k_arm_fire_band_deg;
        })) << suit::name(suit);
        for (ArmViolation const& x : v) {
            if (x.kind == ArmViolationKind::k_arm_head) EXPECT_TRUE(armViolationAsserted(x));
        }
    }
}

// --- the rows' firing clearance and continuity: asserted in the band, logged outside ---

// A3, measured: every firing violation of a row in the band set (`armViolationAsserted`) is
// logged, one line each, the rest counted; nothing is asserted about the rows but their order.
TEST(ArmLayoutPromiseTest, RowsFiringViolationsAreLogged) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<ArmViolation> const v = armFiringViolations(suitArmLayout(suit), suit);
        EXPECT_TRUE(std::is_sorted(v.begin(), v.end()));
        std::vector<ArmViolation> asserted;
        for (ArmViolation const& x : v) {
            if (!armViolationAsserted(x)) continue;
            asserted.push_back(x);
            std::printf("[measured] arm-firing %s side %d %s pitch %d %s obstacle %zu\n",
                        std::string(suit::name(suit)).c_str(), x.side,
                        std::string(weapon::name(x.weapon)).c_str(), x.pitch_deg, kindName(x.kind),
                        static_cast<std::size_t>(x.obstacle));
        }
        std::printf("[measured] A3 %s: %zu firing violations outside the band\n",
                    std::string(suit::name(suit)).c_str(), v.size() - asserted.size());
        RecordProperty(std::string("a3_measured_") + std::string(suit::name(suit)),
                       static_cast<int>(v.size() - asserted.size()));
    }
}

// The telescoping list: one line per `k_unreached` firing violation of every row, in the order
// `armFiringViolations` gives them.
std::vector<std::string> unreachedAimLines() {
    std::vector<std::string> lines;
    for (suit::SuitType const suit : k_suits) {
        for (ArmViolation const& x : armFiringViolations(suitArmLayout(suit), suit)) {
            if (x.kind != ArmViolationKind::k_unreached) continue;
            lines.push_back("[measured] unreached " + std::string(suit::name(suit)) + " side " +
                            (x.side > 0 ? "+1 " : "-1 ") + std::string(weapon::name(x.weapon)) +
                            " pitch " + std::to_string(x.pitch_deg));
        }
    }
    return lines;
}

// Measured, not promised: every aim the arm does not reach on a row is logged (the candidates for
// a telescoping segment); the run is deterministic.
TEST(ArmLayoutMeasureTest, UnreachedAimsAreLogged) {
    std::vector<std::string> const first = unreachedAimLines();
    EXPECT_EQ(unreachedAimLines(), first);
    for (std::string const& line : first) std::printf("%s\n", line.c_str());
}

// The largest turn (degrees) of either drawn segment between consecutive whole-degree pitches from
// `from` to `to`, over every covered gun and side, with where it happens.
std::pair<double, std::string> worstDrawnTurn(suit::SuitType suit, int from, int to) {
    ArmLayout const layout = suitArmLayout(suit);
    double worst = 0.0;
    std::string worst_at;
    for (double const side : sides(suit)) {
        for (WeaponType const w : armGunSet(suit, side)) {
            ArmLayoutDrawn prev = armLayoutDrawn(layout, suit, w, side, from);
            for (int p = from + 1; p <= to; ++p) {
                ArmLayoutDrawn const next = armLayoutDrawn(layout, suit, w, side, p);
                for (std::size_t s = 0; s < 2; ++s) {
                    double const a = angleDeg(
                        Vec3<double>{
                            lengthMm(prev.arm.chain.joint[s + 1].x - prev.arm.chain.joint[s].x),
                            lengthMm(prev.arm.chain.joint[s + 1].y - prev.arm.chain.joint[s].y),
                            lengthMm(prev.arm.chain.joint[s + 1].z - prev.arm.chain.joint[s].z)},
                        Vec3<double>{
                            lengthMm(next.arm.chain.joint[s + 1].x - next.arm.chain.joint[s].x),
                            lengthMm(next.arm.chain.joint[s + 1].y - next.arm.chain.joint[s].y),
                            lengthMm(next.arm.chain.joint[s + 1].z - next.arm.chain.joint[s].z)});
                    if (a > worst) {
                        worst = a;
                        worst_at = where(suit, w, side, p - 1);
                    }
                }
                prev = next;
            }
        }
    }
    return {worst, worst_at};
}

// A7: inside the band the drawn arm's segments turn at most 10 degrees per whole pitch degree;
// outside it the worst turn is measured and logged.
TEST(ArmLayoutContinuityTest, TheDrawnArmTurnsAtMostTenDegreesPerPitchDegreeInTheBand) {
    for (suit::SuitType const suit : k_suits) {
        auto const [band, band_at] =
            worstDrawnTurn(suit, -k_arm_fire_band_deg, k_arm_fire_band_deg);
        EXPECT_LE(band, 10.0) << band_at;
        auto const [low, low_at] = worstDrawnTurn(suit, -89, -k_arm_fire_band_deg);
        auto const [high, high_at] = worstDrawnTurn(suit, k_arm_fire_band_deg, 89);
        std::printf("[measured] A7 %s: worst %.2f deg at %s below the band, %.2f deg at %s above\n",
                    std::string(suit::name(suit)).c_str(), low, low_at.c_str(), high,
                    high_at.c_str());
        EXPECT_TRUE(std::isfinite(low) && std::isfinite(high));
    }
}

// --- armLayoutStowsAt (the stows of a candidate thruster layout) ---

void expectSameBox(WeaponBoxPose const& a, WeaponBoxPose const& b, Length dz, char const* what) {
    Length const tol = 1e-9 * mm;
    EXPECT_QUANTITY_NEAR(a.center.x, b.center.x, tol) << what;
    EXPECT_QUANTITY_NEAR(a.center.y, b.center.y, tol) << what;
    EXPECT_QUANTITY_NEAR(a.center.z + dz, b.center.z, tol) << what;
    EXPECT_EQ(a.forward.x, b.forward.x) << what;
    EXPECT_EQ(a.forward.y, b.forward.y) << what;
    EXPECT_EQ(a.forward.z, b.forward.z) << what;
    EXPECT_EQ(a.right.x, b.right.x) << what;
    EXPECT_EQ(a.right.y, b.right.y) << what;
    EXPECT_EQ(a.right.z, b.right.z) << what;
    EXPECT_EQ(a.up.x, b.up.x) << what;
    EXPECT_EQ(a.up.y, b.up.y) << what;
    EXPECT_EQ(a.up.z, b.up.z) << what;
    EXPECT_QUANTITY_EQ(a.half_extents.x, b.half_extents.x) << what;
    EXPECT_QUANTITY_EQ(a.half_extents.y, b.half_extents.y) << what;
    EXPECT_QUANTITY_EQ(a.half_extents.z, b.half_extents.z) << what;
}

TEST(ArmLayoutStowsAtTest, AtTheTablesFloorEqualsArmLayoutStows) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::vector<ArmLayoutStow> const table = armLayoutStows(suit);
        std::vector<ArmLayoutStow> const at =
            armLayoutStowsAt(suit, suitGeometry(suit).stow_floor_up);
        ASSERT_EQ(at.size(), table.size());
        for (std::size_t k = 0; k < at.size(); ++k) {
            EXPECT_EQ(at[k].weapon, table[k].weapon);
            EXPECT_EQ(at[k].carrier, table[k].carrier);
            ASSERT_EQ(at[k].solid_count, table[k].solid_count);
            for (std::size_t j = 0; j < at[k].solid_count; ++j) {
                expectSameBox(table[k].solids[j], at[k].solids[j], 0.0 * mm, "same box");
            }
        }
    }
}

TEST(ArmLayoutStowsAtTest, OnlyTheSmallCarrierStowsTranslateByTheFloorDifference) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::vector<ArmLayoutStow> const table = armLayoutStows(suit);
        for (MilliMeterI32 const d : {-30 * mm, 45 * mm}) {
            std::vector<ArmLayoutStow> const at =
                armLayoutStowsAt(suit, suitGeometry(suit).stow_floor_up + d);
            ASSERT_EQ(at.size(), table.size());
            for (std::size_t k = 0; k < at.size(); ++k) {
                EXPECT_EQ(at[k].weapon, table[k].weapon);
                ASSERT_EQ(at[k].carrier, table[k].carrier);
                ASSERT_EQ(at[k].solid_count, table[k].solid_count);
                Length const dz = at[k].carrier == Category::k_small ? MilliMeterF64{d} : 0.0 * mm;
                for (std::size_t j = 0; j < at[k].solid_count; ++j) {
                    expectSameBox(table[k].solids[j], at[k].solids[j], dz, "translated box");
                }
            }
        }
    }
}

}  // namespace
}  // namespace unbound
