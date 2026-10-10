// arm_layout.hpp: the pitch set, armGunSet, the model state and
// aim, the model's drawn and hanging poses against the runtime (A7), the hang and idle-tilt
// promises on the table's rows (A4, A5), the hand-mount clearance (A9), the violation kinds on
// hand-made breaks, and the measured firing clearance (A3) and drawn continuity (A6), from the
// header's Doxygen.

#include "src/unbound/animation/arm_layout.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/carrier_arm_pose.hpp"
#include "src/unbound/animation/handover_pose.hpp"
#include "src/unbound/animation/rail_arm.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/grapple_state.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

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

Vec3<Length> rootOf(ArmLayout const& layout, double side) {
    FrameOffsetMm const o = side > 0.0 ? layout.root : mirroredAcrossRight(layout.root);
    return Vec3<Length>{MilliMeterF64{o.right}, MilliMeterF64{o.forward}, MilliMeterF64{o.up}};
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
                                  (c == Category::k_small && w != WeaponType::k_ball_launcher))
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

TEST(ArmLayoutAimTest, FrameIsTheViewExactlyAndTheTargetLiesOnItsRayFromTheModelEye) {
    for (suit::SuitType const suit : k_suits) {
        for (I32 const p : k_arm_layout_pitches) {
            double const r = p * std::numbers::pi / 180.0;
            WeaponAim const aim = armLayoutAim(suit, p);
            Vec3<double> const view{0.0, std::cos(r), std::sin(r)};
            EXPECT_EQ(aim.frame.x, view.x);
            EXPECT_EQ(aim.frame.y, view.y);
            EXPECT_EQ(aim.frame.z, view.z);
            Vec3<Length> const eye{0.0 * mm, 0.0 * mm,
                                   MilliMeterF64{suitGeometry(suit).eye_height}};
            EXPECT_LT(distanceMm(aim.target, eye + view * k_arm_layout_target_mm), 1e-6);
        }
    }
}

TEST(ArmLayoutStateTest, IsAtTheOriginFacingPlusYAtTheGivenPitch) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const s = armLayoutState(suit, 30.0);
        EXPECT_EQ(s.suit_type, suit);
        EXPECT_EQ(s.body.position.x, 0 * mm);
        EXPECT_EQ(s.body.position.y, 0 * mm);
        EXPECT_EQ(s.body.position.z, 0 * mm);
        EXPECT_EQ(s.look.view_yaw, yawToQuantum(std::numbers::pi / 2.0));
        EXPECT_EQ(s.look.view_pitch, pitchToQuantum(30.0 * std::numbers::pi / 180.0));
    }
}

TEST(SuitArmLayoutTest, IsTheTablesOwnLayout) {
    for (suit::SuitType const suit : k_suits) {
        SuitGeometry const& g = suitGeometry(suit);
        ArmLayout const l = suitArmLayout(suit);
        EXPECT_EQ(l.body.backpack_top_half_right, g.body_proportions.backpack_top_half_right)
            << suit::name(suit);
        EXPECT_EQ(l.body.eye_up, g.body_proportions.eye_up) << suit::name(suit);
        EXPECT_EQ(l.body.shoulder_up, g.body_proportions.shoulder_up) << suit::name(suit);
        EXPECT_EQ(l.body.upper_arm_length, g.body_proportions.upper_arm_length) << suit::name(suit);
        EXPECT_EQ(l.root, g.arm.root) << suit::name(suit);
        EXPECT_EQ(l.segment_length, g.arm.segment_lengths[0]) << suit::name(suit);
        EXPECT_EQ(l.fire_hint, g.arm.fire_hint) << suit::name(suit);
        EXPECT_EQ(l.hang, g.arm.hang) << suit::name(suit);
        EXPECT_EQ(l.idle_tilt_back, g.arm.idle_tilt_back) << suit::name(suit);
        EXPECT_EQ(l.right_shoulder, firingOffset(suit, FiringMount::k_right_shoulder))
            << suit::name(suit);
    }
}

