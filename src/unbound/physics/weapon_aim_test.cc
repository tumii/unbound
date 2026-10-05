// The aim model of physics/weapon_pose.hpp (effectiveAimTarget, weaponAim, weaponAimOf,
// roundDirection, the firing pose built on them, muzzlePoint for two-muzzle
// weapons) and the launch bases of physics/action_gate.hpp that place spawns on it
// (PLAN-weapon-muzzle-alignment).
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/agent_input.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

// Exact modulo double rounding across a unit conversion.
constexpr MilliMeterF64 k_tol = 1e-6 * mm;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

double const k_quarter_pi = std::numbers::pi_v<double> / 4.0;
// Close enough to vertical to fall into aimBasis' near-vertical band, still a valid view pitch.
double const k_near_vertical = std::numbers::pi_v<double> / 2.0 - 0.001;

PlayerState agent(suit::SuitType suit, double yaw, double pitch) {
    PlayerState state;
    state.agent_id = 3;
    state.suit_type = suit;
    state.loadout.weapons = defaultLoadout(suit).weapons;
    state.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 400 * mm};
    state.body.velocity = Vec3<ExactSpeed>{1500 * (mm / s), -200 * (mm / s), 300 * (mm / s)};
    state.look.view_yaw = yawToQuantum(yaw);
    state.look.view_pitch = pitchToQuantum(pitch);
    return state;
}

void holdIn(PlayerState& state, InventorySlot slot, WeaponType w) {
    state.loadout.weapons[static_cast<std::size_t>(slot)] = w;
    state.slots.current = static_cast<std::uint8_t>(slot);
}

Vec3Point<ExactLength> roundedPoint(Vec3<Length> const& p) {
    return Vec3Point<ExactLength>{std::llround(p.x.numerical_value_in(mm)) * mm,
                                  std::llround(p.y.numerical_value_in(mm)) * mm,
                                  std::llround(p.z.numerical_value_in(mm)) * mm};
}

void expectPointNear(Vec3<Length> const& expected, Vec3<Length> const& actual,
                     MilliMeterF64 tol = k_tol) {
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, tol);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, tol);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, tol);
}

void expectDirNear(Vec3<double> const& expected, Vec3<double> const& actual, double tol = 1e-12) {
    EXPECT_NEAR(expected.x, actual.x, tol);
    EXPECT_NEAR(expected.y, actual.y, tol);
    EXPECT_NEAR(expected.z, actual.z, tol);
}

void expectDirEq(Vec3<double> const& expected, Vec3<double> const& actual) {
    EXPECT_EQ(expected.x, actual.x);
    EXPECT_EQ(expected.y, actual.y);
    EXPECT_EQ(expected.z, actual.z);
}

// Distance from `point` to the ray from `origin` along unit `dir`.
Length distanceFromLine(Vec3<Length> const& origin, Vec3<double> const& dir,
                        Vec3<Length> const& point) {
    Vec3<Length> const d = point - origin;
    return magnitude(d - dir * dot(d, dir));
}

// --- effectiveAimTarget ---

