/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// reload_pose.hpp: the side arm's reload pitch bands, the reload pose share and reloadHoldAim, and
// the poses that read the reload hold aim (humanArmPoses' right arm and k_reload target,
// weaponBoxPoses' side-arm box). Band values are never pinned: every expectation reads the band
// from reloadPitchBand.
#include "src/unbound/animation/reload_pose.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/animation/grip_point.hpp"
#include "src/unbound/animation/hand_target.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/reload_hand.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponCategoryType;
using weapon::WeaponType;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr double k_yaw = 0.7;
constexpr double k_outside_every_band_deg = -70.0;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<WeaponType, 2> k_side_arms = {WeaponType::k_pistol, WeaponType::k_revolver};

constexpr InventorySlot k_slot = InventorySlot::k_weapon_1;
constexpr std::size_t k_index = static_cast<std::size_t>(k_slot);

double radOf(double deg) { return deg * std::numbers::pi / 180.0; }

std::string label(suit::SuitType suit, WeaponType w) {
    return std::string(suit::name(suit)) + " " + std::string(weapon::name(w));
}

NanosecondI64 scaled(NanosecondI64 total, double fraction) {
    return static_cast<std::int64_t>(std::llround(static_cast<double>(toNanos(total)) * fraction)) *
           ns;
}

// `suit` with only `held` in the first weapon slot (current, no switch) and a sword.
PlayerState holding(suit::SuitType suit, WeaponType held) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        WeaponType::k_sword;
    state.spawn.loadout.weapons[k_index] = held;
    state.live.slots.magazine_rounds[k_index] = magazineRounds(held);
    state.live.slots.current = static_cast<std::uint8_t>(k_slot);
    return state;
}

// A side arm on the side-arm carrier whose magazine reload has run `p` of `magazineReload(w)`.
PlayerState reloadingAt(suit::SuitType suit, WeaponType w, double p) {
    PlayerState state = holding(suit, w);
    state.live.slots.magazine_rounds[k_index] = 0;
    state.live.slots.magazine_reload_remaining[k_index] = scaled(magazineReload(w), 1.0 - p);
    return state;
}

// The same state with no reload running.
PlayerState withoutReload(PlayerState state) {
    for (NanosecondI64& r : state.live.slots.magazine_reload_remaining) r = 0 * ns;
    for (NanosecondI64& c : state.live.slots.cooldown_remaining) c = 0 * ns;
    return state;
}

bool onSideArmCarrier(PlayerState const& state) {
    return carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons,
                        static_cast<InventorySlot>(state.live.slots.current)) ==
           WeaponCategoryType::k_side_arm;
}

WeaponAim aimWithFrame(PlayerState const& state, Vec3<double> const& frame) {
    return WeaponAim{frame, eyePoint(state) + frame * (10'000.0 * mm), Vec3<double>{0.0, 0.6, 0.8}};
}

// An aim along `k_yaw` at elevation `elev_deg`, with a large frame set so its pass-through shows.
WeaponAim aimAt(PlayerState const& state, double elev_deg) {
    return aimWithFrame(state, aimDirFromYawPitch(k_yaw, radOf(elev_deg)));
}

// A unit frame along `k_yaw` whose `detail::aimElevationDeg` is exactly `elev_deg`, if one is
// found within a few hundred ulps of `sin(elev_deg)`.
std::optional<Vec3<double>> frameExactlyAt(double elev_deg) {
    double const z0 = std::sin(radOf(elev_deg));
    for (double const dir : {1.0, -1.0}) {
        double z = z0;
        for (int i = 0; i < 400; ++i) {
            double const h = std::sqrt(1.0 - (z * z));
            Vec3<double> const f{h * std::cos(k_yaw), h * std::sin(k_yaw), z};
            if (detail::aimElevationDeg(f) == elev_deg) return f;
            z = std::nextafter(z, dir * 2.0);
        }
    }
    return std::nullopt;
}

void expectSameAim(WeaponAim const& expected, WeaponAim const& actual) {
    EXPECT_EQ(expected.frame.x, actual.frame.x);
    EXPECT_EQ(expected.frame.y, actual.frame.y);
    EXPECT_EQ(expected.frame.z, actual.frame.z);
    EXPECT_QUANTITY_EQ(expected.target.x, actual.target.x);
    EXPECT_QUANTITY_EQ(expected.target.y, actual.target.y);
    EXPECT_QUANTITY_EQ(expected.target.z, actual.target.z);
    ASSERT_EQ(expected.large_frame.has_value(), actual.large_frame.has_value());
    if (expected.large_frame.has_value()) {
        EXPECT_EQ(expected.large_frame->x, actual.large_frame->x);
        EXPECT_EQ(expected.large_frame->y, actual.large_frame->y);
        EXPECT_EQ(expected.large_frame->z, actual.large_frame->z);
    }
}

void expectVecNear(Vec3<Length> const& expected, Vec3<Length> const& actual, Length tolerance) {
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, tolerance);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, tolerance);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, tolerance);
}

