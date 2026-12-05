/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// arm_layout.hpp, the ready model: the pitch set, armLayoutReady
// against its documented formula and against the runtime's armReadyPose (A8), the ready violation
// kinds on hand-made breaks, the evenness rule against its documented formula, the early-stop
// count, ordering and determinism, armReadyViolationAsserted's two residual exemptions, and the
// rows' ready violations (A6): none asserted, the rest logged. Never pins a via value.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <map>
#include <numbers>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/arm_ready_pose.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/rail_arm.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using Category = weapon::WeaponCategoryType;
using weapon::WeaponType;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

double lengthMm(Length v) { return v.numerical_value_in(mm); }

double distanceMm(Vec3<Length> const& a, Vec3<Length> const& b) {
    return lengthMm(magnitude(a - b));
}

double angleDeg(Vec3<double> const& a, Vec3<double> const& b) {
    double const c = std::clamp(dot(a, b) / (magnitude(a) * magnitude(b)), -1.0, 1.0);
    return std::acos(c) * 180.0 / std::numbers::pi;
}

Vec3<double> directionOf(Vec3<Length> const& from, Vec3<Length> const& to) {
    Vec3<Length> const d = to - from;
    return normalized(Vec3<double>{lengthMm(d.x), lengthMm(d.y), lengthMm(d.z)});
}

std::vector<double> sides(suit::SuitType suit) {
    if (suit::describe(suit).capacity.large > 0) return {1.0, -1.0};
    return {1.0};
}

std::string where(suit::SuitType suit, WeaponType w, double side, double pitch, double tau) {
    return std::string(suit::name(suit)) + " " + std::string(weapon::name(w)) + " side " +
           std::to_string(static_cast<int>(side)) + " pitch " + std::to_string(pitch) + " tau " +
           std::to_string(tau);
}

void expectReadyNear(ArmReadyPose const& a, ArmReadyPose const& b, double tol_mm,
                     std::string const& what) {
    EXPECT_LT(distanceMm(a.gun.center, b.gun.center), tol_mm) << what;
    EXPECT_LT(magnitude(a.gun.forward - b.gun.forward), 1e-9) << what;
    EXPECT_LT(magnitude(a.gun.right - b.gun.right), 1e-9) << what;
    EXPECT_LT(magnitude(a.gun.up - b.gun.up), 1e-9) << what;
    for (std::size_t j = 0; j < 3; ++j) {
        EXPECT_LT(distanceMm(a.joint[j], b.joint[j]), tol_mm) << what << " joint " << j;
    }
    EXPECT_NEAR(lengthMm(a.slide), lengthMm(b.slide), tol_mm) << what;
}

bool hasKindOn(std::vector<ArmViolation> const& v, I32 side, ArmViolationKind kind) {
    return std::any_of(v.begin(), v.end(),
                       [&](ArmViolation const& x) { return x.side == side && x.kind == kind; });
}

bool hasKind(std::vector<ArmViolation> const& v, ArmViolationKind kind) {
    return std::any_of(v.begin(), v.end(), [&](ArmViolation const& x) { return x.kind == kind; });
}

char const* kindName(ArmViolationKind k) {
    static constexpr std::array<char const*, 20> k_names{
        "unreached", "hint_chord", "arm_body", "arm_orb", "arm_gun",    "arm_stow",    "arm_other",
        "gun_body",  "gun_orb",    "gun_stow", "gun_gun", "idle",       "gun_gun_mov", "uneven",
        "long",      "gun_head",   "arm_head", "view",    "silhouette", "root"};
    return k_names[static_cast<std::size_t>(k)];
}

// --- the pitch set ---

// ISSUE 26-10-06-05 Arm firing/ready pose clip violations and clearance promise
TEST(ArmReadyPitchesTest, AreTheThirteenDocumentedPitchesAscending) {
    std::array<I32, 13> const want{-89, -75, -60, -45, -30, -15, 0, 15, 30, 45, 60, 75, 89};
    EXPECT_EQ(k_arm_ready_pitches, want);
}

