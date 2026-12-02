/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// animation/tube_switch.hpp: the tube legs' pivot rule. `tubePivotOffset` and `tubePivotPoint` as
// their briefs state them; the phase relations of `tubeSwitchPosesAt`'s \detail (pull straight
// back in the stow frame, the pivot waiting, the hand key's frame from `k_tube_turn_end`) on both
// tube legs; the slot lifts as relations; and a medium-suit switch run through `tubeSwitchPoses`.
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
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/tube_layout.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr std::array k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                             suit::SuitType::k_heavy};
constexpr std::array k_slots{StowSlot::k_small, StowSlot::k_medium};
constexpr std::array k_sides{TubeSide::k_right, TubeSide::k_left};
constexpr std::array k_pitches_deg{-60.0, 0.0, 60.0};
constexpr Length k_tol = 0.01 * mm;
constexpr double k_axis_tol = 1e-6;

std::string label(suit::SuitType suit, StowSlot slot, weapon::WeaponType gun) {
    return std::string(suit::name(suit)) + " slot " + std::to_string(static_cast<int>(slot)) +
           " gun " + std::to_string(static_cast<int>(gun));
}

WeaponAim aimAt(PlayerState const& state, double pitch_deg) {
    // The layout state faces +y.
    Vec3<double> const view =
        aimDirFromYawPitch(std::numbers::pi / 2.0, pitch_deg * std::numbers::pi / 180.0);
    return weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
}

double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

void expectNear(Vec3<Length> const& want, Vec3<Length> const& got, Length tol) {
    EXPECT_QUANTITY_NEAR(want.x, got.x, tol);
    EXPECT_QUANTITY_NEAR(want.y, got.y, tol);
    EXPECT_QUANTITY_NEAR(want.z, got.z, tol);
}

void expectSameDir(Vec3<double> const& a, Vec3<double> const& b, double tol) {
    EXPECT_NEAR(a.x, b.x, tol);
    EXPECT_NEAR(a.y, b.y, tol);
    EXPECT_NEAR(a.z, b.z, tol);
}

void expectSameFrame(WeaponBoxPose const& want, WeaponBoxPose const& got, double tol) {
    expectSameDir(want.forward, got.forward, tol);
    expectSameDir(want.up, got.up, tol);
    expectSameDir(want.right, got.right, tol);
}

// The largest angle (radians) any of the three axes turns between `a` and `b`.
double frameTurn(WeaponBoxPose const& a, WeaponBoxPose const& b) {
    double worst = 0.0;
    for (auto const& [u, v] :
         {std::pair{a.forward, b.forward}, std::pair{a.up, b.up}, std::pair{a.right, b.right}}) {
        worst = std::max(worst, std::acos(std::clamp(dot(u, v), -1.0, 1.0)));
    }
    return worst;
}

Vec3<double> rotateAboutZ(Vec3<double> const& v, double a) {
    return {(v.x * std::cos(a)) - (v.y * std::sin(a)), (v.x * std::sin(a)) + (v.y * std::cos(a)),
            v.z};
}

Vec3<double> rotateAboutX(Vec3<double> const& v, double a) {
    return {v.x, (v.y * std::cos(a)) - (v.z * std::sin(a)),
            (v.y * std::sin(a)) + (v.z * std::cos(a))};
}

struct Layout {
    suit::SuitType suit;
    StowSlot stow;
    weapon::WeaponType gun;
    TubeLayoutState state;
};

std::vector<Layout> allLayouts() {
    std::vector<Layout> out;
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            for (weapon::WeaponType const gun : tubeSlotGuns(suit, slot)) {
                std::optional<TubeLayoutState> const l = tubeLayoutState(suit, slot, gun);
                if (l.has_value()) out.push_back({suit, slot, gun, *l});
            }
        }
    }
    return out;
}