void expectDirNear(Vec3<double> const& expected, Vec3<double> const& actual, double tolerance) {
    EXPECT_NEAR(expected.x, actual.x, tolerance);
    EXPECT_NEAR(expected.y, actual.y, tolerance);
    EXPECT_NEAR(expected.z, actual.z, tolerance);
}

void expectBoxNear(WeaponBoxPose const& expected, WeaponBoxPose const& actual, Length tolerance,
                   double dir_tolerance) {
    expectVecNear(expected.center, actual.center, tolerance);
    expectDirNear(expected.forward, actual.forward, dir_tolerance);
    expectDirNear(expected.right, actual.right, dir_tolerance);
    expectDirNear(expected.up, actual.up, dir_tolerance);
    expectVecNear(expected.half_extents, actual.half_extents, tolerance);
}

void expectArmNear(HumanArmPose const& expected, HumanArmPose const& actual) {
    expectVecNear(expected.shoulder, actual.shoulder, 1e-6 * mm);
    expectVecNear(expected.elbow, actual.elbow, 1e-6 * mm);
    expectVecNear(expected.wrist, actual.wrist, 1e-6 * mm);
    expectDirNear(expected.hand_forward, actual.hand_forward, 1e-9);
    expectDirNear(expected.hand_up, actual.hand_up, 1e-9);
    EXPECT_EQ(expected.hold, actual.hold);
    EXPECT_EQ(expected.grip, actual.grip);
}

// The frame with `frame`'s heading at elevation `elev_deg`.
Vec3<double> sameHeadingAt(Vec3<double> const& frame, double elev_deg) {
    Vec3<double> const h = detail::headingBasis(frame).horizontal;
    return h * std::cos(radOf(elev_deg)) + Vec3<double>{0.0, 0.0, 1.0} * std::sin(radOf(elev_deg));
}

// --- reloadPitchBand ---

TEST(ReloadPitchBandTest, EveryBandContainsLevelAimAndIsNotEmpty) {
    for (suit::SuitType const suit : k_suits) {
        for (WeaponType const w : k_side_arms) {
            ReloadPitchBand const band = reloadPitchBand(suit, w);
            EXPECT_LE(band.lo_deg, 0.0) << label(suit, w);
            EXPECT_GE(band.hi_deg, 0.0) << label(suit, w);
            EXPECT_LT(band.lo_deg, band.hi_deg) << label(suit, w);
        }
    }
}

// The fixture premise: -70 degrees lies below every band, so a reload there must move the gun.
TEST(ReloadPitchBandTest, TheFixturePitchLiesOutsideEveryBand) {
    for (suit::SuitType const suit : k_suits) {
        for (WeaponType const w : k_side_arms) {
            EXPECT_LT(k_outside_every_band_deg, reloadPitchBand(suit, w).lo_deg) << label(suit, w);
        }
    }
}

// --- reloadPoseShare ---

TEST(ReloadPoseShareTest, IsZeroAtAndBeyondBothEnds) {
    for (double const p : {-1.0, 0.0, 1.0, 2.0}) EXPECT_EQ(reloadPoseShare(p), 0.0) << p;
}

TEST(ReloadPoseShareTest, IsOneThroughTheHoldWindow) {
    for (double const p : {k_reload_pose_in, 0.5, k_reload_pose_out}) {
        EXPECT_EQ(reloadPoseShare(p), 1.0) << p;
    }
}

TEST(ReloadPoseShareTest, TheWindowsAreTheLeftHandsReloadWindows) {
    EXPECT_EQ(k_reload_pose_in, k_reload_hand_in);
    EXPECT_EQ(k_reload_pose_out, k_reload_hand_out);
}