// --- armLayoutReady ---

// A layout of `suit` whose via and via hints differ from the row's, so the formula is checked on
// inputs the row does not supply.
ArmLayout handMadeReady(suit::SuitType suit) {
    ArmLayout layout = suitArmLayout(suit);
    layout.ready =
        ArmReadyPath{.via_level = {.right = 230 * mm, .forward = -500 * mm, .up = 1900 * mm},
                     .via_pitch = {.right = 40 * mm, .forward = -70 * mm, .up = -300 * mm},
                     .via_hint = {.polar = 40 * deg, .azimuth = 120 * deg},
                     .large_via_hint = {.polar = 70 * deg, .azimuth = 80 * deg}};
    return layout;
}

ArmReadyPose documentedLayoutReady(ArmLayout const& layout, suit::SuitType suit, WeaponType w,
                                   double side, double pitch, double tau) {
    SkeletonPose const torso = armLayoutTorso(suit, pitch);
    BoneFrame const chest = torso.bones[static_cast<std::size_t>(Bone::k_chest)];
    ArmLayoutHang const h = armLayoutHang(layout, suit, w, side, pitch);
    ArmLayoutDrawn const d = armLayoutDrawn(layout, suit, w, side, pitch);
    WeaponPart const rail = *weaponRail(w, side > 0.0 ? Category::k_arm : Category::k_large);
    Vec3<Length> const root = restPointOn(
        suit, torso, Bone::k_chest, side > 0.0 ? layout.root : mirroredAcrossRight(layout.root));
    Length const l = MilliMeterF64{layout.segment_length};
    Vec3<Length> const hh = weaponFrameVec(
        w == WeaponType::k_grapple ? k_grapple_launcher_half_extents : weaponFoldedHalfExtents(w));
    Length const g0 = railHangSlide(rail, hh, layout.hang.rear_drop);
    Length const g1 = MilliMeterF64{railGripSlide(rail)};
    double const e = std::asin(armLayoutAim(suit, pitch).frame.z) * 180.0 / std::numbers::pi;
    Vec3<Length> const via =
        restPointOn(suit, torso, Bone::k_chest, detail::armReadyViaOffset(layout.ready, e, side));
    Vec3<double> const hv = railArmFireHint(
        chest, side > 0.0 ? layout.ready.via_hint : layout.ready.large_via_hint, side);
    return armReadySolve(chest, root, l, h.joint, h.gun, g0, d.held, g1, rail, via, hv, d.hint,
                         tau);
}

TEST(ArmLayoutReadyTest, IsArmReadySolveOfItsDocumentedInputs) {
    for (suit::SuitType const suit : k_suits) {
        for (ArmLayout const& layout : {suitArmLayout(suit), handMadeReady(suit)}) {
            for (double const side : sides(suit)) {
                for (WeaponType const w : armGunSet(suit, side)) {
                    for (double const pitch : {-89.0, -30.0, 0.0, 45.0, 89.0}) {
                        for (double const tau : {0.0, 0.3, 0.5, 0.9, 1.0}) {
                            expectReadyNear(
                                armLayoutReady(layout, suit, w, side, pitch, tau),
                                documentedLayoutReady(layout, suit, w, side, pitch, tau), 1e-9,
                                where(suit, w, side, pitch, tau));
                        }
                    }
                }
            }
        }
    }
}

// The model state with `w` on `side` (the arm slot or the grapple on +1, the first slot the
// large carrier takes on -1), resting.
PlayerState readyState(suit::SuitType suit, WeaponType w, double side, double pitch) {
    PlayerState s = armLayoutState(suit, pitch);
    s.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = WeaponType::k_sword;
    if (side > 0.0) {
        if (w == WeaponType::k_grapple) {
            s.live.arm.item = ArmItem::k_grapple;
        } else {
            s.live.arm.item = ArmItem::k_weapon;
            s.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = w;
        }
    } else {
        InventorySlot slot = InventorySlot::k_weapon_1;
        if (weapon::category(w) == Category::k_medium) {
            s.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] = w;
            slot = InventorySlot::k_weapon_2;
        }
        s.spawn.loadout.weapons[static_cast<std::size_t>(slot)] = w;
    }
    s.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
    return s;
}