// A test box of `gun` in an arbitrary orientation and place, folded extents.
WeaponBoxPose someBox(weapon::WeaponType gun, double yaw, double roll, Vec3<Length> center) {
    WeaponBoxPose b;
    b.forward = rotateAboutZ(rotateAboutX({0.0, 1.0, 0.0}, roll), yaw);
    b.up = rotateAboutZ(rotateAboutX({0.0, 0.0, 1.0}, roll), yaw);
    b.right = cross(b.forward, b.up);
    b.center = center;
    b.half_extents = weaponFrameVec(weaponFoldedHalfExtents(gun));
    return b;
}

// --- tubePivotOffset ---

TEST(TubePivotOffsetTest, IsOneBendRadiusPastTheGripAlongTheBarrelAndTowardTheTop) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            if (!tubeArm(suit, slot, TubeSide::k_right).has_value()) continue;
            for (weapon::WeaponType const gun : tubeSlotGuns(suit, slot)) {
                for (TubeSide const side : k_sides) {
                    SCOPED_TRACE(label(suit, slot, gun) + " side " +
                                 std::to_string(static_cast<int>(side)));
                    MilliMeterI32 const r = tubeArm(suit, slot, side)->radius;
                    FrameOffsetMm const h = weaponFoldedHalfExtents(gun);
                    double const b = tubeBendRadiusMm(r);
                    double const g = mmOf(tubeGraspRight(suit, slot, gun, r));
                    double const sign = side == TubeSide::k_right ? -1.0 : 1.0;
                    Vec3<double> const o = tubePivotOffset(suit, slot, gun, side);
                    EXPECT_NEAR(o.x, g, 1e-9);
                    EXPECT_NEAR(o.y, sign * (mmOf(h.forward) + b), 1e-9);
                    EXPECT_NEAR(o.z, mmOf(h.up) - mmOf(r) + b, 1e-9);
                    ++checked;
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(TubePivotOffsetTest, LeftAndRightDifferOnlyInTheSignOfForward) {
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            if (!tubeArm(suit, slot, TubeSide::k_right).has_value()) continue;
            for (weapon::WeaponType const gun : tubeSlotGuns(suit, slot)) {
                SCOPED_TRACE(label(suit, slot, gun));
                Vec3<double> const r = tubePivotOffset(suit, slot, gun, TubeSide::k_right);
                Vec3<double> const l = tubePivotOffset(suit, slot, gun, TubeSide::k_left);
                EXPECT_DOUBLE_EQ(r.x, l.x);
                EXPECT_DOUBLE_EQ(r.y, -l.y);
                EXPECT_DOUBLE_EQ(r.z, l.z);
            }
        }
    }
}

// --- tubePivotPoint ---

TEST(TubePivotPointTest, IsTheOffsetAlongTheBoxAxesAboutTheFoldedCentre) {
    for (Layout const& c : allLayouts()) {
        SCOPED_TRACE(label(c.suit, c.stow, c.gun));
        WeaponBoxPose const box = someBox(c.gun, 0.7, -0.4, {120.0 * mm, -30.0 * mm, 900.0 * mm});
        for (TubeSide const side : k_sides) {
            Vec3<double> const o = tubePivotOffset(c.suit, c.stow, c.gun, side);
            Vec3<Length> const want = box.center + (box.right * (o.x * mm)) +
                                      (box.forward * (o.y * mm)) + (box.up * (o.z * mm));
            expectNear(want, tubePivotPoint(box, c.suit, c.stow, c.gun, side), k_tol);
        }
    }
}

