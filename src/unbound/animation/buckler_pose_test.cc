/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The raised buckler as drawn: bucklerOpenShare over the setup, the two radii's relations, the
// projector shell over the left fist (formula, containment of the fist and the grip, translation),
// the emitter lens on the knuckles (growth, placement, size relations, translation),
// the dome shell (formula, the block's half) and the slice arc; humanArmPoses' buckler rule and
// weaponBoxPoses' melee slot while the buckler is up. Relations only: every distance is read off
// the suit tables and the named functions.
#include "src/unbound/animation/buckler_pose.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/animation/hand_pose.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/buckler.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/buckler.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr auto k_melee_slot = static_cast<std::size_t>(InventorySlot::k_melee);
constexpr auto k_arm_slot = static_cast<std::size_t>(InventorySlot::k_arm);
constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr TickPoint k_deploy = tickFromNanos(500'000'000);
constexpr std::array<suit::SuitType, 3> k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                                                suit::SuitType::k_heavy};
inline constexpr MilliMeterF64 k_exact = 1e-6 * mm;
constexpr double k_axis_tol = 1e-9;
constexpr double k_pi = std::numbers::pi;

double rad(double deg) { return deg * k_pi / 180.0; }

// `suit`'s loadout with the buckler in the melee slot: light {pistol, disc launcher S}, medium
// {pistol, chaingun S, chaingun M}, heavy its default (shotgun, chaingun S, disc launcher M,
// mortar). Up (or not) since `k_deploy`.
PlayerState agent(suit::SuitType suit, bool up = true) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    if (suit == suit::SuitType::k_medium) {
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
            WeaponType::k_chaingun_m;
    }
    state.spawn.loadout.weapons[k_melee_slot] = WeaponType::k_buckler;
    state.live.melee.deployed = up;
    if (up) state.live.melee.deployed_at = k_deploy;
    return state;
}

void look(PlayerState& state, double yaw_rad, double pitch_deg) {
    state.live.look.view_yaw = yawToQuantum(yaw_rad);
    state.live.look.view_pitch = pitchToQuantum(rad(pitch_deg));
}

void setCurrent(PlayerState& state, InventorySlot slot) {
    state.live.slots.current = static_cast<std::uint8_t>(slot);
}

std::optional<InventorySlot> slotHolding(PlayerState const& state, WeaponType w) {
    for (std::size_t i = 1; i < k_arm_slot; ++i) {
        if (state.spawn.loadout.weapons[i] == w) return static_cast<InventorySlot>(i);
    }
    return std::nullopt;
}

std::optional<InventorySlot> tubeSlot(PlayerState const& state) {
    for (std::size_t i = 1; i < k_arm_slot; ++i) {
        auto const slot = static_cast<InventorySlot>(i);
        if (state.spawn.loadout.weapons[i] != WeaponType::k_none &&
            tubeSlotOf(state, slot).has_value()) {
            return slot;
        }
    }
    return std::nullopt;
}

// The plan's carriers per suit: pistol and disc launcher S (light), chaingun M (medium), mortar
// (heavy).
std::vector<WeaponType> carriers(suit::SuitType suit) {
    switch (suit) {
        case suit::SuitType::k_light:
            return {WeaponType::k_pistol, WeaponType::k_disc_launcher_s};
        case suit::SuitType::k_medium:
            return {WeaponType::k_chaingun_m};
        default:
            return {WeaponType::k_mortar};
    }
}

// Every up state the arm tests sweep: per suit, each carrier current, pitch -60, 0, +60.
template <typename F>
void forEachUpHold(F&& f) {
    for (suit::SuitType suit : k_suits) {
        for (WeaponType w : carriers(suit)) {
            for (double pitch : {-60.0, 0.0, 60.0}) {
                SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(suit) << " weapon "
                                                  << static_cast<int>(w) << " pitch " << pitch);
                PlayerState state = agent(suit);
                std::optional<InventorySlot> const slot = slotHolding(state, w);
                ASSERT_TRUE(slot.has_value());
                setCurrent(state, *slot);
                look(state, 0.0, pitch);
                f(state);
            }
        }
    }
}

void expectSamePoint(Vec3<Length> const& a, Vec3<Length> const& b, MilliMeterF64 tol = k_exact) {
    EXPECT_QUANTITY_NEAR(a.x, b.x, tol);
    EXPECT_QUANTITY_NEAR(a.y, b.y, tol);
    EXPECT_QUANTITY_NEAR(a.z, b.z, tol);
}

void expectSameDir(Vec3<double> const& a, Vec3<double> const& b, double tol = k_axis_tol) {
    EXPECT_NEAR(a.x, b.x, tol);
    EXPECT_NEAR(a.y, b.y, tol);
    EXPECT_NEAR(a.z, b.z, tol);
}

void expectSameBox(WeaponBoxPose const& a, WeaponBoxPose const& b) {
    expectSamePoint(a.center, b.center);
    expectSamePoint(a.half_extents, b.half_extents);
    expectSameDir(a.forward, b.forward);
    expectSameDir(a.right, b.right);
    expectSameDir(a.up, b.up);
}