// On the table's layout the model's ready pose is the runtime's under the look's body motion
// within 1e-6 mm, every covered gun on both sides, every pitch of the ready set, through the
// whole path.
TEST(ArmLayoutReadyTest, OnTheTablesLayoutItIsTheRuntimesReadyPose) {
    for (suit::SuitType const suit : k_suits) {
        ArmLayout const layout = suitArmLayout(suit);
        for (double const side : sides(suit)) {
            for (WeaponType const w : armGunSet(suit, side)) {
                for (I32 const p : k_arm_ready_pitches) {
                    PlayerState const s = readyState(suit, w, side, p);
                    WeaponAim const aim = armLayoutAim(suit, p);
                    for (int k = 0; k <= 10; ++k) {
                        double const tau = k / 10.0;
                        expectReadyNear(armLayoutReady(layout, suit, w, side, p, tau),
                                        armReadyPose(s, aim, side, w, tau, armLayoutMotion(p)),
                                        1e-6, where(suit, w, side, p, tau));
                    }
                }
            }
        }
    }
}

// The ends of the ready path are the layout's hang and drawn pose.
TEST(ArmLayoutReadyTest, ItsEndsAreTheLayoutsHangAndDrawnPose) {
    for (suit::SuitType const suit : k_suits) {
        ArmLayout const layout = suitArmLayout(suit);
        for (double const side : sides(suit)) {
            for (WeaponType const w : armGunSet(suit, side)) {
                ArmLayoutHang const h = armLayoutHang(layout, suit, w, side, 30.0);
                ArmReadyPose const start = armLayoutReady(layout, suit, w, side, 30.0, 0.0);
                EXPECT_LT(distanceMm(start.gun.center, h.gun.center), 1e-9);
                for (std::size_t j = 0; j < 3; ++j) {
                    EXPECT_LT(distanceMm(start.joint[j], h.joint[j]), 1e-9);
                }
                ArmLayoutDrawn const d = armLayoutDrawn(layout, suit, w, side, 30.0);
                ArmReadyPose const end = armLayoutReady(layout, suit, w, side, 30.0, 1.0);
                EXPECT_LT(distanceMm(end.gun.center, d.held.center), 1e-9);
                for (std::size_t j = 0; j < 3; ++j) {
                    EXPECT_LT(distanceMm(end.joint[j], d.arm.chain.joint[j]), 1e-9)
                        << where(suit, w, side, 30.0, 1.0);
                }
            }
        }
    }
}

// --- armReadyViolations: hand-made breaks give the named kind ---

ArmLayout withVia(ArmLayout layout, FrameOffsetMm via) {
    layout.ready.via_level = via;
    layout.ready.via_pitch = FrameOffsetMm{};
    return layout;
}

// Whether `broken` has `kind` on some (side, gun, pitch) where `row` has no such kind.
bool addsKind(std::vector<ArmViolation> const& row, std::vector<ArmViolation> const& broken,
              ArmViolationKind kind) {
    return std::any_of(broken.begin(), broken.end(), [&](ArmViolation const& x) {
        return x.kind == kind && std::none_of(row.begin(), row.end(), [&](ArmViolation const& y) {
                   return y.side == x.side && y.weapon == x.weapon && y.pitch_deg == x.pitch_deg &&
                          y.kind == kind;
               });
    });
}