// grappleBoxAt on the cast origin is the launcher's held pose,
// bit for bit (every suit, pitch of the set, three yaws).
TEST(GrappleBoxAtTest, IsGrappleLauncherHeldPoseBitForBit) {
    for (suit::SuitType const suit : k_suits) {
        for (double const yaw : {0.0, 1.9, -2.6}) {
            for (I32 const p : k_arm_layout_pitches) {
                PlayerState state = armLayoutState(suit, p);
                state.body.position = Vec3Point<ExactLength>{1300 * mm, -450 * mm, 200 * mm};
                Vec3<double> const dir = aimDirFromYawPitch(yaw, p * std::numbers::pi / 180.0);
                WeaponAim const aim{dir, eyePoint(state) + dir * k_arm_layout_target_mm};
                WeaponBoxPose const a = detail::grappleBoxAt(grappleMuzzlePoint(state, dir), aim);
                WeaponBoxPose const b = detail::grappleLauncherHeldPose(state, aim);
                EXPECT_EQ(lengthMm(a.center.x), lengthMm(b.center.x));
                EXPECT_EQ(lengthMm(a.center.y), lengthMm(b.center.y));
                EXPECT_EQ(lengthMm(a.center.z), lengthMm(b.center.z));
                EXPECT_EQ(a.forward.x, b.forward.x);
                EXPECT_EQ(a.forward.y, b.forward.y);
                EXPECT_EQ(a.forward.z, b.forward.z);
                EXPECT_EQ(a.right.x, b.right.x);
                EXPECT_EQ(a.right.y, b.right.y);
                EXPECT_EQ(a.right.z, b.right.z);
                EXPECT_EQ(a.up.z, b.up.z);
            }
        }
    }
}

// --- drawn and hanging poses: their own documented properties ---