void expectSameJoints(HumanArmPose const& a, HumanArmPose const& b) {
    expectSamePoint(a.shoulder, b.shoulder, 1e-9 * mm);
    expectSamePoint(a.elbow, b.elbow, 1e-9 * mm);
    expectSamePoint(a.wrist, b.wrist, 1e-9 * mm);
    expectSameDir(a.hand_forward, b.hand_forward, 1e-12);
    expectSameDir(a.hand_up, b.hand_up, 1e-12);
    EXPECT_EQ(a.grip, b.grip);
    EXPECT_DOUBLE_EQ(a.open_share, b.open_share);
}

void expectSameArm(HumanArmPose const& a, HumanArmPose const& b) {
    expectSameJoints(a, b);
    EXPECT_EQ(a.hold, b.hold);
}

// The eight corners of `box` (half extents in the weapon-box convention: x right, y up, z
// forward).
std::array<Vec3<Length>, 8> corners(WeaponBoxPose const& box) {
    std::array<Vec3<Length>, 8> out{};
    std::size_t n = 0;
    for (double sr : {-1.0, 1.0}) {
        for (double su : {-1.0, 1.0}) {
            for (double sf : {-1.0, 1.0}) {
                out[n++] = box.center + box.right * (sr * box.half_extents.x) +
                           box.up * (su * box.half_extents.y) +
                           box.forward * (sf * box.half_extents.z);
            }
        }
    }
    return out;
}

// --- bucklerOpenShare ---