TEST(EffectiveAimTargetTest, APresentAimPointIsReturnedUnchanged) {
    PlayerState const state = agent(suit::SuitType::k_medium, 0.4, 0.2);
    Vec3Point<ExactLength> const point{-3 * mm, 123'456 * mm, -789 * mm};
    Vec3Point<ExactLength> const got = effectiveAimTarget(state, point);
    EXPECT_EQ(got.x, point.x);
    EXPECT_EQ(got.y, point.y);
    EXPECT_EQ(got.z, point.z);
}

TEST(EffectiveAimTargetTest, WithoutAnAimPointItLiesOnTheViewRayFromTheEyeAtTheViewDistance) {
    for (double const pitch : {0.0, k_quarter_pi, -k_quarter_pi}) {
        PlayerState const state = agent(suit::SuitType::k_light, 2.3, pitch);
        Vec3<Length> const target = toLength(effectiveAimTarget(state, std::nullopt));
        Vec3<Length> const eye = eyePoint(state);
        Vec3<double> const view = aimDirFromViewAngles(state);
        SCOPED_TRACE(pitch);
        EXPECT_QUANTITY_NEAR(k_view_aim_distance_mm, magnitude(target - eye), 1.0 * mm);
        EXPECT_QUANTITY_NEAR(0.0 * mm, distanceFromLine(eye, view, target), 1.0 * mm);
        EXPECT_GT(dot(target - eye, view), 0.0 * mm);
    }
}

// --- weaponAim ---

TEST(WeaponAimTest, AFarTargetAimsTheFrameFromTheEyeAndKeepsTheTarget) {
    PlayerState const state = agent(suit::SuitType::k_heavy, 0.0, 0.0);
    Vec3<Length> const target =
        eyePoint(state) + Vec3<Length>{20'000.0 * mm, -3000.0 * mm, 800.0 * mm};
    Vec3<double> const view{1.0, 0.0, 0.0};
    WeaponAim const aim = weaponAim(state, target, view);
    expectDirNear(normalized(target - eyePoint(state)), aim.frame);
    EXPECT_NEAR(magnitude(aim.frame), 1.0, 1e-12);
    expectPointNear(target, aim.target);
}

TEST(WeaponAimTest, ATargetBehindTheEyeStillDefinesTheFrameIndependentOfTheView) {
    PlayerState const state = agent(suit::SuitType::k_medium, 0.0, 0.0);
    Vec3<Length> const target = eyePoint(state) + Vec3<Length>{-4000.0 * mm, 500.0 * mm, 0.0 * mm};
    WeaponAim const a = weaponAim(state, target, Vec3<double>{1.0, 0.0, 0.0});
    WeaponAim const b = weaponAim(state, target, Vec3<double>{0.0, 1.0, 0.0});
    expectDirNear(normalized(target - eyePoint(state)), a.frame);
    expectDirEq(a.frame, b.frame);
}

TEST(WeaponAimTest, ATargetWithinOrExactlyAtTheThresholdOfTheEyeUsesTheViewExactly) {
    PlayerState const state = agent(suit::SuitType::k_light, 0.0, 0.0);
    Vec3<double> const view = normalized(Vec3<double>{0.3, -0.4, 0.5});
    Vec3<Length> const eye = eyePoint(state);
    for (Vec3<Length> const& offset :
         {Vec3<Length>{0.0 * mm, 0.0 * mm, 0.0 * mm}, Vec3<Length>{3.0 * mm, 0.0 * mm, 0.0 * mm},
          Vec3<Length>{0.0 * mm, 0.0 * mm, k_degenerate_aim_from_spawn_mm}}) {
        WeaponAim const aim = weaponAim(state, eye + offset, view);
        expectDirEq(view, aim.frame);
    }
}

TEST(WeaponAimTest, JustBeyondTheThresholdTheFrameIsTheEyeToTargetDirection) {
    PlayerState const state = agent(suit::SuitType::k_light, 0.0, 0.0);
    Vec3<double> const view{1.0, 0.0, 0.0};
    Vec3<Length> const target =
        eyePoint(state) +
        Vec3<Length>{0.0 * mm, k_degenerate_aim_from_spawn_mm + 0.5 * mm, 0.0 * mm};
    WeaponAim const aim = weaponAim(state, target, view);
    expectDirNear(Vec3<double>{0.0, 1.0, 0.0}, aim.frame);
}

TEST(WeaponAimTest, ATargetOnTheEyeRayAimsAlongTheView) {
    for (double const pitch : {0.0, k_quarter_pi, -k_quarter_pi}) {
        PlayerState const state = agent(suit::SuitType::k_medium, 1.1, pitch);
        Vec3<double> const view = aimDirFromViewAngles(state);
        for (MilliMeterF64 const d : {2000.0 * mm, 10'000.0 * mm, k_view_aim_distance_mm}) {
            WeaponAim const aim = weaponAim(state, eyePoint(state) + view * d, view);
            expectDirNear(view, aim.frame, 1e-9);
        }
    }
}

TEST(WeaponAimTest, TranslatingBodyAndTargetTogetherLeavesTheFrameUnchanged) {
    PlayerState const state = agent(suit::SuitType::k_heavy, 0.0, 0.0);
    Vec3<double> const view{1.0, 0.0, 0.0};
    Vec3<Length> const target =
        eyePoint(state) + Vec3<Length>{7000.0 * mm, 2500.0 * mm, -900.0 * mm};
    PlayerState moved = state;
    moved.body.position = Vec3Point<ExactLength>{state.body.position.x + 40'000 * mm,
                                                 state.body.position.y - 13'000 * mm,
                                                 state.body.position.z + 6000 * mm};
    Vec3<Length> const shift{40'000.0 * mm, -13'000.0 * mm, 6000.0 * mm};
    expectDirNear(weaponAim(state, target, view).frame,
                  weaponAim(moved, target + shift, view).frame, 1e-9);
}

// --- weaponAim: the steep band (PLAN-steady-aim-frame) ---

double const k_deg = std::numbers::pi_v<double> / 180.0;

// The eye-to-target offset of azimuth `azimuth` and elevation `elevation` (radians), `dist` long.
Vec3<Length> offsetAt(double azimuth, double elevation, MilliMeterF64 dist = 6000.0 * mm) {
    return aimDirFromYawPitch(azimuth, elevation) * dist;
}

// Horizontal heading of a direction with a non-degenerate horizontal component.
double headingOf(Vec3<double> const& dir) { return std::atan2(dir.y, dir.x); }

TEST(WeaponAimSteepTest, AModerateTargetOffTheViewRayAimsAtTheTargetNotTheYaw) {
    // Third-person parallax: targets off the view yaw, up to the band start, aim straight at the
    // target bit for bit, independent of the view yaw and view_dir.
    PlayerState state = agent(suit::SuitType::k_medium, 0.7, -0.2);
    double const a_v = yawFromQuantum(state.look.view_yaw);
    Vec3<double> const view = aimDirFromViewAngles(state);
    PlayerState turned = state;
    turned.look.view_yaw = yawToQuantum(a_v + 2.0);
    std::vector<double> elevations{k_aim_frame_blend_start - 1e-6,
                                   -(k_aim_frame_blend_start - 1e-6)};
    for (double e = -74.5; e <= 74.5; e += 7.45) elevations.push_back(e * k_deg);
    for (double const el : elevations) {
        for (double const off_deg : {40.0, 135.0, -100.0}) {
            Vec3<Length> const target = eyePoint(state) + offsetAt(a_v + off_deg * k_deg, el);
            WeaponAim const aim = weaponAim(state, target, view);
            SCOPED_TRACE(std::to_string(el) + " " + std::to_string(off_deg));
            expectDirEq(normalized(target - eyePoint(state)), aim.frame);
            expectDirEq(aim.frame, weaponAim(turned, target, Vec3<double>{0.0, 1.0, 0.0}).frame);
        }
    }
}

TEST(WeaponAimSteepTest, MidBandTheHeadingIsHalfwayFromTheTargetAzimuthToTheYaw) {
    PlayerState const state = agent(suit::SuitType::k_light, 1.3, 0.0);
    double const a_v = yawFromQuantum(state.look.view_yaw);
    double const mid = 0.5 * (k_aim_frame_blend_start + k_aim_frame_blend_end);
    for (double const sign : {1.0, -1.0}) {
        double const a_t = a_v + 30.0 * k_deg;
        Vec3<Length> const target = eyePoint(state) + offsetAt(a_t, sign * mid);
        WeaponAim const aim = weaponAim(state, target, aimDirFromViewAngles(state));
        SCOPED_TRACE(sign);
        // smoothstep(1/2) = 1/2: halfway along the arc, elevation unchanged.
        expectDirNear(aimDirFromYawPitch(a_v + 15.0 * k_deg, sign * mid), aim.frame, 1e-9);
        EXPECT_NEAR(magnitude(aim.frame), 1.0, 1e-12);
    }
}

TEST(WeaponAimSteepTest, TheBlendTurnsTowardTheViewYawAlongTheShorterArc) {
    PlayerState const state = agent(suit::SuitType::k_heavy, 0.2, 0.0);
    double const a_v = yawFromQuantum(state.look.view_yaw);
    double const mid = 0.5 * (k_aim_frame_blend_start + k_aim_frame_blend_end);
    // Target offset from the view yaw -> expected heading offset at w = 1/2, turned toward the view
    // yaw along the shorter arc.
    for (auto const [off_deg, expected_off_deg] :
         {std::array<double, 2>{-60.0, -30.0}, std::array<double, 2>{170.0, 85.0},
          std::array<double, 2>{200.0, -80.0}, std::array<double, 2>{-120.0, -60.0}}) {
        Vec3<Length> const target = eyePoint(state) + offsetAt(a_v + off_deg * k_deg, mid);
        WeaponAim const aim = weaponAim(state, target, aimDirFromViewAngles(state));
        SCOPED_TRACE(off_deg);
        expectDirNear(aimDirFromYawPitch(a_v + expected_off_deg * k_deg, mid), aim.frame, 1e-9);
    }
}

TEST(WeaponAimSteepTest, FromTheBandEndTheHeadingIsTheViewYaw) {
    PlayerState const state = agent(suit::SuitType::k_medium, 4.0, 0.3);
    double const a_v = yawFromQuantum(state.look.view_yaw);
    for (double const el : {k_aim_frame_blend_end, 87.0 * k_deg, -87.0 * k_deg}) {
        for (double const off_deg : {120.0, -45.0, -170.0}) {
            Vec3<Length> const target = eyePoint(state) + offsetAt(a_v + off_deg * k_deg, el);
            WeaponAim const aim = weaponAim(state, target, aimDirFromViewAngles(state));
            SCOPED_TRACE(std::to_string(el) + " " + std::to_string(off_deg));
            EXPECT_NEAR(std::remainder(headingOf(aim.frame) - a_v, 2.0 * std::numbers::pi), 0.0,
                        1e-9);
        }
    }
}

TEST(WeaponAimSteepTest, JustEitherSideOfDirectlyBehindTheYawTheBlendTurnsOppositeWays) {
    // The one documented discontinuity: a steep target exactly behind the view yaw. Mid-band, a
    // target a hair to either side turns (almost) a quarter turn toward the yaw along its own
    // shorter arc, so the two land on opposite sides of the yaw.
    PlayerState const state = agent(suit::SuitType::k_light, 0.8, 0.0);
    double const a_v = yawFromQuantum(state.look.view_yaw);
    double const pi = std::numbers::pi_v<double>;
    double const mid = 0.5 * (k_aim_frame_blend_start + k_aim_frame_blend_end);
    double const hair = 1e-4;
    for (double const sign : {1.0, -1.0}) {
        Vec3<Length> const target = eyePoint(state) + offsetAt(a_v + pi + sign * hair, mid);
        WeaponAim const aim = weaponAim(state, target, aimDirFromViewAngles(state));
        SCOPED_TRACE(sign);
        expectDirNear(aimDirFromYawPitch(a_v - sign * (pi / 2.0 - hair / 2.0), mid), aim.frame,
                      1e-9);
    }
}

TEST(WeaponAimSteepTest, ATargetBelowTheEyeAimsAlongTheViewYawForEveryYaw) {
    // Criterion 1: straight below the eye, and 1 mm beside it in each world direction.
    for (int q = 0; q < 65536; q += 97) {
        PlayerState state = agent(suit::SuitType::k_medium, 0.0, -1.0);
        state.look.view_yaw = static_cast<std::uint16_t>(q);
        double const a_v = yawFromQuantum(state.look.view_yaw);
        Vec3<double> const yaw_dir{std::cos(a_v), std::sin(a_v), 0.0};
        Vec3<Length> const below = eyePoint(state) + Vec3<Length>{0.0 * mm, 0.0 * mm, -1500.0 * mm};
        SCOPED_TRACE(q);
        for (Vec3<Length> const& beside : {Vec3<Length>{0.0 * mm, 0.0 * mm, 0.0 * mm},
                                           Vec3<Length>{1.0 * mm, 0.0 * mm, 0.0 * mm},
                                           Vec3<Length>{-1.0 * mm, 0.0 * mm, 0.0 * mm},
                                           Vec3<Length>{0.0 * mm, 1.0 * mm, 0.0 * mm},
                                           Vec3<Length>{0.0 * mm, -1.0 * mm, 0.0 * mm}}) {
            Vec3<double> const frame =
                weaponAim(state, below + beside, Vec3<double>{1.0, 0.0, 0.0}).frame;
            expectDirNear(yaw_dir, detail::headingBasis(frame).horizontal, 1e-9);
        }
    }
}

TEST(WeaponAimSteepTest, AFineElevationSweepThroughTheBandNeverJumps) {
    // Criterion 2b: 0.01 deg elevation steps from 70 to 89.5 deg change the frame by < 0.05 deg,
    // for targets away from the line directly behind the view yaw.
    PlayerState const state = agent(suit::SuitType::k_heavy, 1.1, 0.0);
    double const a_v = yawFromQuantum(state.look.view_yaw);
    for (double const off_deg : {0.0, 40.0, -70.0, 140.0, 170.0, -170.0}) {
        for (double const sign : {1.0, -1.0}) {
            Vec3<double> prev{};
            bool have_prev = false;
            for (int i = 0; i <= 1950; ++i) {
                double const el = sign * (70.0 + 0.01 * i) * k_deg;
                Vec3<double> const frame =
                    weaponAim(state, eyePoint(state) + offsetAt(a_v + off_deg * k_deg, el),
                              Vec3<double>{1.0, 0.0, 0.0})
                        .frame;
                if (have_prev) {
                    double const step = std::acos(std::clamp(dot(prev, frame), -1.0, 1.0)) / k_deg;
                    EXPECT_LT(step, 0.05) << off_deg << " " << sign << " step " << i;
                }
                prev = frame;
                have_prev = true;
            }
        }
    }
}

TEST(WeaponAimSteepTest, StraightAboveOrBelowAimsAtTheViewYawAtTheElevationCap) {
    PlayerState const state = agent(suit::SuitType::k_light, 2.5, -0.4);
    double const a_v = yawFromQuantum(state.look.view_yaw);
    for (double const sign : {1.0, -1.0}) {
        Vec3<Length> const target =
            eyePoint(state) + Vec3<Length>{0.0 * mm, 0.0 * mm, sign * 4000.0 * mm};
        WeaponAim const aim = weaponAim(state, target, Vec3<double>{1.0, 0.0, 0.0});
        SCOPED_TRACE(sign);
        expectDirNear(aimDirFromYawPitch(a_v, sign * k_aim_frame_max_elevation), aim.frame, 1e-12);
        expectPointNear(target, aim.target, 0.0 * mm);
    }
}

TEST(WeaponAimSteepTest, TheElevationNeverExceedsTheCap) {
    PlayerState const state = agent(suit::SuitType::k_heavy, 0.0, 0.0);
    for (double const el : {80.0 * k_deg, 88.0 * k_deg, 89.5 * k_deg, -89.9 * k_deg}) {
        Vec3<Length> const target = eyePoint(state) + offsetAt(1.0, el);
        WeaponAim const aim = weaponAim(state, target, aimDirFromViewAngles(state));
        SCOPED_TRACE(el);
        EXPECT_LE(std::abs(std::asin(aim.frame.z)), k_aim_frame_max_elevation + 1e-12);
        EXPECT_NEAR(magnitude(aim.frame), 1.0, 1e-12);
    }
}

TEST(WeaponAimSteepTest, TheFrameIsContinuousAcrossBothBandEdges) {
    PlayerState const state = agent(suit::SuitType::k_medium, 0.9, 0.0);
    double const a_t = yawFromQuantum(state.look.view_yaw) + 50.0 * k_deg;
    double const eps = 1e-7;
    for (double const edge : {k_aim_frame_blend_start, k_aim_frame_blend_end}) {
        for (double const sign : {1.0, -1.0}) {
            WeaponAim const below =
                weaponAim(state, eyePoint(state) + offsetAt(a_t, sign * (edge - eps)),
                          Vec3<double>{1.0, 0.0, 0.0});
            WeaponAim const above =
                weaponAim(state, eyePoint(state) + offsetAt(a_t, sign * (edge + eps)),
                          Vec3<double>{1.0, 0.0, 0.0});
            SCOPED_TRACE(std::to_string(edge) + " " + std::to_string(sign));
            EXPECT_LT(magnitude(above.frame - below.frame), 1e-5);
        }
    }
}

TEST(WeaponAimSteepTest, TranslatingBodyAndASteepTargetTogetherLeavesTheFrameUnchanged) {
    PlayerState const state = agent(suit::SuitType::k_light, 3.0, 0.0);
    double const a_t = yawFromQuantum(state.look.view_yaw) - 70.0 * k_deg;
    Vec3<double> const view = aimDirFromViewAngles(state);
    PlayerState moved = state;
    moved.body.position = Vec3Point<ExactLength>{state.body.position.x - 25'000 * mm,
                                                 state.body.position.y + 8000 * mm,
                                                 state.body.position.z + 3000 * mm};
    Vec3<Length> const shift{-25'000.0 * mm, 8000.0 * mm, 3000.0 * mm};
    for (double const el : {80.0 * k_deg, -88.0 * k_deg}) {
        Vec3<Length> const target = eyePoint(state) + offsetAt(a_t, el);
        expectDirNear(weaponAim(state, target, view).frame,
                      weaponAim(moved, target + shift, view).frame, 1e-9);
    }
}

TEST(WeaponAimSteepTest, OnTheViewRayOnlyTheElevationCapChangesTheFrame) {
    // First person: the target on the view ray has the view yaw as its azimuth.
    for (double const pitch : {80.0 * k_deg, -88.0 * k_deg, std::numbers::pi_v<double> / 2.0}) {
        PlayerState const state = agent(suit::SuitType::k_medium, 1.9, pitch);
        Vec3<double> const view = aimDirFromViewAngles(state);
        WeaponAim const aim = weaponAim(state, eyePoint(state) + view * (5000.0 * mm), view);
        double const capped = std::clamp(pitchFromQuantum(state.look.view_pitch),
                                         -k_aim_frame_max_elevation, k_aim_frame_max_elevation);
        SCOPED_TRACE(pitch);
        expectDirNear(aimDirFromYawPitch(yawFromQuantum(state.look.view_yaw), capped), aim.frame,
                      1e-9);
    }
}

TEST(WeaponAimSteepTest, ASteepTargetIsStoredAndRoundsStillFlyThroughIt) {
    PlayerState const state = agent(suit::SuitType::k_heavy, 0.4, -1.4);
    Vec3<Length> const eye = eyePoint(state);
    Vec3<Length> const target = eye + offsetAt(2.0, -86.0 * k_deg, 3000.0 * mm);
    WeaponAim const aim = weaponAim(state, target, aimDirFromViewAngles(state));
    expectPointNear(target, aim.target, 0.0 * mm);
    // A spawn beside the eye, as a muzzle would be.
    Vec3<Length> const spawn = eye + aim.frame * (400.0 * mm);
    Vec3<double> const dir = roundDirection(spawn, aim);
    EXPECT_QUANTITY_NEAR(0.0 * mm, distanceFromLine(spawn, dir, target), k_tol);
    EXPECT_GT(dot(target - spawn, dir), 0.0 * mm);
}

// --- weaponAimOf ---

TEST(WeaponAimOfTest, IsTheAimOfTheLooksEffectiveTargetWithAndWithoutAnAimPoint) {
    PlayerState state = agent(suit::SuitType::k_medium, -0.8, 0.3);
    for (std::optional<Vec3Point<ExactLength>> const point :
         {std::optional<Vec3Point<ExactLength>>{},
          std::optional<Vec3Point<ExactLength>>{
              Vec3Point<ExactLength>{9000 * mm, 4000 * mm, 2000 * mm}}}) {
        state.look.aim_target = point;
        WeaponAim const expected = weaponAim(state, toLength(effectiveAimTarget(state, point)),
                                             aimDirFromViewAngles(state));
        WeaponAim const got = weaponAimOf(state);
        expectDirEq(expected.frame, got.frame);
        expectPointNear(expected.target, got.target, 0.0 * mm);
    }
}

// --- roundDirection ---

TEST(RoundDirectionTest, ATargetAheadOfTheSpawnIsHitByTheRay) {
    WeaponAim const aim{Vec3<double>{1.0, 0.0, 0.0},
                        Vec3<Length>{5000.0 * mm, 1200.0 * mm, -300.0 * mm}};
    Vec3<Length> const spawn{300.0 * mm, -200.0 * mm, 100.0 * mm};
    Vec3<double> const dir = roundDirection(spawn, aim);
    EXPECT_NEAR(magnitude(dir), 1.0, 1e-12);
    expectDirNear(normalized(aim.target - spawn), dir);
    EXPECT_QUANTITY_NEAR(0.0 * mm, distanceFromLine(spawn, dir, aim.target), k_tol);
}

TEST(RoundDirectionTest, ATargetWithinTheThresholdOfTheSpawnFliesAlongTheFrame) {
    Vec3<double> const frame = normalized(Vec3<double>{0.6, 0.0, 0.8});
    Vec3<Length> const spawn{300.0 * mm, -200.0 * mm, 100.0 * mm};
    for (MilliMeterF64 const d : {0.0 * mm, 2.0 * mm, k_degenerate_aim_from_spawn_mm}) {
        WeaponAim const aim{frame, spawn + frame * d};
        expectDirEq(frame, roundDirection(spawn, aim));
    }
}

TEST(RoundDirectionTest, ATargetBehindTheSpawnAlongTheFrameFliesAlongTheFrame) {
    Vec3<double> const frame{0.0, 1.0, 0.0};
    Vec3<Length> const spawn{0.0 * mm, 1000.0 * mm, 0.0 * mm};
    WeaponAim const aim{frame, Vec3<Length>{200.0 * mm, 400.0 * mm, 50.0 * mm}};
    expectDirEq(frame, roundDirection(spawn, aim));
}

TEST(RoundDirectionTest, ATargetExactlyPerpendicularToTheFrameFliesAlongTheFrame) {
    Vec3<double> const frame{1.0, 0.0, 0.0};
    Vec3<Length> const spawn{100.0 * mm, 0.0 * mm, 0.0 * mm};
    WeaponAim const aim{frame, Vec3<Length>{100.0 * mm, 3000.0 * mm, 0.0 * mm}};
    expectDirEq(frame, roundDirection(spawn, aim));
}

// --- firingWeaponPose / heldWeaponPose over suits, mounts, pitches and targets ---

struct HeldCase {
    InventorySlot slot;
    WeaponType weapon;
};

// One weapon per firing mount: the hand, the left shoulder, and the arm slot's right shoulder,
// plus both two-muzzle weapons.
constexpr std::array<HeldCase, 5> k_held_cases{{
    {InventorySlot::k_weapon_1, WeaponType::k_pistol},
    {InventorySlot::k_weapon_1, WeaponType::k_shotgun},
    {InventorySlot::k_weapon_4, WeaponType::k_mortar},
    {InventorySlot::k_weapon_4, WeaponType::k_chaingun_l},
    {InventorySlot::k_arm, WeaponType::k_railgun},
}};

void expectOrthonormal(WeaponBoxPose const& pose) {
    EXPECT_NEAR(magnitude(pose.forward), 1.0, 1e-9);
    EXPECT_NEAR(magnitude(pose.right), 1.0, 1e-9);
    EXPECT_NEAR(magnitude(pose.up), 1.0, 1e-9);
    EXPECT_NEAR(dot(pose.forward, pose.right), 0.0, 1e-9);
    EXPECT_NEAR(dot(pose.forward, pose.up), 0.0, 1e-9);
    EXPECT_NEAR(dot(pose.right, pose.up), 0.0, 1e-9);
}

TEST(FiringWeaponPoseTest, AnchorOnTheFiringPointAndForwardAlongTheRoundForEverySuitMountAndAim) {
    std::array<double, 5> const pitches{0.0, k_quarter_pi, -k_quarter_pi, k_near_vertical,
                                        -k_near_vertical};
    for (suit::SuitType const suit : k_suits) {
        for (HeldCase const& c : k_held_cases) {
            for (double const pitch : pitches) {
                // 2 m and 1 km on the view ray, and a degenerate target on the eye itself.
                for (int const target_kind : {0, 1, 2}) {
                    PlayerState state = agent(suit, 0.9, pitch);
                    holdIn(state, c.slot, c.weapon);
                    Vec3<double> const view = aimDirFromViewAngles(state);
                    Vec3<Length> const eye = eyePoint(state);
                    Vec3<Length> target = eye;
                    if (target_kind == 0) target = eye + view * (2000.0 * mm);
                    if (target_kind == 1) target = eye + view * (1'000'000.0 * mm);
                    WeaponAim const aim = weaponAim(state, target, view);
                    WeaponBoxPose const pose = firingWeaponPose(state, aim, c.slot);
                    SCOPED_TRACE(std::string(suit::name(suit)) + " " +
                                 std::string(weapon::name(c.weapon)) + " pitch " +
                                 std::to_string(pitch) + " target " + std::to_string(target_kind));
                    expectOrthonormal(pose);
                    Vec3<Length> const firing = firingPoint(
                        state, aim.frame,
                        firingMountForSlot(state.suit_type, c.slot, state.loadout.weapons));
                    expectDirNear(roundDirection(firing, aim), pose.forward, 1e-12);
                    FrameOffsetMm const a = weaponMuzzleAnchor(c.weapon);
                    Vec3<Length> const anchor = pose.center + pose.forward * pose.half_extents.z +
                                                pose.right * MilliMeterF64{a.right} +
                                                pose.up * MilliMeterF64{a.up} +
                                                pose.forward * MilliMeterF64{a.forward};
                    expectPointNear(firing, anchor);
                    Vec3<Length> const extents = weaponFrameVec(weaponBoxHalfExtents(c.weapon));
                    expectPointNear(extents, pose.half_extents, 0.0 * mm);
                    WeaponBoxPose const held = heldWeaponPose(state, aim);
                    expectPointNear(pose.center, held.center, 0.0 * mm);
                    expectDirEq(pose.forward, held.forward);
                }
            }
        }
    }
}

TEST(FiringWeaponPoseTest, AnEmptySlotIsFiniteWithZeroExtentsAtAnyAim) {
    for (double const pitch : {0.0, k_near_vertical}) {
        PlayerState state = agent(suit::SuitType::k_medium, 0.3, pitch);
        state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
            WeaponType::k_none;
        WeaponBoxPose const pose =
            firingWeaponPose(state, weaponAimOf(state), InventorySlot::k_weapon_4);
        expectPointNear(Vec3<Length>{0.0 * mm, 0.0 * mm, 0.0 * mm}, pose.half_extents, 0.0 * mm);
        EXPECT_TRUE(std::isfinite(pose.center.x.numerical_value_in(mm)));
        EXPECT_TRUE(std::isfinite(pose.center.y.numerical_value_in(mm)));
        EXPECT_TRUE(std::isfinite(pose.center.z.numerical_value_in(mm)));
        expectOrthonormal(pose);
    }
}

// --- muzzlePoint for two-muzzle weapons ---

TEST(MuzzlePointTest, ConsecutiveShotsOfATwoMuzzleWeaponLeaveTheMuzzleSpacingApartAlongRight) {
    for (suit::SuitType const suit : k_suits) {
        for (WeaponType const w : {WeaponType::k_chaingun_l, WeaponType::k_shotgun}) {
            for (double const pitch : {0.0, k_quarter_pi, -k_quarter_pi}) {
                PlayerState state = agent(suit, -1.2, pitch);
                holdIn(state, InventorySlot::k_weapon_4, w);
                WeaponAim const aim = weaponAimOf(state);
                WeaponBoxPose const box = heldWeaponPose(state, aim);
                std::uint64_t const p =
                    std::max<std::uint64_t>(1, weapon::describe(w).firing.pellets);
                Vec3<Length> const first = muzzlePoint(state, aim, 4 * p);
                Vec3<Length> const second = muzzlePoint(state, aim, 5 * p);
                FrameOffsetMm const m0 = weaponMuzzles(w)[muzzleIndexForShot(w, 4 * p)];
                FrameOffsetMm const m1 = weaponMuzzles(w)[muzzleIndexForShot(w, 5 * p)];
                SCOPED_TRACE(std::string(suit::name(suit)) + " " + std::string(weapon::name(w)));
                expectPointNear(first + box.right * MilliMeterF64{m1.right - m0.right}, second);
                EXPECT_QUANTITY_NEAR(
                    MilliMeterF64{m1.right - m0.right} * (m1.right > m0.right ? 1.0 : -1.0),
                    magnitude(second - first), k_tol);
                // Both are points of the one drawn box: the box does not move between shots.
                for (std::uint64_t const n : {4 * p, 5 * p}) {
                    FrameOffsetMm const m = weaponMuzzles(w)[muzzleIndexForShot(w, n)];
                    Vec3<Length> const drawn = box.center + box.forward * box.half_extents.z +
                                               box.right * MilliMeterF64{m.right} +
                                               box.up * MilliMeterF64{m.up} +
                                               box.forward * MilliMeterF64{m.forward};
                    expectPointNear(drawn, muzzlePoint(state, aim, n));
                }
            }
        }
    }
}

// --- launch bases ---

TEST(FireLaunchBasisTest, OriginIsTheShotsMuzzleAndTheOtherFieldsAreTheAuthorsOwn) {
    for (suit::SuitType const suit : k_suits) {
        for (WeaponType const w :
             {WeaponType::k_pistol, WeaponType::k_chaingun_l, WeaponType::k_shotgun}) {
            for (double const pitch : {0.0, k_quarter_pi, -k_quarter_pi}) {
                PlayerState state = agent(suit, 0.5, pitch);
                holdIn(state, InventorySlot::k_weapon_4, w);
                Vec3<double> const view = aimDirFromViewAngles(state);
                Vec3Point<ExactLength> const target =
                    roundedPoint(eyePoint(state) + view * (20'000.0 * mm) +
                                 Vec3<Length>{0.0 * mm, 0.0 * mm, 1500.0 * mm});
                std::uint64_t const p =
                    std::max<std::uint64_t>(1, weapon::describe(w).firing.pellets);
                for (std::uint64_t const low : {6 * p, 7 * p}) {
                    std::uint64_t const id = (state.agent_id << 32) | low;
                    LaunchBasis const basis = fireLaunchBasis(state, target, id);
                    WeaponAim const aim = weaponAim(state, toLength(target), view);
                    SCOPED_TRACE(std::string(suit::name(suit)) + " " +
                                 std::string(weapon::name(w)) + " low " + std::to_string(low));
                    expectPointNear(muzzlePoint(state, aim, low), toLength(basis.origin), 1.0 * mm);
                    EXPECT_EQ(basis.aim_target.x, target.x);
                    EXPECT_EQ(basis.aim_target.y, target.y);
                    EXPECT_EQ(basis.aim_target.z, target.z);
                    EXPECT_EQ(basis.yaw, state.look.view_yaw);
                    EXPECT_EQ(basis.pitch, state.look.view_pitch);
                    EXPECT_EQ(basis.shooter_velocity.x, state.body.velocity.x);
                    EXPECT_EQ(basis.shooter_velocity.y, state.body.velocity.y);
                    EXPECT_EQ(basis.shooter_velocity.z, state.body.velocity.z);
                }
            }
        }
    }
}

TEST(FireLaunchBasisTest, ATwoMuzzleWeaponsEvenAndOddShotsLeaveDifferentBarrels) {
    for (WeaponType const w : {WeaponType::k_chaingun_l, WeaponType::k_shotgun}) {
        PlayerState state = agent(suit::SuitType::k_heavy, 0.0, 0.0);
        holdIn(state, InventorySlot::k_weapon_4, w);
        Vec3Point<ExactLength> const target = effectiveAimTarget(state, std::nullopt);
        std::uint64_t const p = std::max<std::uint64_t>(1, weapon::describe(w).firing.pellets);
        LaunchBasis const a = fireLaunchBasis(state, target, (state.agent_id << 32) | (2 * p));
        LaunchBasis const b = fireLaunchBasis(state, target, (state.agent_id << 32) | (3 * p));
        EXPECT_GT(magnitude(toLength(a.origin) - toLength(b.origin)), 1.0 * mm)
            << static_cast<int>(w);
    }
}

// --- criteria 2 to 4 at full breadth: every held projectile weapon a suit may carry ---

struct Carried {
    suit::SuitType suit;
    InventorySlot slot;
    WeaponType weapon;
};

// Every projectile weapon each suit may hold (weaponFitsLoadout of an otherwise empty loadout):
// the hand and shoulder weapons in the first numbered slot that takes them, and the railgun in
// the arm slot.
std::vector<Carried> carriedProjectileWeapons() {
    std::vector<Carried> out;
    for (suit::SuitType const suit : k_suits) {
        Loadout empty;
        empty.suit = suit;
        empty.weapons.fill(WeaponType::k_none);
        for (std::size_t i = 1; i < toUnderlying(WeaponType::k_count); ++i) {
            auto const w = static_cast<WeaponType>(i);
            if (weapon::describe(w).firing.pellets == 0 ||
                weapon::projectile(w) == weapon::ProjectileType::k_none ||
                weapon::isArmItemWeapon(w)) {
                continue;
            }
            if (w == WeaponType::k_railgun) {
                if (weaponFitsLoadout(empty, InventorySlot::k_arm, w)) {
                    out.push_back({suit, InventorySlot::k_arm, w});
                }
                continue;
            }
            for (InventorySlot const slot :
                 {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3,
                  InventorySlot::k_weapon_4}) {
                if (weaponFitsLoadout(empty, slot, w)) {
                    out.push_back({suit, slot, w});
                    break;
                }
            }
        }
    }
    return out;
}

PlayerState carrying(Carried const& c, double yaw, double pitch) {
    PlayerState state = agent(c.suit, yaw, pitch);
    state.body.velocity = Vec3<ExactSpeed>{};
    state.loadout.weapons.fill(WeaponType::k_none);
    holdIn(state, c.slot, c.weapon);
    if (c.slot == InventorySlot::k_arm) {
        state.arm.item = ArmItem::k_weapon;
        state.arm.weapon = c.weapon;
    }
    return state;
}

Vec3<double> launchDirection(ProjectileState const& p) {
    return normalized(Vec3<double>{static_cast<double>(p.velocity.x.numerical_value_in(mm / s)),
                                   static_cast<double>(p.velocity.y.numerical_value_in(mm / s)),
                                   static_cast<double>(p.velocity.z.numerical_value_in(mm / s))});
}

// Criterion 2 (origin on the drawn muzzle), 3 (a single-muzzle round flies along the held box
// within the origin's mm rounding) and 4 (every round's line passes within 1 mm of the target).
TEST(MuzzleAlignmentSweepTest, EveryCarriedWeaponFiresFromItsMuzzleThroughTheTarget) {
    std::vector<Carried> const carried = carriedProjectileWeapons();
    ASSERT_GT(carried.size(), 20u);
    double const deg = std::numbers::pi_v<double> / 180.0;
    for (Carried const& c : carried) {
        for (double const yaw_deg : {0.0, 90.0}) {
            for (double const pitch_deg : {-60.0, -30.0, 0.0, 30.0, 60.0}) {
                for (MilliMeterF64 const d : {2000.0 * mm, 10'000.0 * mm, 100'000.0 * mm}) {
                    PlayerState const state = carrying(c, yaw_deg * deg, pitch_deg * deg);
                    Vec3<double> const view = aimDirFromViewAngles(state);
                    Vec3Point<ExactLength> const target = roundedPoint(eyePoint(state) + view * d);
                    WeaponAim const aim = weaponAim(state, toLength(target), view);
                    std::uint64_t const low = 8;
                    SCOPED_TRACE(std::string(suit::name(c.suit)) + " " +
                                 std::string(weapon::name(c.weapon)) + " yaw " +
                                 std::to_string(yaw_deg) + " pitch " + std::to_string(pitch_deg) +
                                 " d " + std::to_string(d.numerical_value_in(mm)));

                    LaunchBasis const basis =
                        fireLaunchBasis(state, target, (state.agent_id << 32) | low);
                    expectPointNear(muzzlePoint(state, aim, low), toLength(basis.origin), 1.0 * mm);

                    PlayerState fired = state;
                    fired.projectiles_spawned = low;
                    PlayerInputState input;
                    input.controls.view_yaw = state.look.view_yaw;
                    input.controls.view_pitch = state.look.view_pitch;
                    input.controls.aim_target = target;
                    ProjectileState const round =
                        spawnFiredProjectile(fired, input, tickFromNanos(0), 0);
                    Vec3<Length> const origin = toLength(round.position);
                    // The documented launch direction from the (rounded) spawn position; the
                    // stored velocity is whole mm/s, so it matches that direction only up to half
                    // a mm/s per axis.
                    Vec3<double> const documented = roundDirection(origin, aim);
                    double const speed = magnitude(Vec3<double>{
                        static_cast<double>(round.velocity.x.numerical_value_in(mm / s)),
                        static_cast<double>(round.velocity.y.numerical_value_in(mm / s)),
                        static_cast<double>(round.velocity.z.numerical_value_in(mm / s))});
                    double const quantization =
                        std::asin(std::min(1.0, std::sqrt(3.0) / 2.0 / speed));
                    EXPECT_LE(
                        std::acos(std::clamp(dot(launchDirection(round), documented), -1.0, 1.0)),
                        quantization + 1e-9);
                    EXPECT_QUANTITY_NEAR(
                        0.0 * mm, distanceFromLine(origin, documented, toLength(target)), 1.0 * mm);

                    if (weaponMuzzles(c.weapon).size() == 1) {
                        Vec3<double> const forward = heldWeaponPose(fired, aim).forward;
                        double const bound =
                            std::asin(std::min(1.0, 1.0 / magnitude(toLength(target) - origin)
                                                              .numerical_value_in(mm))) +
                            1e-9;
                        EXPECT_LE(std::acos(std::clamp(dot(documented, forward), -1.0, 1.0)),
                                  bound);
                    }
                }
            }
        }
    }
}

struct OriginCase {
    std::string name;
    LaunchBasis (*basis)(PlayerState const&, Vec3Point<ExactLength>);
    Vec3<Length> (*origin)(PlayerState const&, Vec3<double> const&);
};

TEST(ThrowAndCastLaunchBasisTest, OriginIsTheThrowOrGrappleOriginAtTheAimFrame) {
    std::array<OriginCase, 3> const cases{{
        {"throw", &throwLaunchBasis, &throwSpawnPoint},
        {"flag throw", &flagThrowLaunchBasis, &throwSpawnPoint},
        {"grapple", &grappleLaunchBasis, &grappleMuzzlePoint},
    }};
    for (OriginCase const& c : cases) {
        for (suit::SuitType const suit : k_suits) {
            for (double const pitch : {0.0, k_quarter_pi, -k_quarter_pi}) {
                PlayerState const state = agent(suit, 2.0, pitch);
                Vec3<double> const view = aimDirFromViewAngles(state);
                for (MilliMeterF64 const d : {2000.0 * mm, 30'000.0 * mm}) {
                    // Off the view ray, so the aim frame differs from the view.
                    Vec3Point<ExactLength> const target = roundedPoint(
                        eyePoint(state) + view * d + Vec3<Length>{0.0 * mm, 0.0 * mm, 600.0 * mm});
                    LaunchBasis const basis = c.basis(state, target);
                    WeaponAim const aim = weaponAim(state, toLength(target), view);
                    SCOPED_TRACE(c.name + " " + std::string(suit::name(suit)) + " pitch " +
                                 std::to_string(pitch));
                    expectPointNear(c.origin(state, aim.frame), toLength(basis.origin), 1.0 * mm);
                    EXPECT_EQ(basis.aim_target.x, target.x);
                    EXPECT_EQ(basis.aim_target.y, target.y);
                    EXPECT_EQ(basis.aim_target.z, target.z);
                    EXPECT_EQ(basis.yaw, state.look.view_yaw);
                    EXPECT_EQ(basis.pitch, state.look.view_pitch);
                    EXPECT_EQ(basis.shooter_velocity.x, state.body.velocity.x);
                }
            }
        }
    }
}

// --- weaponAimForLook: the own viewmodel's aim from the frame's look and crosshair point ---

double angleBetween(Vec3<double> const& a, Vec3<double> const& b) {
    return std::atan2(magnitude(cross(a, b)), dot(a, b));
}

// The crosshair point D mm along the view ray from the eye, rounded as roundedAimPoint does.
Vec3<Length> viewRayTarget(PlayerState const& state, Vec3<double> const& view, double d_mm) {
    Vec3<Length> const eye = eyePoint(state);
    return roundedAimPoint(Vec3d{eye.x.numerical_value_in(mm) + view.x * d_mm,
                                 eye.y.numerical_value_in(mm) + view.y * d_mm,
                                 eye.z.numerical_value_in(mm) + view.z * d_mm});
}

// A look unrelated to the frame's: another yaw, another pitch, an aim point elsewhere.
void scrambleLook(PlayerState& state, double yaw, double pitch) {
    state.look.view_yaw = yawToQuantum(yaw);
    state.look.view_pitch = pitchToQuantum(pitch);
    state.look.aim_target = Vec3Point<ExactLength>{-40'000 * mm, 91'000 * mm, -3'000 * mm};
}

std::vector<double> lookPitches() {
    double const deg = std::numbers::pi / 180.0;
    std::vector<double> pitches = {0.0,        30.0 * deg,  -45.0 * deg, 74.0 * deg, -76.0 * deg,
                                   80.0 * deg, -84.0 * deg, 86.0 * deg,  -88.0 * deg};
    pitches.push_back(k_aim_frame_max_elevation);
    pitches.push_back(-k_aim_frame_max_elevation);
    return pitches;
}

TEST(WeaponAimForLook, FrameFollowsViewRayAtEveryPitchWhateverTheTickLook) {
    double const deg = std::numbers::pi / 180.0;
    std::array<double, 5> const headings = {0.0, 90.0 * deg, 179.0 * deg, -135.0 * deg, 17.0 * deg};
    std::array<double, 4> const distances_mm = {1'000.0, 3'700.0, 25'000.0, 1'000'000.0};
    std::array<std::array<double, 2>, 3> const tick_looks = {
        {{0.0, 0.0}, {180.0 * deg, -80.0 * deg}, {-90.0 * deg, 88.0 * deg}}};
    for (suit::SuitType const suit : k_suits) {
        for (double const heading : headings) {
            for (double const pitch : lookPitches()) {
                Vec3<double> const view = aimDirFromYawPitch(heading, pitch);
                for (double const d_mm : distances_mm) {
                    for (auto const& tick : tick_looks) {
                        PlayerState state = agent(suit, 0.0, 0.0);
                        scrambleLook(state, heading + tick[0], tick[1]);
                        WeaponAim const aim = weaponAimForLook(
                            state, viewRayTarget(state, view, d_mm), heading, pitch);
                        EXPECT_LE(angleBetween(aim.frame, view), 2e-3)
                            << "heading " << heading << " pitch " << pitch << " D " << d_mm
                            << " tick yaw offset " << tick[0];
                        EXPECT_NEAR(magnitude(aim.frame), 1.0, 1e-9);
                    }
                }
            }
        }
    }
}

TEST(WeaponAimForLook, FrameFollowsViewRayWhereverTheBodyIs) {
    double const deg = std::numbers::pi / 180.0;
    std::array<Vec3Point<ExactLength>, 3> const bodies = {
        Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm},
        Vec3Point<ExactLength>{123'457 * mm, -98'765 * mm, 43'211 * mm},
        Vec3Point<ExactLength>{-7 * mm, 3 * mm, -25'003 * mm}};
    for (auto const& body : bodies) {
        for (double const pitch : lookPitches()) {
            double const heading = 63.0 * deg;
            Vec3<double> const view = aimDirFromYawPitch(heading, pitch);
            PlayerState state = agent(suit::SuitType::k_medium, -100.0 * deg, 10.0 * deg);
            state.body.position = body;
            WeaponAim const aim =
                weaponAimForLook(state, viewRayTarget(state, view, 1'000.0), heading, pitch);
            EXPECT_LE(angleBetween(aim.frame, view), 2e-3) << "pitch " << pitch;
        }
    }
}

TEST(WeaponAimForLook, IgnoresTheTickLook) {
    double const deg = std::numbers::pi / 180.0;
    Vec3<Length> const target{5'000.0 * mm, 2'000.0 * mm, 9'000.0 * mm};
    for (double const pitch : {0.0, 60.0 * deg, 87.0 * deg, -89.0 * deg}) {
        PlayerState a = agent(suit::SuitType::k_light, 0.3, 0.1);
        PlayerState b = a;
        scrambleLook(b, 2.9, -1.2);
        a.look.aim_target.reset();
        WeaponAim const aim_a = weaponAimForLook(a, target, 40.0 * deg, pitch);
        WeaponAim const aim_b = weaponAimForLook(b, target, 40.0 * deg, pitch);
        EXPECT_EQ(aim_a.frame.x, aim_b.frame.x);
        EXPECT_EQ(aim_a.frame.y, aim_b.frame.y);
        EXPECT_EQ(aim_a.frame.z, aim_b.frame.z);
        EXPECT_QUANTITY_EQ(aim_a.target.x, aim_b.target.x);
        EXPECT_QUANTITY_EQ(aim_a.target.y, aim_b.target.y);
        EXPECT_QUANTITY_EQ(aim_a.target.z, aim_b.target.z);
    }
}

TEST(WeaponAimForLook, TranslatingBodyAndTargetTogetherKeepsTheFrame) {
    double const deg = std::numbers::pi / 180.0;
    Vec3<Length> const shift{31'415.0 * mm, -27'182.0 * mm, 1'618.0 * mm};
    for (double const heading : {0.0, 120.0 * deg, -170.0 * deg}) {
        for (double const pitch : lookPitches()) {
            Vec3<double> const view = aimDirFromYawPitch(heading, pitch);
            PlayerState state = agent(suit::SuitType::k_heavy, heading + 1.0, 0.0);
            // A target off the view ray, so the frame is not trivially the view direction.
            Vec3<Length> const target = viewRayTarget(state, view, 6'000.0) +
                                        Vec3<Length>{400.0 * mm, -250.0 * mm, 0.0 * mm};
            PlayerState moved = state;
            moved.body.position = Vec3Point<ExactLength>{state.body.position.x + 31'415 * mm,
                                                         state.body.position.y - 27'182 * mm,
                                                         state.body.position.z + 1'618 * mm};
            WeaponAim const before = weaponAimForLook(state, target, heading, pitch);
            WeaponAim const after = weaponAimForLook(moved, target + shift, heading, pitch);
            EXPECT_LE(angleBetween(before.frame, after.frame), 1e-9) << "pitch " << pitch;
            EXPECT_QUANTITY_NEAR(after.target.x, before.target.x + shift.x, k_tol);
            EXPECT_QUANTITY_NEAR(after.target.y, before.target.y + shift.y, k_tol);
            EXPECT_QUANTITY_NEAR(after.target.z, before.target.z + shift.z, k_tol);
        }
    }
}

// --- PLAN-thruster-orbs: throwSpawnPoint and detail::capsuleRayExitMm ---

// Distance (mm) of `p` (relative to the axis' foot) from the vertical segment bottom..top.
double fromAxisMm(Vec3<double> const& p, double bottom, double top) {
    double const along = std::clamp(p.z, bottom, top);
    return std::sqrt((p.x * p.x) + (p.y * p.y) + ((p.z - along) * (p.z - along)));
}

TEST(CapsuleRayExitTest, APointOnOrOutsideTheCapsuleGivesZero) {
    EXPECT_EQ(detail::capsuleRayExitMm({300.0, 0.0, 500.0}, {1.0, 0.0, 0.0}, 200.0, 1600.0, 250.0),
              0.0);
    EXPECT_EQ(detail::capsuleRayExitMm({250.0, 0.0, 500.0}, {-1.0, 0.0, 0.0}, 200.0, 1600.0, 250.0),
              0.0);
    EXPECT_EQ(detail::capsuleRayExitMm({0.0, 0.0, 1900.0}, {0.0, 0.0, -1.0}, 200.0, 1600.0, 250.0),
              0.0);
}

TEST(CapsuleRayExitTest, TheExitPointLiesOnTheCapsuleForEveryDirection) {
    double const bottom = 200.0;
    double const top = 1600.0;
    double const radius = 250.0;
    for (Vec3<double> const& origin :
         {Vec3<double>{0.0, 0.0, 900.0}, Vec3<double>{120.0, -80.0, 300.0},
          Vec3<double>{-60.0, 150.0, 1650.0}, Vec3<double>{10.0, 5.0, 0.0}}) {
        for (Vec3<double> const& d :
             {Vec3<double>{1, 0, 0}, Vec3<double>{0, -1, 0}, Vec3<double>{0, 0, 1},
              Vec3<double>{0, 0, -1}, Vec3<double>{1, 1, 1}, Vec3<double>{-2, 1, -3},
              Vec3<double>{0.2, -0.1, 4}}) {
            Vec3<double> const u = normalized(d);
            double const t = detail::capsuleRayExitMm(origin, u, bottom, top, radius);
            SCOPED_TRACE(::testing::Message()
                         << origin.z << " " << u.x << " " << u.y << " " << u.z);
            EXPECT_GT(t, 0.0);
            EXPECT_NEAR(fromAxisMm(origin + (u * t), bottom, top), radius, 1e-6);
            // Convex: every point before the exit is inside.
            EXPECT_LT(fromAxisMm(origin + (u * (t * 0.5)), bottom, top), radius);
        }
    }
}

TEST(ThrowSpawnPointTest, IsTheThrowOriginMovedAlongTheAimOutOfTheGrownCapsule) {
    int moved = 0;
    for (suit::SuitType const suit : k_suits) {
        suit::SuitDescription const& row = suit::describe(suit);
        double const r = row.radius.numerical_value_in(mm);
        double const bottom = r;
        double const top = row.height.numerical_value_in(mm) - r;
        double const grown = r + k_throw_spawn_capsule_margin_mm.numerical_value_in(mm);
        for (double const yaw : {0.0, 1.0, 2.5, -2.0}) {
            for (double const pitch : {-1.4, -0.9, -0.3, 0.0, 0.4, 1.2, k_near_vertical}) {
                PlayerState const state = agent(suit, yaw, pitch);
                for (Vec3<double> const& raw :
                     {Vec3<double>{std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw),
                                   std::sin(pitch)},
                      Vec3<double>{0.0, -1.0, -0.2}, Vec3<double>{-1.0, 0.3, 0.0},
                      Vec3<double>{0.0, 0.0, -1.0}}) {
                    Vec3<double> const aim = normalized(raw);
                    SCOPED_TRACE(::testing::Message()
                                 << suit::name(suit) << " yaw " << yaw << " pitch " << pitch
                                 << " aim " << aim.x << " " << aim.y << " " << aim.z);
                    Vec3<Length> const origin = throwOrigin(state, aim);
                    Vec3<Length> const spawn = throwSpawnPoint(state, aim);
                    Vec3<Length> const feet{state.body.position.x, state.body.position.y,
                                            state.body.position.z};
                    auto const rel = [&](Vec3<Length> const& p) {
                        Vec3<Length> const d = p - feet;
                        return Vec3<double>{d.x.numerical_value_in(mm), d.y.numerical_value_in(mm),
                                            d.z.numerical_value_in(mm)};
                    };
                    double const origin_off = fromAxisMm(rel(origin), bottom, top);
                    Vec3<double> const step = rel(spawn) - rel(origin);
                    double const t = dot(step, aim);
                    // Never against the aim, and only along it.
                    EXPECT_GE(t, -1e-9);
                    EXPECT_NEAR(magnitude(step - (aim * t)), 0.0, 1e-6);
                    if (origin_off >= grown) {
                        expectPointNear(origin, spawn);
                    } else {
                        ++moved;
                        EXPECT_NEAR(fromAxisMm(rel(spawn), bottom, top), grown, 1e-6);
                    }
                }
            }
        }
    }
    // Measured, not promised: how many cases started inside the grown capsule.
    RecordProperty("moved", moved);
}

TEST(ThrowSpawnPointTest, IsDeterministic) {
    PlayerState const state = agent(suit::SuitType::k_heavy, 0.7, -0.5);
    Vec3<double> const aim = normalized(Vec3<double>{0.0, -1.0, -0.3});
    Vec3<Length> const a = throwSpawnPoint(state, aim);
    Vec3<Length> const b = throwSpawnPoint(state, aim);
    EXPECT_EQ(a.x, b.x);
    EXPECT_EQ(a.y, b.y);
    EXPECT_EQ(a.z, b.z);
}

}  // namespace
}  // namespace unbound