TEST(ArmReadyViolationsTest, AViaFarInFrontLeavesTheReachWhereTheRowDoesNot) {
    suit::SuitType const suit = suit::SuitType::k_light;
    ArmLayout const row = suitArmLayout(suit);
    ArmLayout const layout =
        withVia(row, {.right = row.root.right, .forward = 1500 * mm, .up = row.root.up});
    EXPECT_TRUE(addsKind(armReadyViolations(row, suit), armReadyViolations(layout, suit),
                         ArmViolationKind::k_unreached));
}

// The medium's row already has k_arm_body at every gun and pitch, so either body kind counts.
TEST(ArmReadyViolationsTest, AViaInsideTheHeadDrivesTheArmOrGunIntoTheBodyWhereTheRowDoesNot) {
    for (suit::SuitType const suit : k_suits) {
        ArmLayout const row = suitArmLayout(suit);
        ArmLayout const layout =
            withVia(row, bodyLandmarks(suitGeometry(suit).body_proportions).head_center);
        std::vector<ArmViolation> const before = armReadyViolations(row, suit);
        std::vector<ArmViolation> const after = armReadyViolations(layout, suit);
        EXPECT_TRUE(addsKind(before, after, ArmViolationKind::k_arm_body) ||
                    addsKind(before, after, ArmViolationKind::k_gun_body))
            << suit::name(suit);
    }
}

TEST(ArmReadyViolationsTest, AViaOnAStowDrivesTheGunThroughItWhereTheRowDoesNot) {
    bool found = false;
    for (suit::SuitType const suit : k_suits) {
        std::vector<ArmLayoutStow> const stows = armLayoutStows(suit);
        ASSERT_FALSE(stows.empty());
        std::vector<ArmViolation> const row = armReadyViolations(suitArmLayout(suit), suit);
        for (ArmLayoutStow const& stow : stows) {
            Vec3<Length> const c = stow.solids[0].center;
            auto const whole = [](Length v) {
                return static_cast<I32>(std::lround(v.numerical_value_in(mm))) * mm;
            };
            ArmLayout const layout =
                withVia(suitArmLayout(suit),
                        {.right = whole(c.x), .forward = whole(c.y), .up = whole(c.z)});
            found = addsKind(row, armReadyViolations(layout, suit), ArmViolationKind::k_gun_stow);
            if (found) break;
        }
        if (found) break;
    }
    EXPECT_TRUE(found);
}

// A via 1500 mm behind and below the root loops the path out and back: a detour.
TEST(ArmReadyViolationsTest, AViaFarBehindAndBelowTheRootIsADetour) {
    suit::SuitType const suit = suit::SuitType::k_light;
    ArmLayout const row = suitArmLayout(suit);
    ArmLayout const layout = withVia(row, {.right = row.root.right,
                                           .forward = row.root.forward - 1500 * mm,
                                           .up = std::max(row.root.up - 1500 * mm, 0 * mm)});
    EXPECT_TRUE(hasKindOn(armReadyViolations(layout, suit), 1, ArmViolationKind::k_long));
}

// The R5 quantities of a path: for each, its 100 steps (degrees for the four directions, mm for
// the two points).
std::array<std::array<double, 100>, 6> readySteps(ArmLayout const& layout, suit::SuitType suit,
                                                  WeaponType w, double side, double pitch) {
    std::array<std::array<double, 100>, 6> steps{};
    ArmReadyPose previous = armLayoutReady(layout, suit, w, side, pitch, 0.0);
    for (int k = 1; k <= 100; ++k) {
        ArmReadyPose const next = armLayoutReady(layout, suit, w, side, pitch, k / 100.0);
        auto const i = static_cast<std::size_t>(k - 1);
        steps[0][i] = angleDeg(directionOf(previous.joint[0], previous.joint[1]),
                               directionOf(next.joint[0], next.joint[1]));
        steps[1][i] = angleDeg(directionOf(previous.joint[1], previous.joint[2]),
                               directionOf(next.joint[1], next.joint[2]));
        steps[2][i] = angleDeg(previous.gun.forward, next.gun.forward);
        steps[3][i] = angleDeg(previous.gun.up, next.gun.up);
        steps[4][i] = distanceMm(previous.gun.center, next.gun.center);
        steps[5][i] = distanceMm(previous.joint[2], next.joint[2]);
        previous = next;
    }
    return steps;
}