TEST(BucklerOpenShare, RunsFromTheCommitToTheSetupsEnd) {
    PlayerState const state = agent(suit::SuitType::k_light);
    EXPECT_EQ(bucklerOpenShare(state, k_deploy - 1 * ns), 0.0);
    EXPECT_EQ(bucklerOpenShare(state, k_deploy), 0.0);
    EXPECT_DOUBLE_EQ(bucklerOpenShare(state, k_deploy + k_buckler_setup / 2), 0.5);
    EXPECT_LT(bucklerOpenShare(state, k_deploy + k_buckler_setup - 1 * ns), 1.0);
    EXPECT_EQ(bucklerOpenShare(state, k_deploy + k_buckler_setup), 1.0);
    EXPECT_EQ(bucklerOpenShare(state, k_deploy + 1'000'000'000 * ns), 1.0);
}

std::array<TickPoint, 6> shareSamples() {
    return {k_deploy - 1 * ns,
            k_deploy,
            k_deploy + k_buckler_setup / 2,
            k_deploy + k_buckler_setup - 1 * ns,
            k_deploy + k_buckler_setup,
            k_deploy + 1'000'000'000 * ns};
}

TEST(BucklerOpenShare, NonDecreasing) {
    PlayerState const state = agent(suit::SuitType::k_light);
    double prev = 0.0;
    for (TickPoint now : shareSamples()) {
        double const s = bucklerOpenShare(state, now);
        EXPECT_GE(s, prev);
        prev = s;
    }
}

TEST(BucklerOpenShare, ZeroWhenDownUnstampedOrNotABuckler) {
    PlayerState down = agent(suit::SuitType::k_light);
    down.live.melee.deployed = false;
    PlayerState unstamped = agent(suit::SuitType::k_light);
    unstamped.live.melee.deployed_at.reset();
    PlayerState lance = agent(suit::SuitType::k_light);
    lance.spawn.loadout.weapons[k_melee_slot] = WeaponType::k_speed_lance;
    for (TickPoint now : shareSamples()) {
        EXPECT_EQ(bucklerOpenShare(down, now), 0.0);
        EXPECT_EQ(bucklerOpenShare(unstamped, now), 0.0);
        EXPECT_EQ(bucklerOpenShare(lance, now), 0.0);
    }
}

TEST(BucklerOpenShare, OneExactlyWhenBlocking) {
    PlayerState const state = agent(suit::SuitType::k_light);
    for (TickPoint now : shareSamples()) {
        EXPECT_EQ(bucklerOpenShare(state, now) == 1.0, bucklerBlocking(state, now));
    }
}

// --- radii ---

TEST(BucklerRadii, DomeExceedsHalfTheCapsule) {
    for (suit::SuitType suit : k_suits) {
        EXPECT_GT(bucklerDomeRadius(suit), suitCapsule(suit).heightMm() / 2.0);
    }
}

TEST(BucklerRadii, ProjectorGrowsWithTheSuit) {
    EXPECT_LT(bucklerProjectorRadius(suit::SuitType::k_light),
              bucklerProjectorRadius(suit::SuitType::k_medium));
    EXPECT_LT(bucklerProjectorRadius(suit::SuitType::k_medium),
              bucklerProjectorRadius(suit::SuitType::k_heavy));
}

// --- bucklerProjectorShell ---

TEST(BucklerProjectorShell, NoneWhenDownOrAtTheCommit) {
    for (suit::SuitType suit : k_suits) {
        PlayerState const up = agent(suit);
        HumanArmPose const left = humanArmPoses(up, weaponAimOf(up), k_now).left;
        EXPECT_FALSE(bucklerProjectorShell(up, left, k_deploy).has_value());
        PlayerState down = up;
        down.live.melee.deployed = false;
        EXPECT_FALSE(bucklerProjectorShell(down, left, k_now).has_value());
    }
}

TEST(BucklerProjectorShell, AtTheWristAlongTheHand) {
    for (suit::SuitType suit : k_suits) {
        PlayerState const state = agent(suit);
        HumanArmPose const left = humanArmPoses(state, weaponAimOf(state), k_now).left;
        for (double s : {0.5, 1.0}) {
            SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(suit) << " s " << s);
            TickPoint const now =
                s == 1.0 ? k_deploy + k_buckler_setup : k_deploy + k_buckler_setup / 2;
            std::optional<BucklerShell> const shell = bucklerProjectorShell(state, left, now);
            ASSERT_TRUE(shell.has_value());
            expectSamePoint(shell->center, left.wrist);
            expectSameDir(shell->pole, left.hand_forward, 1e-12);
            EXPECT_QUANTITY_NEAR(shell->radius, bucklerProjectorRadius(suit) * s, 1e-9 * mm);
            EXPECT_DOUBLE_EQ(shell->open, s);
        }
    }
}

TEST(BucklerProjectorShell, FullShellHoldsTheFistAndTheGrip) {
    for (suit::SuitType suit : k_suits) {
        WeaponType const w = carriers(suit).front();
        for (double pitch : {-60.0, 0.0, 60.0}) {
            SCOPED_TRACE(::testing::Message()
                         << "suit " << static_cast<int>(suit) << " pitch " << pitch);
            PlayerState state = agent(suit);
            std::optional<InventorySlot> const slot = slotHolding(state, w);
            ASSERT_TRUE(slot.has_value());
            setCurrent(state, *slot);
            look(state, 0.0, pitch);
            TickPoint const now = k_deploy + k_buckler_setup;
            WeaponAim const aim = weaponAimOf(state);
            HumanArmPose const left = humanArmPoses(state, aim, now).left;
            std::optional<BucklerShell> const shell = bucklerProjectorShell(state, left, now);
            ASSERT_TRUE(shell.has_value());
            ASSERT_EQ(shell->open, 1.0);
            std::vector<WeaponBoxPose> boxes;
            for (WeaponBoxPose const& part : humanHandPoses(state, aim, now).left.parts) {
                boxes.push_back(part);
            }
            auto const poses = weaponBoxPoses(state, aim, now);
            ASSERT_TRUE(poses[k_melee_slot].has_value());
            boxes.push_back(*poses[k_melee_slot]);
            for (WeaponBoxPose const& box : boxes) {
                for (Vec3<Length> const& c : corners(box)) {
                    EXPECT_LE(magnitude(c - shell->center), shell->radius + 1e-6 * mm);
                    EXPECT_GE(dot(c - shell->center, shell->pole), -1e-6 * mm);
                }
            }
        }
    }
}

TEST(BucklerProjectorShell, TranslatingTheArmTranslatesTheCentre) {
    for (suit::SuitType suit : k_suits) {
        PlayerState const state = agent(suit);
        HumanArmPose const left = humanArmPoses(state, weaponAimOf(state), k_now).left;
        Vec3<Length> const delta{1234.0 * mm, -567.0 * mm, 89.0 * mm};
        HumanArmPose moved = left;
        moved.shoulder = moved.shoulder + delta;
        moved.elbow = moved.elbow + delta;
        moved.wrist = moved.wrist + delta;
        std::optional<BucklerShell> const a = bucklerProjectorShell(state, left, k_now);
        std::optional<BucklerShell> const b = bucklerProjectorShell(state, moved, k_now);
        ASSERT_TRUE(a && b);
        expectSamePoint(a->center + delta, b->center);
        expectSameDir(a->pole, b->pole, 1e-12);
        EXPECT_QUANTITY_NEAR(a->radius, b->radius, 1e-9 * mm);
    }
}

// --- bucklerEmitter ---

// The time at which the setup has run share `s` (in [0, 1]) of `k_buckler_setup`, rounded to the
// nanosecond.
TickPoint setupAt(double s) {
    double const setup_ns = static_cast<double>(k_buckler_setup.numerical_value_in(ns));
    return k_deploy + static_cast<std::int64_t>(std::llround(s * setup_ns)) * ns;
}

// Where the closed fist's foremost plane meets the back of the hand, on the hand's middle line.
Vec3<Length> emitterCrease(suit::SuitType suit, HumanArmPose const& arm) {
    auto const& hand = suitHand(suit);
    Length const ahead =
        MilliMeterF64{hand.wrist_to_palm + hand.palm_half.forward +
                      hand.digits[static_cast<std::size_t>(Digit::k_index)].half_thickness};
    Length const above = MilliMeterF64{hand.palm_half.up};
    return arm.wrist + arm.hand_forward * ahead + arm.hand_up * above;
}

// A left arm built by hand, away from any pose function: the wrist off the origin, the hand
// pointing up and to the side.
HumanArmPose handBuiltArm() {
    HumanArmPose arm = HumanArmPose{};
    arm.shoulder = Vec3<Length>{100.0 * mm, 200.0 * mm, 1500.0 * mm};
    arm.elbow = Vec3<Length>{250.0 * mm, 150.0 * mm, 1300.0 * mm};
    arm.wrist = Vec3<Length>{400.0 * mm, -50.0 * mm, 1200.0 * mm};
    arm.hand_forward = normalized(Vec3<double>{1.0, 2.0, 2.0});
    arm.hand_up = normalized(Vec3<double>{-2.0, 1.0, 0.0});
    return arm;
}

// Per suit: the buckler arm from humanArmPoses and the hand-built arm.
template <typename F>
void forEachEmitterArm(F&& f) {
    for (suit::SuitType suit : k_suits) {
        PlayerState const state = agent(suit);
        HumanArmPose const raised = humanArmPoses(state, weaponAimOf(state), k_now).left;
        ASSERT_EQ(raised.hold, HandHold::k_buckler);
        for (HumanArmPose const& arm : {raised, handBuiltArm()}) {
            SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(suit));
            f(state, arm);
        }
    }
}

TEST(BucklerEmitter, NoneWhenDownUnstampedOrAtTheCommit) {
    forEachEmitterArm([](PlayerState const& state, HumanArmPose const& arm) {
        EXPECT_FALSE(bucklerEmitter(state, arm, k_deploy).has_value());
        EXPECT_FALSE(bucklerEmitter(state, arm, k_deploy - 1 * ns).has_value());
        PlayerState down = state;
        down.live.melee.deployed = false;
        EXPECT_FALSE(bucklerEmitter(down, arm, k_now).has_value());
        PlayerState unstamped = state;
        unstamped.live.melee.deployed_at.reset();
        EXPECT_FALSE(bucklerEmitter(unstamped, arm, k_now).has_value());
    });
}

TEST(BucklerEmitter, RadiusAndCentreOffsetAreLinearInTheShare) {
    forEachEmitterArm([](PlayerState const& state, HumanArmPose const& arm) {
        std::optional<BucklerEmitter> const full = bucklerEmitter(state, arm, setupAt(1.0));
        ASSERT_TRUE(full.has_value());
        EXPECT_DOUBLE_EQ(full->open, 1.0);
        TickPoint const quarter = k_deploy + k_buckler_setup / 4;
        for (TickPoint now : {setupAt(0.5), quarter, k_deploy + k_buckler_setup - 1 * ns}) {
            double const s = bucklerOpenShare(state, now);
            ASSERT_GT(s, 0.0);
            ASSERT_LT(s, 1.0);
            std::optional<BucklerEmitter> const e = bucklerEmitter(state, arm, now);
            ASSERT_TRUE(e.has_value());
            EXPECT_DOUBLE_EQ(e->open, s);
            EXPECT_QUANTITY_NEAR(e->radius, full->radius * s, 1e-9 * mm);
            Vec3<Length> const crease = emitterCrease(state.spawn.suit_type, arm);
            expectSamePoint(e->center - crease, (full->center - crease) * s, 1e-9 * mm);
        }
    });
}

TEST(BucklerEmitter, FullLensIsSmallAndInsideTheProjectorShell) {
    forEachEmitterArm([](PlayerState const& state, HumanArmPose const& arm) {
        suit::SuitType const suit = state.spawn.suit_type;
        TickPoint const now = setupAt(1.0);
        std::optional<BucklerEmitter> const e = bucklerEmitter(state, arm, now);
        std::optional<BucklerShell> const shell = bucklerProjectorShell(state, arm, now);
        ASSERT_TRUE(e && shell);
        EXPECT_GT(e->radius, 0.0 * mm);
        EXPECT_LT(e->radius, bucklerProjectorRadius(suit) / 4.0);
        EXPECT_LE(magnitude(e->center - shell->center), shell->radius + 1e-6 * mm);
        EXPECT_GE(dot(e->center - shell->center, shell->pole), -1e-6 * mm);
    });
}

TEST(BucklerEmitter, FullRadiusGrowsWithTheSuit) {
    HumanArmPose const arm = handBuiltArm();
    auto full = [&](suit::SuitType suit) {
        std::optional<BucklerEmitter> const e = bucklerEmitter(agent(suit), arm, setupAt(1.0));
        EXPECT_TRUE(e.has_value());
        return e ? e->radius : Length{0.0 * mm};
    };
    EXPECT_LT(full(suit::SuitType::k_light), full(suit::SuitType::k_medium));
    EXPECT_LT(full(suit::SuitType::k_medium), full(suit::SuitType::k_heavy));
}

TEST(BucklerEmitter, SeatedOnTheFistFrontUnderTheBackOfTheHand) {
    forEachEmitterArm([](PlayerState const& state, HumanArmPose const& arm) {
        Vec3<Length> const crease = emitterCrease(state.spawn.suit_type, arm);
        for (double s : {0.5, 1.0}) {
            std::optional<BucklerEmitter> const e = bucklerEmitter(state, arm, setupAt(s));
            ASSERT_TRUE(e.has_value());
            Vec3<Length> const offset = e->center - crease;
            EXPECT_QUANTITY_NEAR(dot(offset, arm.hand_up), -e->radius, k_exact);
            EXPECT_QUANTITY_NEAR(dot(offset, arm.hand_forward),
                                 e->radius * k_buckler_emitter_proud_share, k_exact);
            EXPECT_QUANTITY_NEAR(dot(offset, cross(arm.hand_forward, arm.hand_up)), 0.0 * mm,
                                 k_exact);
            EXPECT_GT(magnitude(offset), e->radius);
        }
    });
}

TEST(BucklerEmitter, TranslatingTheArmTranslatesTheCentre) {
    forEachEmitterArm([](PlayerState const& state, HumanArmPose const& arm) {
        Vec3<Length> const delta{1234.0 * mm, -567.0 * mm, 89.0 * mm};
        HumanArmPose moved = arm;
        moved.shoulder = moved.shoulder + delta;
        moved.elbow = moved.elbow + delta;
        moved.wrist = moved.wrist + delta;
        std::optional<BucklerEmitter> const a = bucklerEmitter(state, arm, k_now);
        std::optional<BucklerEmitter> const b = bucklerEmitter(state, moved, k_now);
        ASSERT_TRUE(a && b);
        expectSamePoint(a->center + delta, b->center);
        EXPECT_QUANTITY_NEAR(a->radius, b->radius, 1e-9 * mm);
        EXPECT_DOUBLE_EQ(a->open, b->open);
    });
}

// Distance from `p` to the solid box `box` (half extents: x right, y up, z forward).
Length distanceToBox(Vec3<Length> const& p, WeaponBoxPose const& box) {
    Vec3<Length> const d = p - box.center;
    auto excess = [](Length along, Length half) {
        Length const a = along < 0.0 * mm ? -along : along;
        return a > half ? a - half : Length{0.0 * mm};
    };
    Length const x = excess(dot(d, box.right), box.half_extents.x);
    Length const y = excess(dot(d, box.up), box.half_extents.y);
    Length const z = excess(dot(d, box.forward), box.half_extents.z);
    return magnitude(Vec3<Length>{x, y, z});
}

TEST(BucklerEmitter, ClearOfTheWristLaserStudByTheDocumentedMargin) {
    for (suit::SuitType suit : k_suits) {
        for (double pitch : {-60.0, 0.0, 60.0}) {
            PlayerState state = agent(suit);
            look(state, 0.0, pitch);
            for (TickPoint now : {setupAt(0.1), setupAt(0.5), setupAt(1.0), k_now}) {
                SCOPED_TRACE(::testing::Message()
                             << "suit " << static_cast<int>(suit) << " pitch " << pitch << " share "
                             << bucklerOpenShare(state, now));
                WeaponAim const aim = weaponAimOf(state);
                HumanArmPose const left = humanArmPoses(state, aim, now).left;
                std::optional<BucklerEmitter> const e = bucklerEmitter(state, left, now);
                ASSERT_TRUE(e.has_value());
                WeaponBoxPose const stud = wristLaserBox(state, aim, now);
                double const p = k_buckler_emitter_proud_share;
                Length const gap = distanceToBox(e->center, stud) - e->radius;
                EXPECT_GT(gap, 0.0 * mm);
                EXPECT_QUANTITY_NEAR(gap, e->radius * (std::sqrt(1.0 + p * p) - 1.0), k_exact);
                // The nearest point of the stud is the crease K.
                EXPECT_QUANTITY_NEAR(magnitude(e->center - emitterCrease(suit, left)),
                                     distanceToBox(e->center, stud), k_exact);
            }
        }
    }
}

TEST(BucklerEmitter, NoPointAboveTheBackOfTheHand) {
    forEachEmitterArm([](PlayerState const& state, HumanArmPose const& arm) {
        Vec3<Length> const crease = emitterCrease(state.spawn.suit_type, arm);
        for (double s : {0.1, 0.5, 1.0}) {
            std::optional<BucklerEmitter> const e = bucklerEmitter(state, arm, setupAt(s));
            ASSERT_TRUE(e.has_value());
            EXPECT_QUANTITY_NEAR(dot(e->center - crease, arm.hand_up) + e->radius, 0.0 * mm,
                                 k_exact);
        }
    });
}

TEST(BucklerEmitter, SunkIntoTheFingersFromHalfSetupOn) {
    forEachEmitterArm([](PlayerState const& state, HumanArmPose const& arm) {
        suit::SuitType const suit = state.spawn.suit_type;
        Vec3<Length> const palm = palmCenter(suit, arm);
        for (double s : {0.5, 0.75, 1.0}) {
            SCOPED_TRACE(::testing::Message() << "s " << s);
            std::optional<BucklerEmitter> const e = bucklerEmitter(state, arm, setupAt(s));
            ASSERT_TRUE(e.has_value());
            EXPECT_GT(2.0 * e->radius, MilliMeterF64{suitHand(suit).palm_half.up});
            // The lens's lowest point lies below the fingers' top (the plane u = 0 about the palm).
            EXPECT_LT(dot(e->center - palm, arm.hand_up) - e->radius, 0.0 * mm);
        }
    });
}

// --- bucklerDomeShell ---

TEST(BucklerDomeShell, NoneWhenDownOrAtTheCommit) {
    PlayerState const up = agent(suit::SuitType::k_medium);
    EXPECT_FALSE(bucklerDomeShell(up, k_deploy).has_value());
    PlayerState down = up;
    down.live.melee.deployed = false;
    EXPECT_FALSE(bucklerDomeShell(down, k_now).has_value());
}

TEST(BucklerDomeShell, CentredOnTheCapsuleFacingTheViewWithAFixedRadius) {
    for (suit::SuitType suit : k_suits) {
        PlayerState state = agent(suit);
        look(state, 1.0, 30.0);
        Vec3<double> const c = bucklerCentreMm(state);
        for (double s : {0.5, 1.0}) {
            SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(suit) << " s " << s);
            TickPoint const now =
                s == 1.0 ? k_deploy + k_buckler_setup : k_deploy + k_buckler_setup / 2;
            std::optional<BucklerShell> const shell = bucklerDomeShell(state, now);
            ASSERT_TRUE(shell.has_value());
            expectSamePoint(shell->center,
                            Vec3<Length>{MilliMeterF64{c.x * mm}, MilliMeterF64{c.y * mm},
                                         MilliMeterF64{c.z * mm}});
            expectSameDir(shell->pole, aimDirFromViewAngles(state), 1e-12);
            EXPECT_QUANTITY_NEAR(shell->radius, bucklerDomeRadius(suit), 1e-9 * mm);
            EXPECT_DOUBLE_EQ(shell->open, s);
        }
    }
}