TEST(ReloadPoseShareTest, IsStrictlyBetweenInTheEaseWindowsAndSymmetric) {
    EXPECT_GT(reloadPoseShare(0.1), 0.0);
    EXPECT_LT(reloadPoseShare(0.1), 1.0);
    EXPECT_GT(reloadPoseShare(0.9), 0.0);
    EXPECT_LT(reloadPoseShare(0.9), 1.0);
    EXPECT_NEAR(reloadPoseShare(0.1), reloadPoseShare(0.9), 1e-12);
    for (int i = 0; i <= 100; ++i) {
        double const p = i / 100.0;
        EXPECT_NEAR(reloadPoseShare(p), reloadPoseShare(1.0 - p), 1e-12) << p;
    }
}

TEST(ReloadPoseShareTest, RisesThroughTheInWindowAndFallsThroughTheOutWindow) {
    constexpr int k_steps = 1000;
    double previous = reloadPoseShare(0.0);
    for (int i = 1; i <= k_steps; ++i) {
        double const p = k_reload_pose_in * i / k_steps;
        double const s = reloadPoseShare(p);
        EXPECT_GE(s, previous) << p;
        previous = s;
    }
    previous = reloadPoseShare(k_reload_pose_out);
    for (int i = 1; i <= k_steps; ++i) {
        double const p = k_reload_pose_out + ((1.0 - k_reload_pose_out) * i / k_steps);
        double const s = reloadPoseShare(p);
        EXPECT_LE(s, previous) << p;
        previous = s;
    }
}

TEST(ReloadPoseShareTest, StaysInTheUnitIntervalAndHasNoStep) {
    double previous = reloadPoseShare(-0.05);
    for (int i = -49; i <= 1050; ++i) {
        double const p = i * 1e-3;
        double const s = reloadPoseShare(p);
        EXPECT_GE(s, 0.0) << p;
        EXPECT_LE(s, 1.0) << p;
        EXPECT_LE(std::abs(s - previous), 0.01) << p;
        previous = s;
    }
}

// --- reloadHoldAim: unchanged ---

TEST(ReloadHoldAimTest, WithoutAReloadTheAimIsUnchanged) {
    for (suit::SuitType const suit : k_suits) {
        for (WeaponType const w : k_side_arms) {
            SCOPED_TRACE(label(suit, w));
            PlayerState const state = holding(suit, w);
            WeaponAim const aim = aimAt(state, k_outside_every_band_deg);
            expectSameAim(aim, reloadHoldAim(state, aim, k_now));
        }
    }
}

TEST(ReloadHoldAimTest, AFullMagazineWithItsFireCoolingDownLeavesTheAimUnchanged) {
    for (suit::SuitType const suit : k_suits) {
        for (WeaponType const w : k_side_arms) {
            SCOPED_TRACE(label(suit, w));
            PlayerState state = holding(suit, w);
            state.live.slots.cooldown_remaining[k_index] =
                scaled(weapon::describe(w).cooldown, 0.5);
            WeaponAim const aim = aimAt(state, k_outside_every_band_deg);
            expectSameAim(aim, reloadHoldAim(state, aim, k_now));
        }
    }
}

TEST(ReloadHoldAimTest, AShotgunBreakLeavesTheAimUnchanged) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState state = holding(suit, WeaponType::k_shotgun);
        state.live.slots.cooldown_remaining[k_index] =
            scaled(weapon::describe(WeaponType::k_shotgun).cooldown, 0.5);
        WeaponAim const aim = aimAt(state, k_outside_every_band_deg);
        expectSameAim(aim, reloadHoldAim(state, aim, k_now));
    }
}

TEST(ReloadHoldAimTest, AImpalerXsReloadingLeavesTheAimUnchanged) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState state = holding(suit, WeaponType::k_impaler_xs);
        state.live.slots.magazine_rounds[k_index] = 0;
        state.live.slots.magazine_reload_remaining[k_index] =
            std::max(scaled(magazineReload(WeaponType::k_impaler_xs), 0.5), NanosecondI64{1 * ns});
        state.live.slots.cooldown_remaining[k_index] =
            scaled(weapon::describe(WeaponType::k_impaler_xs).cooldown, 0.5);
        WeaponAim const aim = aimAt(state, k_outside_every_band_deg);
        expectSameAim(aim, reloadHoldAim(state, aim, k_now));
    }
}