// How far the worst step of the path lies above the k_uneven threshold `2 total / 100 + f`
// (positive: uneven).
double unevenMargin(ArmLayout const& layout, suit::SuitType suit, WeaponType w, double side,
                    double pitch) {
    double worst = -1e18;
    std::array<std::array<double, 100>, 6> const steps = readySteps(layout, suit, w, side, pitch);
    for (std::size_t q = 0; q < steps.size(); ++q) {
        double total = 0.0;
        for (double const s : steps[q]) total += s;
        double const f = q < 4 ? 0.5 : 1.0;
        for (double const s : steps[q]) worst = std::max(worst, s - ((2.0 * total / 100.0) + f));
    }
    return worst;
}

// On the looping layout above, k_uneven is reported exactly where a quantity's largest 1/100 step
// exceeds twice its average plus the documented allowance (clear cases only, 1e-6 either side),
// and at least one path is that uneven.
TEST(ArmReadyViolationsTest, UnevenIsReportedWhereAStepExceedsTwiceItsPathsAverage) {
    for (suit::SuitType const suit : {suit::SuitType::k_light, suit::SuitType::k_heavy}) {
        ArmLayout const row = suitArmLayout(suit);
        ArmLayout const layout = withVia(row, {.right = row.root.right,
                                               .forward = row.root.forward - 1500 * mm,
                                               .up = std::max(row.root.up - 1500 * mm, 0 * mm)});
        std::vector<ArmViolation> const v = armReadyViolations(layout, suit);
        int uneven_paths = 0;
        for (double const side : sides(suit)) {
            for (WeaponType const w : armGunSet(suit, side)) {
                for (I32 const p : k_arm_ready_pitches) {
                    double const margin = unevenMargin(layout, suit, w, side, p);
                    bool const reported = std::any_of(v.begin(), v.end(), [&](auto const& x) {
                        return x.side == static_cast<I32>(side) && x.weapon == w &&
                               x.pitch_deg == p && x.kind == ArmViolationKind::k_uneven;
                    });
                    std::string const at = where(suit, w, side, p, 0.0);
                    if (margin > 1e-6) {
                        ++uneven_paths;
                        EXPECT_TRUE(reported) << at << " margin " << margin;
                    }
                    if (margin < -1e-6) EXPECT_FALSE(reported) << at << " margin " << margin;
                }
            }
        }
        EXPECT_GT(uneven_paths, 0) << suit::name(suit);
    }
}

// On the heavy, a via mirrored to the wrong side drives the two guns into each other during the
// lockstep switch.
TEST(ArmReadyViolationsTest, OnTheHeavyAViaMirroredToTheWrongSideMakesTheSwitchingGunsMeet) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    ArmLayout layout = suitArmLayout(suit);
    layout.ready.via_level = mirroredAcrossRight(layout.ready.via_level);
    layout.ready.via_pitch = mirroredAcrossRight(layout.ready.via_pitch);
    ASSERT_NE(layout.ready.via_level.right, 0 * mm);
    EXPECT_TRUE(hasKind(armReadyViolations(layout, suit), ArmViolationKind::k_gun_gun_moving));
}

// The lockstep check covers only pitches -89, 0 and 89, on a suit with both sides.
TEST(ArmReadyViolationsTest, SwitchingGunsAreCheckedOnlyAtTheThreeDocumentedPitches) {
    for (suit::SuitType const suit : k_suits) {
        ArmLayout layout = suitArmLayout(suit);
        layout.ready.via_level = mirroredAcrossRight(layout.ready.via_level);
        for (ArmViolation const& x : armReadyViolations(layout, suit)) {
            if (x.kind != ArmViolationKind::k_gun_gun_moving) continue;
            EXPECT_GT(suit::describe(suit).capacity.large, 0) << suit::name(suit);
            EXPECT_TRUE(x.pitch_deg == -89 || x.pitch_deg == 0 || x.pitch_deg == 89) << x.pitch_deg;
        }
    }
}