TEST(BucklerDomeShell, SameHalfAsTheBlock) {
    for (double pitch : {0.0, 45.0, -60.0}) {
        PlayerState state = agent(suit::SuitType::k_medium);
        look(state, 0.0, pitch);
        std::optional<BucklerShell> const shell = bucklerDomeShell(state, k_now);
        ASSERT_TRUE(shell.has_value());
        int count = 0;
        for (int x = -1; x <= 1; ++x) {
            for (int y = -1; y <= 1; ++y) {
                for (int z = -1; z <= 1; ++z) {
                    if (x == 0 && y == 0 && z == 0) continue;
                    ++count;
                    SCOPED_TRACE(::testing::Message()
                                 << "pitch " << pitch << " u " << x << "," << y << "," << z);
                    Vec3<double> const t{x * 1000.0, y * 1000.0, z * 1000.0};
                    Vec3<double> const p = shell->pole;
                    bool const in_dome = p.x * t.x + p.y * t.y + p.z * t.z > 0.0;
                    EXPECT_EQ(in_dome, bucklerCovers(state, t));
                }
            }
        }
        EXPECT_EQ(count, 26);
    }
}

// --- bucklerFullDomeShell ---

void expectSameShell(BucklerShell const& a, BucklerShell const& b) {
    expectSamePoint(a.center, b.center);
    expectSameDir(a.pole, b.pole, 1e-12);
    EXPECT_QUANTITY_NEAR(a.radius, b.radius, 1e-9 * mm);
    EXPECT_DOUBLE_EQ(a.open, b.open);
}