TEST(TubePivotPointTest, MovesRigidlyWithTheBox) {
    double const turn = 1.1;
    Vec3<Length> const shift{-250.0 * mm, 400.0 * mm, 75.0 * mm};
    for (Layout const& c : allLayouts()) {
        SCOPED_TRACE(label(c.suit, c.stow, c.gun));
        WeaponBoxPose const a = someBox(c.gun, 0.3, 0.2, {10.0 * mm, 20.0 * mm, 1000.0 * mm});
        WeaponBoxPose b = a;
        b.forward = rotateAboutZ(a.forward, turn);
        b.up = rotateAboutZ(a.up, turn);
        b.right = rotateAboutZ(a.right, turn);
        Vec3<double> const c_mm = rotateAboutZ(
            Vec3<double>{a.center.x.numerical_value_in(mm), a.center.y.numerical_value_in(mm),
                         a.center.z.numerical_value_in(mm)},
            turn);
        b.center = Vec3<Length>{c_mm.x * mm, c_mm.y * mm, c_mm.z * mm} + shift;
        for (TubeSide const side : k_sides) {
            Vec3<Length> const pa = tubePivotPoint(a, c.suit, c.stow, c.gun, side);
            Vec3<double> const pa_mm =
                rotateAboutZ(Vec3<double>{pa.x.numerical_value_in(mm), pa.y.numerical_value_in(mm),
                                          pa.z.numerical_value_in(mm)},
                             turn);
            expectNear(Vec3<Length>{pa_mm.x * mm, pa_mm.y * mm, pa_mm.z * mm} + shift,
                       tubePivotPoint(b, c.suit, c.stow, c.gun, side), k_tol);
        }
    }
}

// A box lengthened forward with its rear face kept (as a held, unfolded impaler) has the folded
// box's pivot.
TEST(TubePivotPointTest, OnALongerBoxWithTheSameRearFaceIsTheFoldedBoxsPivot) {
    for (Layout const& c : allLayouts()) {
        SCOPED_TRACE(label(c.suit, c.stow, c.gun));
        WeaponBoxPose const folded = someBox(c.gun, -0.5, 0.9, {0.0 * mm, 0.0 * mm, 800.0 * mm});
        WeaponBoxPose held = folded;
        Length const extra = 90.0 * mm;
        held.half_extents.z = folded.half_extents.z + extra;
        held.center = folded.center + (folded.forward * extra);
        for (TubeSide const side : k_sides) {
            expectNear(tubePivotPoint(folded, c.suit, c.stow, c.gun, side),
                       tubePivotPoint(held, c.suit, c.stow, c.gun, side), k_tol);
        }
    }
}

// --- tubeSwitchPosesAt: the tube legs' phases ---

// The chest bone's forward axis `F` of `torsoSkeletonPose(state, aim.frame, {})`.
Vec3<double> chestForward(PlayerState const& state, WeaponAim const& aim) {
    return torsoSkeletonPose(state, aim.frame, {})
        .bones[static_cast<std::size_t>(Bone::k_chest)]
        .forward;
}

struct Switching {
    PlayerState state;
    AgentPresentation presentation;
};

Switching incomingSwitch(TubeLayoutState const& layout) {
    Switching s{layout.state, {}};
    s.state.live.slots.current = static_cast<std::uint8_t>(layout.slot);
    s.state.live.slots.switched_at = k_now;
    s.presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_melee);
    return s;
}

Switching outgoingSwitch(TubeLayoutState const& layout) {
    Switching s{layout.state, {}};
    s.state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
    s.state.live.slots.switched_at = k_now;
    s.presentation.previous_slot = static_cast<std::uint8_t>(layout.slot);
    return s;
}