// Two pistols: carrierClass gives the second one another carrier on some suit (its \detail
// example); that one keeps the view aim.
TEST(ReloadHoldAimTest, APistolOnAnotherCarrierLeavesTheAimUnchanged) {
    bool found = false;
    for (suit::SuitType const suit : k_suits) {
        for (WeaponType const w : k_side_arms) {
            PlayerState state = holding(suit, w);
            constexpr auto k_second = InventorySlot::k_weapon_2;
            constexpr auto k_second_index = static_cast<std::size_t>(k_second);
            state.spawn.loadout.weapons[k_second_index] = w;
            if (carrierClass(suit, state.spawn.loadout.weapons, k_second) ==
                WeaponCategoryType::k_side_arm) {
                continue;
            }
            found = true;
            SCOPED_TRACE(label(suit, w));
            state.live.slots.current = static_cast<std::uint8_t>(k_second);
            state.live.slots.magazine_reload_remaining[k_second_index] =
                scaled(magazineReload(w), 0.5);
            ASSERT_TRUE(reloadMotion(state, k_now).has_value());
            WeaponAim const aim = aimAt(state, k_outside_every_band_deg);
            expectSameAim(aim, reloadHoldAim(state, aim, k_now));
        }
    }
    if (!found) GTEST_SKIP() << "no suit puts a second side arm on another carrier";
}

TEST(ReloadHoldAimTest, AtProgressZeroTheAimIsUnchanged) {
    for (suit::SuitType const suit : k_suits) {
        for (WeaponType const w : k_side_arms) {
            SCOPED_TRACE(label(suit, w));
            PlayerState const state = reloadingAt(suit, w, 0.0);
            ASSERT_TRUE(onSideArmCarrier(state));
            WeaponAim const aim = aimAt(state, k_outside_every_band_deg);
            expectSameAim(aim, reloadHoldAim(state, aim, k_now));
        }
    }
}

TEST(ReloadHoldAimTest, AtLevelAimInsideTheBandTheAimIsUnchanged) {
    for (suit::SuitType const suit : k_suits) {
        for (WeaponType const w : k_side_arms) {
            for (double const p : {0.1, 0.5, 0.9}) {
                SCOPED_TRACE(label(suit, w) + " p " + std::to_string(p));
                PlayerState const state = reloadingAt(suit, w, p);
                ASSERT_TRUE(onSideArmCarrier(state));
                WeaponAim const aim = aimAt(state, 0.0);
                expectSameAim(aim, reloadHoldAim(state, aim, k_now));
            }
        }
    }
}

TEST(ReloadHoldAimTest, DuringASwitchTheAimIsUnchanged) {
    for (suit::SuitType const suit : k_suits) {
        for (WeaponType const w : k_side_arms) {
            SCOPED_TRACE(label(suit, w));
            PlayerState state = reloadingAt(suit, w, 0.5);
            state.live.slots.switched_at = k_now;
            ASSERT_FALSE(reloadMotion(state, k_now).has_value());
            WeaponAim const aim = aimAt(state, k_outside_every_band_deg);
            expectSameAim(aim, reloadHoldAim(state, aim, k_now));
        }
    }
}

TEST(ReloadHoldAimTest, AnElevationExactlyAtABandEdgeIsUnchanged) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        for (WeaponType const w : k_side_arms) {
            ReloadPitchBand const band = reloadPitchBand(suit, w);
            for (double const edge : {band.lo_deg, band.hi_deg}) {
                std::optional<Vec3<double>> const frame = frameExactlyAt(edge);
                if (!frame.has_value()) continue;
                ++checked;
                SCOPED_TRACE(label(suit, w) + " edge " + std::to_string(edge));
                PlayerState const state = reloadingAt(suit, w, 0.5);
                WeaponAim const aim = aimWithFrame(state, *frame);
                expectSameAim(aim, reloadHoldAim(state, aim, k_now));
            }
        }
    }
    EXPECT_GT(checked, 0) << "no band edge is reachable as an exact elevation";
}

// --- reloadHoldAim: engaged ---