// Sorted and unique: one entry per (side, gun, pitch, kind), except the lockstep kind, which the
// header records per clashing pair (obstacle the other gun's index).
TEST(ArmReadyViolationsTest, EveryListIsSortedUniqueOnTheReadyPitchesAndDeterministic) {
    for (suit::SuitType const suit : k_suits) {
        for (ArmLayout const& layout : {suitArmLayout(suit), handMadeReady(suit)}) {
            std::vector<ArmViolation> const v = armReadyViolations(layout, suit);
            EXPECT_TRUE(std::is_sorted(v.begin(), v.end())) << suit::name(suit);
            EXPECT_TRUE(std::adjacent_find(v.begin(), v.end()) == v.end()) << suit::name(suit);
            EXPECT_TRUE(std::adjacent_find(v.begin(), v.end(),
                                           [](auto const& a, auto const& b) {
                                               return a.side == b.side && a.weapon == b.weapon &&
                                                      a.pitch_deg == b.pitch_deg &&
                                                      a.kind == b.kind &&
                                                      a.kind != ArmViolationKind::k_gun_gun_moving;
                                           }) == v.end())
                << suit::name(suit);
            for (ArmViolation const& x : v) {
                EXPECT_TRUE(std::find(k_arm_ready_pitches.begin(), k_arm_ready_pitches.end(),
                                      x.pitch_deg) != k_arm_ready_pitches.end())
                    << x.pitch_deg;
                std::span<WeaponType const> const set = armGunSet(suit, x.side);
                EXPECT_TRUE(std::find(set.begin(), set.end(), x.weapon) != set.end());
            }
            EXPECT_EQ(armReadyViolations(layout, suit), v) << suit::name(suit);
        }
    }
}

// k_uneven's obstacle is the first uneven quantity (0..5 in the documented order) and k_long's is
// 0 when the gun centre's path is the detour, else 1 (clear cases only).
TEST(ArmReadyViolationsTest, UnevenAndLongObstaclesNameTheirQuantity) {
    suit::SuitType const suit = suit::SuitType::k_light;
    ArmLayout const row = suitArmLayout(suit);
    ArmLayout const layout = withVia(row, {.right = row.root.right,
                                           .forward = row.root.forward - 1500 * mm,
                                           .up = std::max(row.root.up - 1500 * mm, 0 * mm)});
    int checked = 0;
    for (ArmViolation const& x : armReadyViolations(layout, suit)) {
        if (x.kind != ArmViolationKind::k_uneven && x.kind != ArmViolationKind::k_long) continue;
        std::array<std::array<double, 100>, 6> const steps =
            readySteps(layout, suit, x.weapon, x.side, x.pitch_deg);
        std::array<double, 6> margin{};
        std::array<double, 6> total{};
        for (std::size_t q = 0; q < 6; ++q) {
            for (double const st : steps[q]) total[q] += st;
            margin[q] = -1e18;
            for (double const st : steps[q]) {
                margin[q] =
                    std::max(margin[q], st - ((2.0 * total[q] / 100.0) + (q < 4 ? 0.5 : 1.0)));
            }
        }
        std::string const at = where(suit, x.weapon, x.side, x.pitch_deg, 0.0);
        if (x.kind == ArmViolationKind::k_uneven) {
            ASSERT_LT(x.obstacle, 6u) << at;
            EXPECT_GT(margin[x.obstacle], -1e-6) << at;
            for (std::size_t q = 0; q < x.obstacle; ++q) EXPECT_LT(margin[q], 1e-6) << at << q;
        } else {
            ASSERT_LT(x.obstacle, 2u) << at;
            ArmLayoutHang const h = armLayoutHang(layout, suit, x.weapon, x.side, x.pitch_deg);
            ArmLayoutDrawn const d = armLayoutDrawn(layout, suit, x.weapon, x.side, x.pitch_deg);
            double const gun_over =
                total[4] - ((2.0 * distanceMm(d.held.center, h.gun.center)) + 200.0);
            if (gun_over > 1e-6) EXPECT_EQ(x.obstacle, 0u) << at;
            if (gun_over < -1e-6) EXPECT_EQ(x.obstacle, 1u) << at;
        }
        ++checked;
    }
    EXPECT_GT(checked, 0);
}