TEST(BucklerFullDomeShell, EqualsTheDomeOfAnUpBucklerPastTheSetup) {
    for (suit::SuitType suit : k_suits) {
        for (double pitch : {-60.0, 0.0, 45.0}) {
            SCOPED_TRACE(::testing::Message()
                         << "suit " << static_cast<int>(suit) << " pitch " << pitch);
            PlayerState state = agent(suit);
            look(state, 1.0, pitch);
            for (TickPoint now : {k_deploy + k_buckler_setup, k_now}) {
                std::optional<BucklerShell> const dome = bucklerDomeShell(state, now);
                ASSERT_TRUE(dome.has_value());
                expectSameShell(bucklerFullDomeShell(state), *dome);
            }
        }
    }
}

TEST(BucklerFullDomeShell, SetWhenTheBucklerIsDownAtFullOpenFacingTheView) {
    for (suit::SuitType suit : k_suits) {
        SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(suit));
        PlayerState up = agent(suit);
        look(up, -0.5, 20.0);
        PlayerState down = agent(suit, false);
        look(down, -0.5, 20.0);
        EXPECT_FALSE(bucklerDomeShell(down, k_now).has_value());
        BucklerShell const full = bucklerFullDomeShell(down);
        EXPECT_DOUBLE_EQ(full.open, 1.0);
        std::optional<BucklerShell> const up_dome = bucklerDomeShell(up, k_now);
        ASSERT_TRUE(up_dome.has_value());
        EXPECT_QUANTITY_NEAR(full.radius, up_dome->radius, 1e-9 * mm);
        expectSameDir(full.pole, aimDirFromViewAngles(down), 1e-12);
    }
}