struct EdgeCase {
    suit::SuitType suit;
    WeaponType weapon;
    double edge_deg;
    double view_deg;
};

// For every suit and side arm, each band edge whose view pitch 10 degrees beyond it is in -89..89.
std::vector<EdgeCase> edgeCases() {
    std::vector<EdgeCase> cases;
    for (suit::SuitType const suit : k_suits) {
        for (WeaponType const w : k_side_arms) {
            ReloadPitchBand const band = reloadPitchBand(suit, w);
            if (band.lo_deg - 10.0 >= -89.0)
                cases.push_back({suit, w, band.lo_deg, band.lo_deg - 10});
            if (band.hi_deg + 10.0 <= 89.0)
                cases.push_back({suit, w, band.hi_deg, band.hi_deg + 10});
        }
    }
    return cases;
}

TEST(ReloadHoldAimTest, MidReloadTheFrameIsAtTheNearerBandEdgeOnTheSameHeading) {
    std::vector<EdgeCase> const cases = edgeCases();
    ASSERT_FALSE(cases.empty());
    for (EdgeCase const& c : cases) {
        SCOPED_TRACE(label(c.suit, c.weapon) + " view " + std::to_string(c.view_deg));
        PlayerState const state = reloadingAt(c.suit, c.weapon, 0.5);
        ASSERT_TRUE(onSideArmCarrier(state));
        WeaponAim const aim = aimAt(state, c.view_deg);
        WeaponAim const held = reloadHoldAim(state, aim, k_now);
        EXPECT_NEAR(detail::aimElevationDeg(held.frame), c.edge_deg, 1e-9);
        EXPECT_NEAR(magnitude(held.frame), 1.0, 1e-12);
        Vec3<double> const h_in{aim.frame.x, aim.frame.y, 0.0};
        Vec3<double> const h_out{held.frame.x, held.frame.y, 0.0};
        EXPECT_NEAR(magnitude(cross(h_in, h_out)), 0.0, 1e-12);
        EXPECT_GT(dot(h_in, h_out), 0.0);
        expectSameAim(WeaponAim{held.frame, aim.target, aim.large_frame}, held);
    }
}

TEST(ReloadHoldAimTest, EasingInTheElevationLiesStrictlyBetweenTheViewAndTheEdge) {
    for (EdgeCase const& c : edgeCases()) {
        SCOPED_TRACE(label(c.suit, c.weapon) + " view " + std::to_string(c.view_deg));
        PlayerState const state = reloadingAt(c.suit, c.weapon, 0.1);
        WeaponAim const aim = aimAt(state, c.view_deg);
        WeaponAim const held = reloadHoldAim(state, aim, k_now);
        double const e = detail::aimElevationDeg(aim.frame);
        double const q = detail::aimElevationDeg(held.frame);
        EXPECT_GT(q, std::min(e, c.edge_deg));
        EXPECT_LT(q, std::max(e, c.edge_deg));
        EXPECT_NEAR(magnitude(held.frame), 1.0, 1e-12);
        expectSameAim(WeaponAim{held.frame, aim.target, aim.large_frame}, held);
    }
}

// --- weaponBoxPoses and humanArmPoses read the reload hold aim ---

// Acceptance 2: the current side-arm box is heldWeaponPose at the reload hold aim, at every
// elevation and through the whole reload.
TEST(ReloadPoseBoxTest, TheSideArmBoxIsTheHeldPoseAtTheReloadHoldAim) {
    for (suit::SuitType const suit : k_suits) {
        for (WeaponType const w : k_side_arms) {
            for (int elev = -85; elev <= 85; elev += 5) {
                for (double const p : {0.05, 0.1, 0.5, 0.85, 0.95}) {
                    SCOPED_TRACE(label(suit, w) + " elev " + std::to_string(elev) + " p " +
                                 std::to_string(p));
                    PlayerState const state = reloadingAt(suit, w, p);
                    ASSERT_TRUE(onSideArmCarrier(state));
                    WeaponAim const aim = aimAt(state, elev);
                    std::optional<WeaponBoxPose> const box =
                        weaponBoxPoses(state, aim, k_now)[k_index];
                    ASSERT_TRUE(box.has_value());
                    expectBoxNear(heldWeaponPose(state, reloadHoldAim(state, aim, k_now)), *box,
                                  1e-9 * mm, 1e-12);
                }
            }
        }
    }
}