// k_gun_gun_moving names the partner by its index in the other side's gun set, and a clash is
// recorded on both sides or on neither.
TEST(ArmReadyViolationsTest, LockstepClashesNameThePartnerAndAreRecordedOnBothSides) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    ArmLayout layout = suitArmLayout(suit);
    layout.ready.via_level = mirroredAcrossRight(layout.ready.via_level);
    layout.ready.via_pitch = mirroredAcrossRight(layout.ready.via_pitch);
    std::vector<ArmViolation> const v = armReadyViolations(layout, suit);
    int checked = 0;
    for (ArmViolation const& x : v) {
        if (x.kind != ArmViolationKind::k_gun_gun_moving) continue;
        std::span<WeaponType const> const mine = armGunSet(suit, x.side);
        std::span<WeaponType const> const other = armGunSet(suit, -x.side);
        ASSERT_LT(x.obstacle, other.size());
        auto const own =
            static_cast<std::size_t>(std::find(mine.begin(), mine.end(), x.weapon) - mine.begin());
        ArmViolation const mirror{-x.side, other[x.obstacle], x.pitch_deg,
                                  ArmViolationKind::k_gun_gun_moving, own};
        EXPECT_TRUE(std::find(v.begin(), v.end(), mirror) != v.end())
            << where(suit, x.weapon, x.side, x.pitch_deg, 0.0);
        ++checked;
    }
    EXPECT_GT(checked, 0);
}

TEST(ArmReadyViolationCountTest, IsTheListsAssertedCountCappedAtOneAboveTheLimit) {
    for (suit::SuitType const suit : k_suits) {
        ArmLayout const row = suitArmLayout(suit);
        ArmLayout const layout =
            withVia(row, bodyLandmarks(suitGeometry(suit).body_proportions).head_center);
        std::vector<ArmViolation> const v = armReadyViolations(layout, suit);
        auto const n =
            static_cast<std::size_t>(std::count_if(v.begin(), v.end(), [suit](auto const& x) {
                return armReadyViolationAsserted(suit, x);
            }));
        ASSERT_GT(n, 3u) << suit::name(suit);
        for (std::size_t const limit : {std::size_t{0}, std::size_t{3}, n - 1, n, n + 10}) {
            EXPECT_EQ(armReadyViolationCount(layout, suit, limit), std::min(n, limit + 1))
                << suit::name(suit) << " limit " << limit;
        }
    }
}

// --- armReadyViolationAsserted ---

ArmViolation entry(I32 side, WeaponType w, I32 pitch, ArmViolationKind kind) {
    return ArmViolation{.side = side, .weapon = w, .pitch_deg = pitch, .kind = kind, .obstacle = 0};
}