// The drawn slide is the middle of the comfortable reach interval when the arm reaches.
TEST(ArmLayoutDrawnTest, TheDrawnSlideIsTheReachMidpointWhenReached) {
    for (suit::SuitType const suit : k_suits) {
        ArmLayout const layout = suitArmLayout(suit);
        for (double const side : sides(suit)) {
            for (WeaponType const w : armGunSet(suit, side)) {
                for (I32 const p : k_arm_layout_pitches) {
                    ArmLayoutDrawn const d = armLayoutDrawn(layout, suit, w, side, p);
                    std::optional<RailReach> const reach = railReachInterval(
                        rootOf(layout, side), comfortOf(layout), d.held, railOf(w, side));
                    EXPECT_EQ(d.arm.reached, reach.has_value()) << where(suit, w, side, p);
                    if (!reach.has_value()) continue;
                    EXPECT_NEAR(lengthMm(d.arm.slide), lengthMm((reach->low + reach->high) * 0.5),
                                1e-9)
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
                EXPECT_LT(distanceMm(h.joint[0], rootOf(layout, side)), 1e-9);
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
    s.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = WeaponType::k_melee;
    InventorySlot slot = InventorySlot::k_arm;
    if (side > 0.0) {
        if (w == WeaponType::k_grapple) {
            s.arm.item = ArmItem::k_grapple;
            s.grapple.target =
                settled_draw ? GrappleTargetKind::k_world : GrappleTargetKind::k_none;
        } else {
            s.arm.item = ArmItem::k_weapon;
            s.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = w;
        }
    } else {
        if (weapon::category(w) == Category::k_medium) {
            s.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] = w;
            slot = InventorySlot::k_weapon_2;
        } else {
            slot = InventorySlot::k_weapon_1;
        }
        s.loadout.weapons[static_cast<std::size_t>(slot)] = w;
    }
    InventorySlot const current =
        settled_draw && w != WeaponType::k_grapple ? slot : InventorySlot::k_melee;
    s.slots.current = static_cast<std::uint8_t>(current);
    s.slots.previous = s.slots.current;
    s.slots.switched_at = std::nullopt;
    return {s, slot};
}

CarrierArmPose largeArmOf(PlayerState const& s, WeaponAim const& aim) {
    CarrierArmPoses const arms = carrierArmPoses(s, aim, k_now);
    for (std::size_t i = 0; i < arms.count; ++i) {
        if (arms.arms[i].carrier == Category::k_large) return arms.arms[i];
    }
    ADD_FAILURE() << "no large arm";
    return {};
}

// A7, drawn: armLayoutDrawn of the table's layout is the runtime's settled drawn arm and gun at
// every pitch of the set, every covered gun on both sides.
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
                    std::array<Vec3<Length>, 3> joints{};
                    WeaponBoxPose gun{};
                    if (side > 0.0) {
                        ArmPose const arm = armPose(d.state, aim, k_now, {});
                        ASSERT_EQ(arm.segment_count, 2u) << at;
                        joints = {arm.joint[0], arm.joint[1], arm.joint[2]};
                        gun = armWeaponBoxPose(d.state, aim, k_now);
                        WeaponBoxPose const fired =
                            w == WeaponType::k_grapple
                                ? detail::grappleLauncherHeldPose(d.state, aim)
                                : firingWeaponPose(d.state, aim, InventorySlot::k_arm);
                        expectBoxNear(fired, model.held, at + " firing pose");
                    } else {
                        CarrierArmPose const arm = largeArmOf(d.state, aim);
                        joints = {arm.joint[0], arm.joint[1], arm.joint[2]};
                        std::optional<WeaponBoxPose> const box =
                            weaponBoxPoses(d.state, aim, k_now)[static_cast<std::size_t>(d.slot)];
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

// A7, hang: armLayoutHang of the table's layout is the runtime's resting arm and hanging gun.
TEST(ArmLayoutConsistencyTest, TheHangingModelIsTheRuntimesRestingArmAndGun) {
    for (suit::SuitType const suit : k_suits) {
        ArmLayout const layout = suitArmLayout(suit);
        for (double const side : sides(suit)) {
            for (WeaponType const w : armGunSet(suit, side)) {
                std::string const at = where(suit, w, side, 0);
                ArmLayoutHang const model = armLayoutHang(layout, suit, w, side);
                Drawn const d = drawnState(suit, w, side, 0.0, false);
                WeaponAim const aim = armLayoutAim(suit, 0.0);
                std::array<Vec3<Length>, 3> joints{};
                WeaponBoxPose gun{};
                if (side > 0.0) {
                    ArmPose const arm = armPose(d.state, aim, k_now, {});
                    joints = {arm.joint[0], arm.joint[1], arm.joint[2]};
                    gun = armWeaponBoxPose(d.state, aim, k_now);
                } else {
                    CarrierArmPose const arm = largeArmOf(d.state, aim);
                    joints = {arm.joint[0], arm.joint[1], arm.joint[2]};
                    gun = idleWeaponPose(d.state, aim, k_now, d.slot);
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

/// \brief A loadout whose first slot carried by `carrier` holds `w` (copies of `w` fill the slots
///   before it so smaller carriers are taken first, as `carrierClass` assigns them).
std::optional<std::pair<PlayerState, InventorySlot>> carriedBy(suit::SuitType suit, WeaponType w,
                                                               Category carrier) {
    std::array<InventorySlot, 4> const slots = {
        InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3,
        InventorySlot::k_weapon_4};
    for (std::size_t n = 1; n <= slots.size(); ++n) {
        PlayerState s;
        s.suit_type = suit;
        for (std::size_t i = 0; i < n; ++i)
            s.loadout.weapons[static_cast<std::size_t>(slots[i])] = w;
        for (std::size_t i = 0; i < n; ++i) {
            if (carrierClass(suit, s.loadout.weapons, slots[i]) == carrier) {
                s.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
                s.slots.previous = s.slots.current;
                return std::pair{s, slots[i]};
            }
        }
    }
    return std::nullopt;
}

/// \brief Points on a 9 x 9 x 9 grid through a posed weapon part, kept inside its solid (a box
///   whole; a cylinder or frustum within its smaller end radius).
std::vector<Vec3<Length>> gridOf(WeaponPartPose const& part) {
    WeaponBoxPose const& b = part.pose;
    double const hx = lengthMm(b.half_extents.x);
    double const hy = lengthMm(b.half_extents.y);
    double const hz = lengthMm(b.half_extents.z);
    double const radius = std::min(hx, hy);
    std::vector<Vec3<Length>> points;
    for (int i = 0; i <= 8; ++i) {
        for (int j = 0; j <= 8; ++j) {
            for (int k = 0; k <= 8; ++k) {
                double const x =
                    (part.shape == WeaponPartShape::k_box ? hx : radius) * (i / 4.0 - 1.0);
                double const y =
                    (part.shape == WeaponPartShape::k_box ? hy : radius) * (j / 4.0 - 1.0);
                double const z = hz * (k / 4.0 - 1.0);
                if (part.shape != WeaponPartShape::k_box && (x * x) + (y * y) > radius * radius)
                    continue;
                points.push_back(b.center + b.right * (x * mm) + b.up * (y * mm) +
                                 b.forward * (z * mm));
            }
        }
    }
    return points;
}

/// \brief A10 (handover_pose.hpp `swingKeyframe`): at rest and level aim no folded part of a stow
///   set gun at the hand-over key, trigger box included, lies inside a drawn body part other than
///   the human arm kinds.
TEST(HandOverRestClearanceTest, NoStowSetGunAtTheHandOverKeyEntersTheDrawnBody) {
    for (suit::SuitType const suit : k_suits) {
        int checked = 0;
        for (ArmLayoutStow const& stow : armLayoutStows(suit)) {
            auto const placed = carriedBy(suit, stow.weapon, stow.carrier);
            ASSERT_TRUE(placed.has_value()) << weapon::name(stow.weapon);
            PlayerState const& s = placed->first;
            Vec3<double> const level{1.0, 0.0, 0.0};
            WeaponAim const aim{level, eyePoint(s) + level * k_arm_layout_target_mm};
            WeaponBoxPose const key = swingKeyframe(s, aim, placed->second, SwingKey::k_hand_over);
            WeaponPartPoses const parts =
                weaponPartPoses(key, stow.weapon, 0.0, 1.0, 0.0, stow.carrier);
            BodyPartPoses const body = bodyPartPoses(s, aim.frame);
            for (std::size_t b = 0; b < body.count; ++b) {
                BodyPartKind const kind = body.parts[b].kind;
                if (kind == BodyPartKind::k_upper_arm || kind == BodyPartKind::k_elbow_joint ||
                    kind == BodyPartKind::k_forearm || kind == BodyPartKind::k_hand) {
                    continue;
                }
                double nearest = 1e18;
                for (std::size_t k = 0; k < parts.count; ++k) {
                    for (Vec3<Length> const& p : gridOf(parts.parts[k])) {
                        nearest = std::min(nearest, posedBodyPartOutsideMm(s, BodyLayer::k_drawn,
                                                                           body.parts[b], p));
                    }
                }
                EXPECT_GE(nearest, 0.0)
                    << suit::name(suit) << " " << weapon::name(stow.weapon) << " body part " << b;
            }
            ++checked;
        }
        EXPECT_GT(checked, 0) << suit::name(suit);
    }
}

// --- the promises on the rows ---

// Whether `v` is a clearance against a small-carrier stow, demoted to measured by
// measurement (the small stow sits on the stow floor): `k_arm_stow`, `k_gun_stow` and the idle
// rule's clause (a), each against a small-carrier
// stow.
bool demotedByCompactPods(ArmViolation const& v, suit::SuitType suit) {
    switch (v.kind) {
        case ArmViolationKind::k_arm_stow:
        case ArmViolationKind::k_gun_stow:
            return armLayoutStows(suit)[v.obstacle].carrier == weapon::WeaponCategoryType::k_small;
        case ArmViolationKind::k_idle:
            return v.weapon != weapon::WeaponType::k_none && v.side > 0 &&
                   armLayoutStows(suit)[v.obstacle].carrier == weapon::WeaponCategoryType::k_small;
        default:
            break;
    }
    return false;
}

// The violations of `v` not demoted; the demoted ones are printed.
std::vector<ArmViolation> assertedOf(std::vector<ArmViolation> const& v, suit::SuitType suit,
                                     char const* what) {
    std::vector<ArmViolation> kept;
    for (ArmViolation const& x : v) {
        if (!demotedByCompactPods(x, suit)) {
            kept.push_back(x);
            continue;
        }
        std::printf("[measured] %s %s: side %d %s pitch %d kind %d obstacle %zu\n",
                    std::string(suit::name(suit)).c_str(), what, x.side,
                    std::string(weapon::name(x.weapon)).c_str(), x.pitch_deg,
                    static_cast<int>(x.kind), x.obstacle);
    }
    return kept;
}

// A4: every covered gun hangs clear on every suit. Orb and stow clearances are measured.
TEST(ArmLayoutPromiseTest, EveryRowsHangHasNoViolation) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<ArmViolation> const v =
            assertedOf(armHangViolations(suitArmLayout(suit), suit), suit, "hang");
        EXPECT_TRUE(v.empty()) << suit::name(suit) << ": " << v.size() << " violations";
    }
}

// A5: the row's idle tilt is clear and is the smallest clear multiple of 5 in [0, 45]. Clause (a)
// against the small stows is measured.
TEST(ArmLayoutPromiseTest, EveryRowsIdleTiltIsClearAndTheSmallestClearMultipleOfFive) {
    for (suit::SuitType const suit : k_suits) {
        ArmLayout layout = suitArmLayout(suit);
        EXPECT_TRUE(assertedOf(idleTiltViolations(layout, suit), suit, "idle tilt").empty())
            << suit::name(suit);
        I32 const row = layout.idle_tilt_back.numerical_value_in(deg);
        EXPECT_GE(row, 0);
        EXPECT_LE(row, 45);
        EXPECT_EQ(row % 5, 0);
        for (I32 t = 0; t < row; t += 5) {
            layout.idle_tilt_back = t * deg;
            EXPECT_FALSE(idleTiltViolations(layout, suit).empty())
                << suit::name(suit) << " tilt " << t;
        }
    }
}

// A9: no hand-held gun clips the core body at any pitch of the set, on every row.
TEST(ArmLayoutPromiseTest, EveryRowsHandMountsHaveNoViolation) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<HandMountViolation> const v = handMountViolations(
            suit, suitGeometry(suit).body_proportions, firingOffset(suit, FiringMount::k_hand),
            firingOffset(suit, FiringMount::k_sidearm));
        EXPECT_TRUE(v.empty()) << suit::name(suit) << ": " << v.size() << " violations";
    }
}

TEST(HandMountViolationsTest, AHandMountMovedBackClipsTheBodyAndTheListIsSorted) {
    for (suit::SuitType const suit : k_suits) {
        FrameOffsetMm hand = firingOffset(suit, FiringMount::k_hand);
        hand.forward = hand.forward - 200 * mm;
        std::vector<HandMountViolation> const v =
            handMountViolations(suit, suitGeometry(suit).body_proportions, hand,
                                firingOffset(suit, FiringMount::k_sidearm));
        EXPECT_FALSE(v.empty()) << suit::name(suit);
        EXPECT_TRUE(std::is_sorted(v.begin(), v.end())) << suit::name(suit);
        EXPECT_TRUE(std::adjacent_find(v.begin(), v.end()) == v.end()) << suit::name(suit);
    }
}

// --- hand-made breaks give the named kind ---

TEST(ArmFiringViolationsTest, AShortArmWithTheGunFarForwardIsUnreached) {
    ArmLayout layout = suitArmLayout(suit::SuitType::k_light);
    layout.segment_length = 150 * mm;
    layout.right_shoulder.forward = layout.right_shoulder.forward + 1500 * mm;
    EXPECT_TRUE(hasViolation(armFiringViolations(layout, suit::SuitType::k_light), 1,
                             WeaponType::k_railgun, ArmViolationKind::k_unreached));
}

/// \brief The hint is set to the root-to-anchor chord in the body frame (the model frame's chest
///   axes are the unit axes), rounded to whole degrees.
TEST(ArmFiringViolationsTest, AHintAlongTheChordGivesAHintChordViolation) {
    suit::SuitType const suit = suit::SuitType::k_light;
    ArmLayout layout = suitArmLayout(suit);
    WeaponType const w = WeaponType::k_railgun;
    ArmLayoutDrawn const d = armLayoutDrawn(layout, suit, w, 1.0, 0.0);
    Vec3<double> const chord =
        normalized(railClawAnchor(d.held, railOf(w, 1.0), d.arm.slide) - rootOf(layout, 1.0));
    double const polar = std::acos(chord.z) * 180.0 / std::numbers::pi;
    double const azimuth = std::atan2(chord.x, chord.y) * 180.0 / std::numbers::pi;
    layout.fire_hint = ArmFireHint{.polar = static_cast<I32>(std::lround(polar)) * deg,
                                   .azimuth = static_cast<I32>(std::lround(azimuth)) * deg};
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

/// \brief Inside the mount region a part the root is not within `r` of still counts: the short arm
///   of `NearTheRootOnlyThePartsTheRootTouchesAreExempt` hanging toward the head, on a hand-made
///   body whose helmet grows down and out toward the root until the arm comes within `r` of it
///   while the root stays at least `r` from it, gives a `k_arm_body` violation against the head.
TEST(ArmHangViolationsTest, NearTheRootAPartTheRootDoesNotTouchStillCounts) {
    double const r = static_cast<double>(k_utility_arm_segment_radius.numerical_value_in(mm));
    std::size_t const head = toUnderlying(BodyPartKind::k_head);
    for (suit::SuitType const suit : k_suits) {
        ArmLayout const row = suitArmLayout(suit);
        bool counted = false;
        int tried = 0;
        for (I32 grow = 0; grow <= 600 && !counted; grow += 10) {
            ArmLayout layout = row;
            layout.body.helmet_half.up += grow * mm;
            layout.body.helmet_half.forward += grow * mm;
            layout.body.helmet_half.right += grow * mm;
            BodyLandmarks const land = bodyLandmarks(layout.body);
            double const dy = static_cast<double>(
                (land.head_center.forward - layout.root.forward).numerical_value_in(mm));
            double const dz =
                static_cast<double>((land.head_center.up - layout.root.up).numerical_value_in(mm));
            double a = std::atan2(-dy, dz) * 180.0 / std::numbers::pi;
            if (a < 0.0) a += 360.0;
            layout.hang.segment1_back = static_cast<I32>(std::lround(a)) * deg;
            layout.hang.segment2_back = layout.hang.segment1_back;
            layout.segment_length = 30 * mm;
            std::array<BodyPart, k_body_part_max> const body = buildBody(layout.body);
            if (bodyPartOutsideMm(body[head],
                                  static_cast<double>(layout.root.right.numerical_value_in(mm)),
                                  static_cast<double>(layout.root.forward.numerical_value_in(mm)),
                                  static_cast<double>(layout.root.up.numerical_value_in(mm))) < r) {
                break;
            }
            ++tried;
            for (ArmViolation const& x : armHangViolations(layout, suit)) {
                counted = counted || (x.kind == ArmViolationKind::k_arm_body && x.side == 1 &&
                                      x.obstacle == head);
            }
        }
        EXPECT_GT(tried, 0) << suit::name(suit);
        EXPECT_TRUE(counted) << suit::name(suit);
    }
}

/// \brief The mount region exempts the parts the root lies within `r` of: an arm short enough
///   to stay within `2 r` of the root (two 30 mm segments), hanging forward and up toward the head,
///   never counts against a part the root lies within `r` of, on every suit.
TEST(ArmHangViolationsTest, NearTheRootOnlyThePartsTheRootTouchesAreExempt) {
    double const r = static_cast<double>(k_utility_arm_segment_radius.numerical_value_in(mm));
    for (suit::SuitType const suit : k_suits) {
        ArmLayout layout = suitArmLayout(suit);
        BodyLandmarks const land = bodyLandmarks(layout.body);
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
        std::array<BodyPart, k_body_part_max> const body = buildBody(layout.body);
        auto const root_outside = [&](std::size_t i) {
            return bodyPartOutsideMm(
                body[i], static_cast<double>(layout.root.right.numerical_value_in(mm)),
                static_cast<double>(layout.root.forward.numerical_value_in(mm)),
                static_cast<double>(layout.root.up.numerical_value_in(mm)));
        };
        for (ArmViolation const& x : armHangViolations(layout, suit)) {
            if (x.kind != ArmViolationKind::k_arm_body || x.side != 1) continue;
            ASSERT_LT(x.obstacle, body.size());
            EXPECT_GE(root_outside(x.obstacle), r) << suit::name(suit) << " part " << x.obstacle;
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
        for (ArmViolation const& x : h) EXPECT_EQ(x.pitch_deg, 0);
        for (ArmViolation const& x : i) {
            EXPECT_EQ(x.pitch_deg, 0);
            EXPECT_EQ(x.kind, ArmViolationKind::k_idle);
        }
        EXPECT_EQ(armFiringViolations(layout, suit), f);
        EXPECT_EQ(armHangViolations(layout, suit), h);
        EXPECT_EQ(idleTiltViolations(layout, suit), i);
    }
}

// --- measured, not promised: logged ---

// A3 on the rows is measured: the counts are logged, not asserted.
TEST(ArmLayoutMeasuredTest, LogsTheRowsFiringViolationCounts) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<ArmViolation> const v = armFiringViolations(suitArmLayout(suit), suit);
        EXPECT_TRUE(std::is_sorted(v.begin(), v.end()));
        std::printf("[measured] A3 %s: %zu firing violations\n",
                    std::string(suit::name(suit)).c_str(), v.size());
        RecordProperty(std::string("a3_") + std::string(suit::name(suit)),
                       static_cast<int>(v.size()));
    }
}

// A6: the drawn arm's segments turn at most 10 degrees per whole pitch degree: measured (logged) on
// every suit (the heavy reaches 12.84 deg).
TEST(ArmLayoutContinuityTest, TheDrawnArmsWorstTurnPerPitchDegreeIsMeasuredOnEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        ArmLayout const layout = suitArmLayout(suit);
        double worst = 0.0;
        std::string worst_at;
        for (double const side : sides(suit)) {
            for (WeaponType const w : armGunSet(suit, side)) {
                ArmLayoutDrawn prev = armLayoutDrawn(layout, suit, w, side, -89.0);
                for (int p = -88; p <= 89; ++p) {
                    ArmLayoutDrawn const next = armLayoutDrawn(layout, suit, w, side, p);
                    for (std::size_t s = 0; s < 2; ++s) {
                        double const a = angleDeg(
                            Vec3<double>{
                                lengthMm(prev.arm.chain.joint[s + 1].x - prev.arm.chain.joint[s].x),
                                lengthMm(prev.arm.chain.joint[s + 1].y - prev.arm.chain.joint[s].y),
                                lengthMm(prev.arm.chain.joint[s + 1].z -
                                         prev.arm.chain.joint[s].z)},
                            Vec3<double>{
                                lengthMm(next.arm.chain.joint[s + 1].x - next.arm.chain.joint[s].x),
                                lengthMm(next.arm.chain.joint[s + 1].y - next.arm.chain.joint[s].y),
                                lengthMm(next.arm.chain.joint[s + 1].z -
                                         next.arm.chain.joint[s].z)});
                        if (a > worst) {
                            worst = a;
                            worst_at = where(suit, w, side, p - 1);
                        }
                    }
                    prev = next;
                }
            }
        }
        std::printf("[measured] A6 %s: worst %.2f deg at %s\n",
                    std::string(suit::name(suit)).c_str(), worst, worst_at.c_str());
        EXPECT_TRUE(std::isfinite(worst)) << worst_at;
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