// --- bucklerSliceArc ---

Slice sliceAlong(Vec3<double> const& d) {
    return Slice{.origin = {0.0, 0.0, 0.0}, .direction = Vec3d{d.x, d.y, d.z}};
}

void expectArc(Vec3<double> const& pole, Slice const& slice, double first, double second) {
    std::optional<std::pair<double, double>> const arc = bucklerSliceArc(pole, slice);
    ASSERT_TRUE(arc.has_value());
    EXPECT_NEAR(arc->first, first, 1e-12);
    EXPECT_NEAR(arc->second, second, 1e-12);
}

TEST(BucklerSliceArc, AxisPolesAlongX) {
    Slice const x = sliceAlong({1.0, 0.0, 0.0});
    expectArc({1.0, 0.0, 0.0}, x, -k_pi / 2, k_pi / 2);
    expectArc({-1.0, 0.0, 0.0}, x, k_pi / 2, 3 * k_pi / 2);
    expectArc({0.0, 0.0, 1.0}, x, 0.0, k_pi);
    expectArc({0.0, 0.0, -1.0}, x, -k_pi, 0.0);
}

TEST(BucklerSliceArc, PoleAcrossTheSliceHasNoArc) {
    Slice const x = sliceAlong({1.0, 0.0, 0.0});
    EXPECT_FALSE(bucklerSliceArc({0.0, 1.0, 0.0}, x).has_value());
    EXPECT_TRUE(bucklerSliceArc(normalized(Vec3<double>{0.0, 1.0, 2e-6}), x).has_value());
    EXPECT_FALSE(bucklerSliceArc(normalized(Vec3<double>{0.0, 1.0, 5e-7}), x).has_value());
}