// The light's helmet residual: impaler S and EX S side +1 `k_gun_head` outside the band only.
TEST(ArmReadyViolationAssertedTest, TheLightsImpalerHeadResidualIsExemptOnlyOutsideTheBand) {
    suit::SuitType const light = suit::SuitType::k_light;
    for (WeaponType const w : {WeaponType::k_impaler_s, WeaponType::k_imploder_s}) {
        EXPECT_TRUE(armReadyViolationAsserted(light, entry(1, w, 0, ArmViolationKind::k_gun_head)));
        EXPECT_TRUE(
            armReadyViolationAsserted(light, entry(1, w, 60, ArmViolationKind::k_gun_head)));
        EXPECT_FALSE(
            armReadyViolationAsserted(light, entry(1, w, -89, ArmViolationKind::k_gun_head)));
        EXPECT_FALSE(
            armReadyViolationAsserted(light, entry(1, w, 75, ArmViolationKind::k_gun_head)));
        // Another kind on the same gun follows armViolationAsserted.
        EXPECT_TRUE(armReadyViolationAsserted(light, entry(1, w, -89, ArmViolationKind::k_view)));
        EXPECT_TRUE(
            armReadyViolationAsserted(light, entry(1, w, -89, ArmViolationKind::k_arm_head)));
        // The same entry on the medium is asserted.
        EXPECT_TRUE(armReadyViolationAsserted(suit::SuitType::k_medium,
                                              entry(1, w, -89, ArmViolationKind::k_gun_head)));
    }
    // The same entry on another gun is asserted.
    EXPECT_TRUE(armReadyViolationAsserted(
        light, entry(1, WeaponType::k_railgun, -89, ArmViolationKind::k_gun_head)));
}

// The heavy's large-arm residual: the four impalers' side -1 `k_arm_gun` at every pitch.
TEST(ArmReadyViolationAssertedTest, TheHeavysLargeImpalerArmGunResidualIsExemptOnSideMinusOneOnly) {
    suit::SuitType const heavy = suit::SuitType::k_heavy;
    for (WeaponType const w : {WeaponType::k_impaler_m, WeaponType::k_impaler_l,
                               WeaponType::k_imploder_m, WeaponType::k_imploder_l}) {
        for (I32 const p : {-89, 0, 60, 89}) {
            EXPECT_FALSE(
                armReadyViolationAsserted(heavy, entry(-1, w, p, ArmViolationKind::k_arm_gun)))
                << p;
            EXPECT_EQ(
                armReadyViolationAsserted(heavy, entry(-1, w, p, ArmViolationKind::k_arm_body)),
                armViolationAsserted(entry(-1, w, p, ArmViolationKind::k_arm_body)))
                << p;
            EXPECT_EQ(armReadyViolationAsserted(heavy, entry(1, w, p, ArmViolationKind::k_arm_gun)),
                      armViolationAsserted(entry(1, w, p, ArmViolationKind::k_arm_gun)))
                << p;
        }
    }
    EXPECT_TRUE(armReadyViolationAsserted(
        heavy, entry(-1, WeaponType::k_mortar, 0, ArmViolationKind::k_arm_gun)));
}

// --- the rows: asserted, the residuals logged ---

// A6, measured: every ready violation of a row is logged; one in the set armReadyViolationAsserted
// names (the band, the head and view kinds at every pitch, the ready stage's two measured
// residuals excepted) gets its own line, the rest a count per side and kind. Nothing is asserted
// about the rows.
TEST(ArmReadyPromiseTest, RowsReadyViolationsAreLogged) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<ArmViolation> const v = armReadyViolations(suitArmLayout(suit), suit);
        std::map<std::string, int> by_kind;
        std::size_t asserted = 0;
        for (ArmViolation const& x : v) {
            if (armReadyViolationAsserted(suit, x)) {
                ++asserted;
                std::printf("[measured] arm-ready %s %s obstacle %zu\n",
                            where(suit, x.weapon, x.side, x.pitch_deg, 0.0).c_str(),
                            kindName(x.kind), static_cast<std::size_t>(x.obstacle));
                continue;
            }
            ++by_kind[std::to_string(x.side) + " " + kindName(x.kind)];
        }
        std::string groups;
        for (auto const& [k, n] : by_kind) groups += " [" + k + ": " + std::to_string(n) + "]";
        std::printf("[measured] A6 ready %s: %zu measured;%s\n",
                    std::string(suit::name(suit)).c_str(), v.size() - asserted, groups.c_str());
        RecordProperty(std::string("a6_measured_") + std::string(suit::name(suit)),
                       static_cast<int>(v.size() - asserted));
    }
}

}  // namespace
}  // namespace unbound