// Over the lift share of a tube leg (sampled by `box_at(s)`, `s` the leg share) the box keeps
// `stow`'s frame and its pivot runs monotonically on the segment from the stow box's pivot `lift`
// along `-chest_forward` (the chest bone's `F`); over the hold share the pivot stays at the
// segment's end; from `k_tube_turn_end` the frame is `hand`'s.
template <typename BoxAt, typename PivotOf>
void expectTubeLegPhases(BoxAt const& box_at, PivotOf const& pivot_of, WeaponBoxPose const& stow,
                         WeaponBoxPose const& hand, Length lift,
                         Vec3<double> const& chest_forward) {
    constexpr int k_n = 24;
    Vec3<Length> const p_s = pivot_of(stow);
    Vec3<Length> const seg = chest_forward * (-lift);
    Vec3<Length> const p_l = p_s + seg;
    expectNear(p_l, pivot_of(box_at(k_tube_lift_end)), 0.05 * mm);
    Length along_last = -1.0 * mm;
    for (int i = 0; i <= k_n; ++i) {
        double const s = k_tube_lift_end * i / k_n;
        WeaponBoxPose const b = box_at(s);
        expectSameFrame(stow, b, k_axis_tol);
        Vec3<Length> const d = pivot_of(b) - p_s;
        Length const along = dot(seg, d) / magnitude(seg);
        EXPECT_QUANTITY_NEAR(magnitude(d - (seg * (along / magnitude(seg)))), 0.0 * mm, 0.05 * mm)
            << "s " << s << " on the segment";
        EXPECT_GE(along, along_last - k_tol) << "s " << s;
        EXPECT_LE(along, magnitude(seg) + k_tol) << "s " << s;
        along_last = along;
    }
    for (int i = 1; i < k_n; ++i) {
        double const s = k_tube_lift_end + ((k_tube_arc_start - k_tube_lift_end) * i / k_n);
        expectNear(p_l, pivot_of(box_at(s)), 0.05 * mm);
    }
    for (int i = 0; i <= k_n; ++i) {
        double const s = k_tube_turn_end + ((1.0 - k_tube_turn_end) * i / k_n);
        expectSameFrame(hand, box_at(s), k_axis_tol);
    }
}