TEST(BucklerSliceArc, ReadsTheSliceDirection) {
    expectArc({0.0, 1.0, 0.0}, sliceAlong({0.0, 1.0, 0.0}), -k_pi / 2, k_pi / 2);
    Slice moved = sliceAlong({0.0, 1.0, 0.0});
    moved.origin = {500.0, -20.0, 7.0};
    expectArc({0.0, 1.0, 0.0}, moved, -k_pi / 2, k_pi / 2);
}

TEST(BucklerSliceArc, HalfTurnWideCentredOnThePole) {
    std::array<Slice, 3> const slices{sliceAlong({1.0, 0.0, 0.0}), sliceAlong({0.0, 1.0, 0.0}),
                                      sliceAlong(normalized(Vec3<double>{1.0, -2.0, 0.0}))};
    for (Slice const& slice : slices) {
        for (double yaw = -3.0; yaw <= 3.0; yaw += 0.5) {
            for (double pitch = -1.5; pitch <= 1.5; pitch += 0.25) {
                Vec3<double> const pole{std::cos(pitch) * std::cos(yaw),
                                        std::cos(pitch) * std::sin(yaw), std::sin(pitch)};
                std::optional<std::pair<double, double>> const arc = bucklerSliceArc(pole, slice);
                double const h = pole.x * slice.direction.x + pole.y * slice.direction.y;
                if (std::hypot(h, pole.z) < 1e-6) continue;
                SCOPED_TRACE(::testing::Message() << "yaw " << yaw << " pitch " << pitch);
                ASSERT_TRUE(arc.has_value());
                EXPECT_NEAR(arc->second - arc->first, k_pi, 1e-12);
                EXPECT_GE(arc->first, -1.5 * k_pi - 1e-12);
                EXPECT_LE(arc->first, 0.5 * k_pi + 1e-12);
                EXPECT_GE(arc->second, -0.5 * k_pi - 1e-12);
                EXPECT_LE(arc->second, 1.5 * k_pi + 1e-12);
                double const mid = 0.5 * (arc->first + arc->second);
                double const len = std::hypot(h, pole.z);
                EXPECT_NEAR(std::cos(mid), h / len, 1e-9);
                EXPECT_NEAR(std::sin(mid), pole.z / len, 1e-9);
            }
        }
    }
}

// --- humanArmPoses while up ---

TEST(HumanArmPosesBuckler, LeftFistHoldsTheBuckler) {
    forEachUpHold([](PlayerState const& state) {
        HumanArmPose const left = humanArmPoses(state, weaponAimOf(state), k_now).left;
        EXPECT_EQ(left.hold, HandHold::k_buckler);
        EXPECT_EQ(left.grip, HandGrip::k_fist);
        EXPECT_EQ(left.open_share, 0.0);
    });
}

TEST(HumanArmPosesBuckler, PalmOnTheLaserTargetPointingAlongTheAimBackUp) {
    forEachUpHold([](PlayerState const& state) {
        suit::SuitType const suit = state.spawn.suit_type;
        WeaponAim const aim = weaponAimOf(state);
        HumanArmPose const left = humanArmPoses(state, aim, k_now).left;
        BodyProportions const& p = suitGeometry(suit).body_proportions;
        Length const reach = MilliMeterF64{p.upper_arm_length} + MilliMeterF64{p.forearm_length};
        Length const out =
            reach * k_laser_reach_fraction + MilliMeterF64{suitHand(suit).wrist_to_palm};
        expectSamePoint(palmCenter(suit, left), left.shoulder + aim.frame * out);
        expectSameDir(left.hand_forward, aim.frame);
        EXPECT_NEAR(dot(left.hand_up, left.hand_up), 1.0, k_axis_tol);
        EXPECT_NEAR(dot(left.hand_up, aim.frame), 0.0, k_axis_tol);
        EXPECT_GT(left.hand_up.z, 0.0);
        EXPECT_NEAR(cross(aim.frame, left.hand_up).z, 0.0, k_axis_tol);
        EXPECT_QUANTITY_NEAR(magnitude(left.elbow - left.shoulder),
                             MilliMeterF64{p.upper_arm_length}, k_exact);
        EXPECT_QUANTITY_NEAR(magnitude(left.wrist - left.elbow), MilliMeterF64{p.forearm_length},
                             k_exact);
    });
}