// Acceptance 2, second half: in the hold window an elevation outside the band holds the gun as the
// settled side-arm hold at the band's nearer edge.
TEST(ReloadPoseBoxTest, InTheHoldWindowTheBoxIsTheSettledHoldAtTheNearerEdge) {
    for (suit::SuitType const suit : k_suits) {
        for (WeaponType const w : k_side_arms) {
            ReloadPitchBand const band = reloadPitchBand(suit, w);
            for (double const view : {-89.0, k_outside_every_band_deg, 89.0}) {
                if (view >= band.lo_deg && view <= band.hi_deg) continue;
                double const edge = view < band.lo_deg ? band.lo_deg : band.hi_deg;
                for (double const p : {0.2, 0.5, 0.8}) {
                    SCOPED_TRACE(label(suit, w) + " view " + std::to_string(view) + " p " +
                                 std::to_string(p));
                    PlayerState const state = reloadingAt(suit, w, p);
                    WeaponAim const aim = aimAt(state, view);
                    std::optional<WeaponBoxPose> const box =
                        weaponBoxPoses(state, aim, k_now)[k_index];
                    ASSERT_TRUE(box.has_value());
                    WeaponAim const at_edge{sameHeadingAt(aim.frame, edge), aim.target,
                                            aim.large_frame};
                    expectBoxNear(heldWeaponPose(withoutReload(state), at_edge), *box, 1e-6 * mm,
                                  1e-9);
                }
            }
        }
    }
}

// Acceptance 3: where the reload hold aim is the view aim (a shotgun break, level aim, progress 0,
// a pistol on another carrier) the current slot's settled box is `heldWeaponPose(state, aim)`.
TEST(ReloadPoseBoxTest, UnengagedReloadsHoldTheCurrentGunAtTheViewAim) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState shotgun = holding(suit, WeaponType::k_shotgun);
        shotgun.live.slots.cooldown_remaining[k_index] =
            scaled(weapon::describe(WeaponType::k_shotgun).cooldown, 0.5);
        PlayerState const level = reloadingAt(suit, WeaponType::k_pistol, 0.5);
        PlayerState const start = reloadingAt(suit, WeaponType::k_pistol, 0.0);
        PlayerState other = holding(suit, WeaponType::k_pistol);
        constexpr auto k_second = static_cast<std::size_t>(InventorySlot::k_weapon_2);
        other.spawn.loadout.weapons[k_second] = WeaponType::k_pistol;
        other.live.slots.current = static_cast<std::uint8_t>(k_second);
        other.live.slots.magazine_reload_remaining[k_second] =
            scaled(magazineReload(WeaponType::k_pistol), 0.5);
        struct Case {
            char const* name;
            PlayerState const* state;
            double elev;
        };
        std::vector<Case> cases = {Case{"shotgun break", &shotgun, k_outside_every_band_deg},
                                   Case{"level aim", &level, 0.0},
                                   Case{"progress 0", &start, k_outside_every_band_deg}};
        if (!onSideArmCarrier(other)) {
            cases.push_back(Case{"pistol on another carrier", &other, k_outside_every_band_deg});
        }
        for (Case const& c : cases) {
            SCOPED_TRACE(c.name);
            WeaponAim const aim = aimAt(*c.state, c.elev);
            std::optional<WeaponBoxPose> const box =
                weaponBoxPoses(*c.state, aim, k_now)[c.state->live.slots.current];
            ASSERT_TRUE(box.has_value());
            expectBoxNear(heldWeaponPose(*c.state, aim), *box, 1e-9 * mm, 1e-12);
        }
    }
}

// Acceptance 4: during a side-arm reload the right arm is the settled right arm of the same state
// without a reload, posed at the reload hold aim.
TEST(ReloadPoseArmTest, TheRightArmIsTheSettledRightArmAtTheReloadHoldAim) {
    for (suit::SuitType const suit : k_suits) {
        for (WeaponType const w : k_side_arms) {
            for (double const elev : {-85.0, k_outside_every_band_deg, 0.0, 85.0}) {
                for (double const p : {0.0, 0.1, 0.5, 0.9}) {
                    SCOPED_TRACE(label(suit, w) + " elev " + std::to_string(elev) + " p " +
                                 std::to_string(p));
                    PlayerState const state = reloadingAt(suit, w, p);
                    WeaponAim const aim = aimAt(state, elev);
                    WeaponAim const held = reloadHoldAim(state, aim, k_now);
                    expectArmNear(humanArmPoses(withoutReload(state), held, k_now).right,
                                  humanArmPoses(state, aim, k_now).right);
                }
            }
        }
    }
}