TEST(TubeLegPhaseTest, IncomingPullsBackInTheStowFrameWaitsAndTurnsToTheHandOver) {
    int checked = 0;
    for (Layout const& c : allLayouts()) {
        TubeSwitchKeys const keys = *tubeSwitchKeys(c.suit, c.stow, c.gun);
        Switching const s = incomingSwitch(c.state);
        for (double const pitch : k_pitches_deg) {
            SCOPED_TRACE(label(c.suit, c.stow, c.gun) + " pitch " + std::to_string(pitch));
            WeaponAim const aim = aimAt(s.state, pitch);
            auto const box_at = [&](double leg) {
                std::optional<SwitchGunPose> const in =
                    tubeSwitchPosesAt(s.state, aim, std::min(leg, 1.0 - 1e-9) * k_tube_in_end, 1.0,
                                      {}, s.presentation)
                        .incoming;
                EXPECT_TRUE(in.has_value());
                EXPECT_EQ(in->holder, Holder::k_right_tube);
                return in->box;
            };
            auto const pivot_of = [&](WeaponBoxPose const& b) {
                return tubePivotPoint(b, c.suit, c.stow, c.gun, TubeSide::k_right);
            };
            expectTubeLegPhases(box_at, pivot_of, tubeStowPose(s.state, aim, c.state.slot),
                                tubeKeyPose(s.state, aim, c.state.slot, keys.hand_over),
                                MilliMeterF64{keys.lift}, chestForward(s.state, aim));
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

// The outgoing tube leg is the incoming's mirror run backward: leg share `s = 1 - (p_out -
// k_hand_back_end) / (1 - k_hand_back_end)`, the left pivot, `hand_back` in place of `hand_over`.
TEST(TubeLegPhaseTest, OutgoingTurnsFromTheHandBackWaitsAndPushesOntoTheStow) {
    int checked = 0;
    for (Layout const& c : allLayouts()) {
        TubeSwitchKeys const keys = *tubeSwitchKeys(c.suit, c.stow, c.gun);
        Switching const s = outgoingSwitch(c.state);
        for (double const pitch : k_pitches_deg) {
            SCOPED_TRACE(label(c.suit, c.stow, c.gun) + " pitch " + std::to_string(pitch));
            WeaponAim const aim = aimAt(s.state, pitch);
            auto const box_at = [&](double leg) {
                double const p = std::min(1.0 - 1e-9, 1.0 - (leg * (1.0 - k_hand_back_end)));
                std::optional<SwitchGunPose> const out =
                    tubeSwitchPosesAt(s.state, aim, 1.0, p, {}, s.presentation).outgoing;
                EXPECT_TRUE(out.has_value());
                EXPECT_EQ(out->holder, Holder::k_left_tube);
                return out->box;
            };
            auto const pivot_of = [&](WeaponBoxPose const& b) {
                return tubePivotPoint(b, c.suit, c.stow, c.gun, TubeSide::k_left);
            };
            expectTubeLegPhases(box_at, pivot_of, tubeStowPose(s.state, aim, c.state.slot),
                                tubeKeyPose(s.state, aim, c.state.slot, keys.hand_back),
                                MilliMeterF64{keys.lift}, chestForward(s.state, aim));
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

// The frame is continuous on both tube legs: no axis turns by more than a small angle between
// samples 0.05 ms apart (a flip or a jump would turn by up to pi).
TEST(TubeLegPhaseTest, TheFrameTurnsContinuouslyOnBothTubeLegs) {
    constexpr double k_step_ms = 0.05;
    constexpr double k_max_turn_rad = 0.02;
    for (Layout const& c : allLayouts()) {
        double const d_ms = toNanos(suit::describe(c.suit).slot_switch_duration) / 1e6;
        double const dp = k_step_ms / d_ms;
        for (double const pitch : k_pitches_deg) {
            SCOPED_TRACE(label(c.suit, c.stow, c.gun) + " pitch " + std::to_string(pitch));
            Switching const in = incomingSwitch(c.state);
            WeaponAim const aim = aimAt(in.state, pitch);
            double worst = 0.0;
            std::optional<WeaponBoxPose> last;
            for (double p = 0.0; p < k_tube_in_end; p += dp) {
                WeaponBoxPose const b =
                    tubeSwitchPosesAt(in.state, aim, p, 1.0, {}, in.presentation).incoming->box;
                if (last) worst = std::max(worst, frameTurn(*last, b));
                last = b;
            }
            EXPECT_LE(worst, k_max_turn_rad) << "incoming";
            Switching const out = outgoingSwitch(c.state);
            worst = 0.0;
            last.reset();
            for (double p = k_hand_back_end; p < 1.0; p += dp) {
                WeaponBoxPose const b =
                    tubeSwitchPosesAt(out.state, aim, 1.0, p, {}, out.presentation).outgoing->box;
                if (last) worst = std::max(worst, frameTurn(*last, b));
                last = b;
            }
            EXPECT_LE(worst, k_max_turn_rad) << "outgoing";
        }
    }
}

// The incoming hand leg is the straight segment from the `hand_over` box's anchor (rear-face
// centre) to the firing box's anchor, run monotonically.
TEST(TubeHandLegTest, TheIncomingHandLegIsTheSegmentFromTheHandOverAnchorToTheFiringAnchor) {
    constexpr int k_n = 32;
    auto const anchor = [](WeaponBoxPose const& b) {
        return b.center - (b.forward * b.half_extents.z);
    };
    for (Layout const& c : allLayouts()) {
        TubeSwitchKeys const keys = *tubeSwitchKeys(c.suit, c.stow, c.gun);
        Switching const s = incomingSwitch(c.state);
        for (double const pitch : k_pitches_deg) {
            SCOPED_TRACE(label(c.suit, c.stow, c.gun) + " pitch " + std::to_string(pitch));
            WeaponAim const aim = aimAt(s.state, pitch);
            Vec3<Length> const a = anchor(tubeKeyPose(s.state, aim, c.state.slot, keys.hand_over));
            Vec3<Length> const b = anchor(firingWeaponPose(s.state, aim, c.state.slot));
            Vec3<Length> const seg = b - a;
            Length const len = magnitude(seg);
            ASSERT_GT(len, 1.0 * mm);
            Length along_last = -1.0 * mm;
            for (int i = 0; i < k_n; ++i) {
                double const p = k_tube_in_end + ((1.0 - k_tube_in_end) * i / k_n);
                std::optional<SwitchGunPose> const in =
                    tubeSwitchPosesAt(s.state, aim, p, 1.0, {}, s.presentation).incoming;
                ASSERT_TRUE(in.has_value());
                Vec3<Length> const d = anchor(in->box) - a;
                Length const along = dot(seg, d) / len;
                EXPECT_QUANTITY_NEAR(magnitude(d - (seg * (along / len))), 0.0 * mm, 0.05 * mm)
                    << "p " << p << " on the segment";
                EXPECT_GE(along, along_last - k_tol) << "p " << p;
                EXPECT_LE(along, len + k_tol) << "p " << p;
                along_last = along;
            }
        }
    }
}

// --- tubeSwitchKeys: lift ---

TEST(TubeSwitchKeysLiftTest, IsTheSlotRowsLift) {
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            auto const& row = k_tube_rows[static_cast<std::size_t>(suit)];
            if (!row.slots[static_cast<std::size_t>(slot)].has_value()) continue;
            for (weapon::WeaponType const gun : tubeSlotGuns(suit, slot)) {
                SCOPED_TRACE(label(suit, slot, gun));
                EXPECT_EQ(tubeSwitchKeys(suit, slot, gun)->lift,
                          row.slots[static_cast<std::size_t>(slot)]->lift);
            }
        }
    }
}

bool isMain(ThrusterRole role) {
    return role == ThrusterRole::k_main_lower || role == ThrusterRole::k_main_upper ||
           role == ThrusterRole::k_main_lower_outer || role == ThrusterRole::k_main_rear;
}

// The small slot's lift pulls every stowed gun's pack-side face behind the main cluster's rear
// edge (every main orb's most rearward point) by at least the gun inflation.
TEST(TubeSwitchKeysLiftTest, TheSmallLiftPullsEveryGunBehindTheMainOrbs) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        MilliMeterF64 rear_edge{1e9 * mm};
        int mains = 0;
        for (ThrusterGeometry const& t : suitThrusters(suit)) {
            if (!isMain(t.role)) continue;
            rear_edge = std::min(rear_edge, MilliMeterF64{t.center.forward - t.radius});
            ++mains;
        }
        ASSERT_GT(mains, 0);
        for (weapon::WeaponType const gun : tubeSlotGuns(suit, StowSlot::k_small)) {
            SCOPED_TRACE(static_cast<int>(gun));
            TubeSwitchKeys const k = *tubeSwitchKeys(suit, StowSlot::k_small, gun);
            MilliMeterF64 const face{k.stow.anchor.forward + stowHalfDepth(gun) - k.lift};
            EXPECT_LE(face, rear_edge - (k_tube_gun_inflation_mm * mm));
        }
    }
}

// The medium slot's lift is at least the small slot's and clears the small stow's depth.
TEST(TubeSwitchKeysLiftTest, TheMediumLiftIsAtLeastTheSmallsAndClearsTheSmallStow) {
    for (suit::SuitType const suit : k_suits) {
        auto const& row = k_tube_rows[static_cast<std::size_t>(suit)];
        auto const& medium = row.slots[static_cast<std::size_t>(StowSlot::k_medium)];
        if (!medium.has_value()) continue;
        SCOPED_TRACE(suit::name(suit));
        MilliMeterI32 const small_lift =
            row.slots[static_cast<std::size_t>(StowSlot::k_small)]->lift;
        MilliMeterI32 deepest = 0 * mm;
        for (weapon::WeaponType const gun : tubeSlotGuns(suit, StowSlot::k_small)) {
            deepest = std::max(deepest, stowHalfDepth(gun));
        }
        EXPECT_GE(medium->lift, small_lift);
        EXPECT_GE(medium->lift, (2 * deepest) + k_stow_gap);
    }
}

// --- Smoke: a medium-suit switch from the small slot's gun to the medium slot's ---

TEST(TubePivotSmokeTest, AMediumSwitchPullsTurnsHandsBackAndStowsOnTheTimeline) {
    suit::SuitType const suit = suit::SuitType::k_medium;
    weapon::WeaponType const gun = tubeSlotGuns(suit, StowSlot::k_medium).back();
    TubeLayoutState const layout = *tubeLayoutState(suit, StowSlot::k_medium, gun);
    InventorySlot small_slot = InventorySlot::k_melee;
    for (std::uint8_t i = 1; i <= 4; ++i) {
        if (tubeSlotOf(layout.state, static_cast<InventorySlot>(i)) == StowSlot::k_small) {
            small_slot = static_cast<InventorySlot>(i);
        }
    }
    ASSERT_NE(small_slot, InventorySlot::k_melee);
    weapon::WeaponType const small_gun =
        layout.state.spawn.loadout.weapons[static_cast<std::size_t>(small_slot)];
    PlayerState state = layout.state;
    state.live.slots.current = static_cast<std::uint8_t>(layout.slot);
    state.live.slots.switched_at = k_now;
    AgentPresentation presentation;
    presentation.previous_slot = static_cast<std::uint8_t>(small_slot);
    WeaponAim const aim = aimAt(state, 0.0);
    std::int64_t const d_ns = toNanos(suit::describe(suit).slot_switch_duration);
    ASSERT_EQ(d_ns, 150'000'000);
    WeaponBoxPose const stow_in = tubeStowPose(state, aim, layout.slot);
    WeaponBoxPose const stow_out = tubeStowPose(state, aim, small_slot);
    WeaponBoxPose const hand_back = tubeKeyPose(
        state, aim, small_slot, tubeSwitchKeys(suit, StowSlot::k_small, small_gun)->hand_back);
    WeaponBoxPose const hand_over = tubeKeyPose(
        state, aim, layout.slot, tubeSwitchKeys(suit, StowSlot::k_medium, gun)->hand_over);
    for (int ms = 0; ms < 150; ++ms) {
        SCOPED_TRACE(ms);
        TubeSwitchPoses const p = tubeSwitchPoses(
            state, aim, k_now + (static_cast<std::int64_t>(ms) * 1'000'000) * ns, {}, presentation);
        ASSERT_TRUE(p.incoming.has_value());
        ASSERT_TRUE(p.outgoing.has_value());
        if (ms <= 11) expectSameFrame(stow_in, p.incoming->box, k_axis_tol);
        if (ms >= 30 && ms < 65) {
            expectSameFrame(hand_over, p.incoming->box, k_axis_tol);  // barrel down
        }
        if (ms == 85) {
            expectNear(hand_back.center, p.outgoing->box.center, k_tol);
            expectSameFrame(hand_back, p.outgoing->box, k_axis_tol);
        }
    }
    // At 150 ms the switch is over; just before, the outgoing gun is on its stow.
    TubeSwitchPoses const end =
        tubeSwitchPoses(state, aim, k_now + (d_ns - 1) * ns, {}, presentation);
    ASSERT_TRUE(end.outgoing.has_value());
    expectNear(stow_out.center, end.outgoing->box.center, 0.1 * mm);
    expectSameFrame(stow_out, end.outgoing->box, 1e-4);
    TubeSwitchPoses const done = tubeSwitchPoses(state, aim, k_now + d_ns * ns, {}, presentation);
    EXPECT_FALSE(done.outgoing.has_value());
    EXPECT_FALSE(done.incoming.has_value());
}

}  // namespace
}  // namespace unbound