TEST(HumanArmPosesBuckler, LeftArmIsTheLaserArmOnASettledHold) {
    forEachUpHold([](PlayerState const& state) {
        PlayerState laser = state;
        laser.live.melee.deployed = false;
        laser.live.melee.deployed_at.reset();
        laser.live.look.laser_on = true;
        laser.live.look.laser_warmup_ns = k_laser_warmup_ns;
        HumanArmPose const a = humanArmPoses(state, weaponAimOf(state), k_now).left;
        HumanArmPose const b = humanArmPoses(laser, weaponAimOf(laser), k_now).left;
        expectSameJoints(a, b);
        EXPECT_EQ(a.hold, HandHold::k_buckler);
        EXPECT_EQ(b.hold, HandHold::k_laser);
    });
}

void expectRightArmUnchanged(PlayerState const& up) {
    PlayerState down = up;
    down.live.melee.deployed = false;
    HumanArmPose const a = humanArmPoses(up, weaponAimOf(up), k_now).right;
    HumanArmPose const b = humanArmPoses(down, weaponAimOf(down), k_now).right;
    expectSameArm(a, b);
}

TEST(HumanArmPosesBuckler, RightArmIsTheBucklerDownRightArm) {
    forEachUpHold([](PlayerState const& state) { expectRightArmUnchanged(state); });
    for (suit::SuitType suit : k_suits) {
        SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(suit));
        PlayerState const base = agent(suit);
        std::optional<InventorySlot> const tube = tubeSlot(base);
        ASSERT_TRUE(tube.has_value());
        std::optional<InventorySlot> const side = sidearmSlot(base);
        ASSERT_TRUE(side.has_value());
        for (InventorySlot slot : {*tube, *side}) {
            SCOPED_TRACE(::testing::Message() << "mid-switch to slot " << static_cast<int>(slot));
            PlayerState state = base;
            setCurrent(state, slot);
            state.live.slots.switched_at =
                k_now - slotSwitchDuration(suit, state.spawn.loadout.weapons, slot) / 2;
            expectRightArmUnchanged(state);
        }
    }
}

TEST(HumanArmPosesBuckler, NotUpNeverHoldsTheBuckler) {
    forEachUpHold([](PlayerState const& state) {
        PlayerState down = state;
        down.live.melee.deployed = false;
        PlayerState lance = state;
        lance.spawn.loadout.weapons[k_melee_slot] = WeaponType::k_speed_lance;
        for (PlayerState const* s : {&down, &lance}) {
            HumanArmPoses const arms = humanArmPoses(*s, weaponAimOf(*s), k_now);
            EXPECT_NE(arms.left.hold, HandHold::k_buckler);
            EXPECT_NE(arms.right.hold, HandHold::k_buckler);
        }
    });
}

// --- weaponBoxPoses while up ---

TEST(WeaponBoxPosesBuckler, MeleeBoxIsTheGripInTheFist) {
    forEachUpHold([](PlayerState const& state) {
        WeaponAim const aim = weaponAimOf(state);
        auto const poses = weaponBoxPoses(state, aim, k_now);
        ASSERT_TRUE(poses[k_melee_slot].has_value());
        expectSameBox(*poses[k_melee_slot],
                      meleeGripInHandBox(state.spawn.suit_type, WeaponType::k_buckler,
                                         humanArmPoses(state, aim, k_now).left));
    });
}

TEST(WeaponBoxPosesBuckler, NumberedSlotsAreTheBucklerDownOnes) {
    forEachUpHold([](PlayerState const& state) {
        PlayerState down = state;
        down.live.melee.deployed = false;
        auto const a = weaponBoxPoses(state, weaponAimOf(state), k_now);
        auto const b = weaponBoxPoses(down, weaponAimOf(down), k_now);
        for (std::size_t i = 1; i < k_arm_slot; ++i) {
            SCOPED_TRACE(::testing::Message() << "slot " << i);
            ASSERT_EQ(a[i].has_value(), b[i].has_value());
            if (a[i]) expectSameBox(*a[i], *b[i]);
        }
    });
}

TEST(WeaponBoxPosesBuckler, DownMeleeBoxRestsOnTheForearm) {
    forEachUpHold([](PlayerState const& state) {
        PlayerState down = state;
        down.live.melee.deployed = false;
        WeaponAim const aim = weaponAimOf(down);
        auto const poses = weaponBoxPoses(down, aim, k_now);
        ASSERT_TRUE(poses[k_melee_slot].has_value());
        expectSameBox(*poses[k_melee_slot], meleeSlotBox(down, aim, k_now));
    });
}

}  // namespace
}  // namespace unbound