// Acceptance 3 for the arms: a shotgun break and a pistol on another carrier keep the right arm
// of no reload at the view aim.
TEST(ReloadPoseArmTest, AShotgunBreakKeepsTheRightArmOfNoReload) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState state = holding(suit, WeaponType::k_shotgun);
        state.live.slots.cooldown_remaining[k_index] =
            scaled(weapon::describe(WeaponType::k_shotgun).cooldown, 0.5);
        WeaponAim const aim = aimAt(state, k_outside_every_band_deg);
        expectArmNear(humanArmPoses(withoutReload(state), aim, k_now).right,
                      humanArmPoses(state, aim, k_now).right);
    }
}

// Acceptance 5: in the hold window the left wrist is on the reload target of the gun posed at the
// reload hold aim (the magazine's or drum's palm target), clamped to reach.
TEST(ReloadPoseArmTest, TheLeftHandWorksOnTheGunAtTheReloadHoldAim) {
    for (suit::SuitType const suit : k_suits) {
        BodyProportions const& body = suitGeometry(suit).body_proportions;
        Length const reach = MilliMeterF64{body.upper_arm_length + body.forearm_length};
        for (WeaponType const w : k_side_arms) {
            for (double const elev : {-85.0, k_outside_every_band_deg, 0.0, 85.0}) {
                for (double const p : {0.2, 0.35, 0.5, 0.65, 0.79}) {
                    SCOPED_TRACE(label(suit, w) + " elev " + std::to_string(elev) + " p " +
                                 std::to_string(p));
                    PlayerState const state = reloadingAt(suit, w, p);
                    WeaponAim const aim = aimAt(state, elev);
                    HumanArmPose const left = humanArmPoses(state, aim, k_now).left;
                    ASSERT_EQ(left.hold, HandHold::k_reload);
                    WeaponBoxPose const gun =
                        firingWeaponPose(state, reloadHoldAim(state, aim, k_now), k_slot);
                    Vec3<Length> const x = w == WeaponType::k_pistol
                                               ? detail::pistolMagazineHand(gun, suit, p).palm
                                               : detail::revolverDrumHand(gun, suit, p).palm;
                    expectVecNear(
                        detail::clampedToReach(left.shoulder,
                                               x - gun.forward * detail::wristToPalm(suit), reach),
                        left.wrist, 1e-6 * mm);
                    expectDirNear(gun.forward, left.hand_forward, 1e-9);
                }
            }
        }
    }
}

// The ease in moves the side-arm box continuously: per step of reload progress the centre moves at
// most 30 mm per degree of hold elevation the step moves.
TEST(ReloadPoseBoxTest, EasingInTheSideArmBoxMovesContinuously) {
    for (suit::SuitType const suit : k_suits) {
        for (WeaponType const w : k_side_arms) {
            for (double const view : {-85.0, 85.0}) {
                SCOPED_TRACE(label(suit, w) + " view " + std::to_string(view));
                std::optional<Vec3<Length>> previous_center;
                double previous_elev = 0.0;
                for (int i = 0; i <= 200; ++i) {
                    double const p = i * 1e-3;
                    PlayerState const state = reloadingAt(suit, w, p);
                    WeaponAim const aim = aimAt(state, view);
                    std::optional<WeaponBoxPose> const box =
                        weaponBoxPoses(state, aim, k_now)[k_index];
                    ASSERT_TRUE(box.has_value());
                    double const elev =
                        detail::aimElevationDeg(reloadHoldAim(state, aim, k_now).frame);
                    if (previous_center.has_value()) {
                        Length const bound = 30.0 * mm * std::abs(elev - previous_elev) + 1e-6 * mm;
                        EXPECT_LE(magnitude(box->center - *previous_center), bound) << "p " << p;
                    }
                    previous_center = box->center;
                    previous_elev = elev;
                }
            }
        }
    }
}

}  // namespace
}  // namespace unbound
