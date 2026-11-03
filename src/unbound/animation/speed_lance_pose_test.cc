// The drawn speed lance: speedLanceOut, the melee swing/stow progress for a hold-to-deploy weapon,
// weaponBoxPoses' melee slot while the lance is out, speedLancePose (axis, taper, rings, lit
// classes), speedLanceShaftBox, stateWithLook and an end-to-end smoke. Relations only: every
// threshold is read off speedLanceOneShotSpeed, every point off speedLanceAxis.
#include "src/unbound/animation/speed_lance_pose.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>

#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/speed_lance.hpp"
#include "unbound/kinematics/speed_lance.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/weapon/speed_lance.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr auto k_melee_slot = static_cast<std::size_t>(InventorySlot::k_melee);
constexpr auto k_weapon_1_slot = static_cast<std::size_t>(InventorySlot::k_weapon_1);
constexpr auto k_arm_slot = static_cast<std::size_t>(InventorySlot::k_arm);
constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr std::array<suit::SuitType, 3> k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                                                suit::SuitType::k_heavy};
inline constexpr MilliMeterF64 k_exact = 1e-6 * mm;
inline constexpr MilliMeterF64 k_line_tol = 0.01 * mm;

// `suit`'s default loadout with `melee` in the melee slot; for a hold-to-deploy weapon held out
// with the cooldown a commit tick leaves.
PlayerState agent(suit::SuitType suit, WeaponType melee = WeaponType::k_speed_lance,
                  bool deployed = true) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    state.spawn.loadout.weapons[k_melee_slot] = melee;
    state.live.melee.deployed = deployed;
    state.live.melee.cooldown_remaining = deployed ? meleeCooldown(melee) : NanosecondI64{0 * ns};
    return state;
}

void look(PlayerState& state, double yaw_deg, double pitch_deg) {
    state.live.look.view_yaw = yawToQuantum(yaw_deg * std::numbers::pi / 180.0);
    state.live.look.view_pitch = pitchToQuantum(pitch_deg * std::numbers::pi / 180.0);
}

void setVelocity(PlayerState& state, Vec3<double> const& dir, Speed u) {
    double const u_mm_s = u.numerical_value_in(mm / s);
    state.live.body.velocity = {std::llround(dir.x * u_mm_s) * mm / s,
                                std::llround(dir.y * u_mm_s) * mm / s,
                                std::llround(dir.z * u_mm_s) * mm / s};
}

WeaponAim aimOf(PlayerState const& state) {
    Vec3<double> const dir = aimDirFromViewAngles(state);
    return WeaponAim{dir, eyePoint(state) + dir * k_view_aim_distance_mm};
}

std::optional<WeaponBoxPose> meleeEntry(PlayerState const& state) {
    return weaponBoxPoses(state, aimOf(state), k_now)[k_melee_slot];
}

void expectSamePoint(Vec3<Length> const& a, Vec3<Length> const& b, MilliMeterF64 tol = k_exact) {
    EXPECT_QUANTITY_NEAR(a.x, b.x, tol);
    EXPECT_QUANTITY_NEAR(a.y, b.y, tol);
    EXPECT_QUANTITY_NEAR(a.z, b.z, tol);
}

void expectSameBox(WeaponBoxPose const& a, WeaponBoxPose const& b) {
    expectSamePoint(a.center, b.center);
    expectSamePoint(a.half_extents, b.half_extents);
    EXPECT_NEAR(a.forward.x, b.forward.x, 1e-9);
    EXPECT_NEAR(a.forward.y, b.forward.y, 1e-9);
    EXPECT_NEAR(a.forward.z, b.forward.z, 1e-9);
    EXPECT_NEAR(a.up.x, b.up.x, 1e-9);
    EXPECT_NEAR(a.up.y, b.up.y, 1e-9);
    EXPECT_NEAR(a.up.z, b.up.z, 1e-9);
}

std::array<bool, k_speed_lance_ring_count> litOf(SpeedLancePose const& pose) {
    std::array<bool, k_speed_lance_ring_count> lit{};
    for (std::size_t i = 0; i < k_speed_lance_ring_count; ++i) lit[i] = pose.rings[i].lit;
    return lit;
}

std::size_t litCount(SpeedLancePose const& pose) {
    std::size_t n = 0;
    for (SpeedLanceRing const& r : pose.rings) n += r.lit ? 1 : 0;
    return n;
}

bool litIsPrefix(SpeedLancePose const& pose) {
    bool seen_dark = false;
    for (SpeedLanceRing const& r : pose.rings) {
        if (r.lit && seen_dark) return false;
        if (!r.lit) seen_dark = true;
    }
    return true;
}

// --- speedLanceOut ---

TEST(SpeedLanceOut, TrueOnlyForTheDeployedLance) {
    EXPECT_TRUE(speedLanceOut(agent(suit::SuitType::k_light)));
    EXPECT_FALSE(speedLanceOut(agent(suit::SuitType::k_light, WeaponType::k_speed_lance, false)));
}

TEST(SpeedLanceOut, FalseForSwungMeleeWeaponsWhateverDeployedSays) {
    for (WeaponType w : {WeaponType::k_melee, WeaponType::k_shock_lance}) {
        PlayerState state = agent(suit::SuitType::k_light, w, false);
        state.live.melee.deployed = true;
        EXPECT_FALSE(speedLanceOut(state));
    }
}

// --- meleeSwingProgress / meleeStowProgress ---

// `w`'s cooldown values: full, inside the blade's swing window, past it into the stow, zero.
std::array<NanosecondI64, 4> cooldownSamples(WeaponType w) {
    NanosecondI64 const full = meleeCooldown(w);
    NanosecondI64 const swing = meleeOf(WeaponType::k_melee).swing;
    return {full, full - swing / 2, full - swing - k_melee_stow_duration / 2, 0 * ns};
}

TEST(MeleeProgress, NulloptForTheSpeedLanceAtEveryCooldown) {
    for (bool deployed : {true, false}) {
        for (NanosecondI64 cd : cooldownSamples(WeaponType::k_speed_lance)) {
            PlayerState state = agent(suit::SuitType::k_medium);
            state.live.melee.deployed = deployed;
            state.live.melee.cooldown_remaining = cd;
            EXPECT_FALSE(meleeSwingProgress(state).has_value());
            EXPECT_FALSE(meleeStowProgress(state).has_value());
        }
    }
}

TEST(MeleeProgress, SwungWeaponsStillReportSwingAndStow) {
    for (WeaponType w : {WeaponType::k_melee, WeaponType::k_shock_lance}) {
        PlayerState state = agent(suit::SuitType::k_medium, w, false);
        NanosecondI64 const full = meleeCooldown(w);
        NanosecondI64 const swing = meleeOf(w).swing;
        state.live.melee.cooldown_remaining = full - swing / 2;
        std::optional<double> const q = meleeSwingProgress(state);
        ASSERT_TRUE(q.has_value());
        EXPECT_GE(*q, 0.0);
        EXPECT_LE(*q, 1.0);
        state.live.melee.cooldown_remaining = full - swing - k_melee_stow_duration / 2;
        EXPECT_TRUE(meleeStowProgress(state).has_value());
    }
}

// --- weaponBoxPoses ---

TEST(WeaponBoxPosesLance, MeleeEntryEmptyWhileOut) {
    for (suit::SuitType suit : k_suits) {
        auto const poses = weaponBoxPoses(agent(suit), aimOf(agent(suit)), k_now);
        EXPECT_FALSE(poses[k_melee_slot].has_value());
        EXPECT_FALSE(poses[k_arm_slot].has_value());
    }
}

TEST(WeaponBoxPosesLance, RetractedLanceRestsLikeTheBlade) {
    PlayerState const lance = agent(suit::SuitType::k_light, WeaponType::k_speed_lance, false);
    PlayerState const blade = agent(suit::SuitType::k_light, WeaponType::k_melee, false);
    auto const poses = weaponBoxPoses(lance, aimOf(lance), k_now);
    std::optional<WeaponBoxPose> const blade_melee = meleeEntry(blade);
    ASSERT_TRUE(poses[k_melee_slot].has_value());
    ASSERT_TRUE(blade_melee.has_value());
    expectSameBox(*poses[k_melee_slot], *blade_melee);
    EXPECT_FALSE(poses[k_arm_slot].has_value());
}

TEST(WeaponBoxPosesLance, OtherSlotsUnchangedByDeploying) {
    PlayerState out = agent(suit::SuitType::k_light);
    ASSERT_NE(out.spawn.loadout.weapons[k_weapon_1_slot], WeaponType::k_none);
    out.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    PlayerState in = out;
    in.live.melee.deployed = false;
    auto const out_poses = weaponBoxPoses(out, aimOf(out), k_now);
    auto const in_poses = weaponBoxPoses(in, aimOf(in), k_now);
    ASSERT_TRUE(out_poses[k_weapon_1_slot].has_value());
    ASSERT_TRUE(in_poses[k_weapon_1_slot].has_value());
    expectSameBox(*out_poses[k_weapon_1_slot], *in_poses[k_weapon_1_slot]);
}

// --- speedLancePose ---

TEST(SpeedLancePose, NulloptUnlessOut) {
    EXPECT_FALSE(speedLancePose(agent(suit::SuitType::k_light, WeaponType::k_speed_lance, false))
                     .has_value());
    PlayerState blade = agent(suit::SuitType::k_light, WeaponType::k_melee, false);
    blade.live.melee.deployed = true;
    EXPECT_FALSE(speedLancePose(blade).has_value());
}

TEST(SpeedLancePose, GeometryOnTheSimAxis) {
    for (suit::SuitType suit : k_suits) {
        for (double yaw : {0.0, 90.0}) {
            for (double pitch : {0.0, 60.0, -60.0}) {
                PlayerState state = agent(suit);
                look(state, yaw, pitch);
                std::optional<SpeedLancePose> const pose = speedLancePose(state);
                ASSERT_TRUE(pose.has_value());
                SpeedLanceAxis const axis = speedLanceAxis(state);
                EXPECT_QUANTITY_EQ(axis.butt.x, pose->axis.butt.x);
                EXPECT_QUANTITY_EQ(axis.butt.y, pose->axis.butt.y);
                EXPECT_QUANTITY_EQ(axis.butt.z, pose->axis.butt.z);
                EXPECT_QUANTITY_EQ(axis.tip.x, pose->axis.tip.x);
                EXPECT_QUANTITY_EQ(axis.tip.y, pose->axis.tip.y);
                EXPECT_QUANTITY_EQ(axis.tip.z, pose->axis.tip.z);
                EXPECT_EQ(axis.direction.x, pose->axis.direction.x);
                EXPECT_EQ(axis.direction.y, pose->axis.direction.y);
                EXPECT_EQ(axis.direction.z, pose->axis.direction.z);

                Length const total = magnitude(axis.tip - axis.butt);
                auto off_line = [&](Vec3<Length> const& p) {
                    return magnitude(cross(axis.direction, p - axis.butt));
                };
                auto from_tip = [&](Vec3<Length> const& p) { return magnitude(axis.tip - p); };

                EXPECT_QUANTITY_NEAR(0.0 * mm, off_line(pose->taper_start), k_line_tol);
                Length const taper_back = from_tip(pose->taper_start);
                EXPECT_LT(taper_back, total / 2.0);
                EXPECT_GT(taper_back, 0.0 * mm);

                Length prev = taper_back;
                std::optional<Length> gap;
                for (std::size_t i = 0; i < k_speed_lance_ring_count; ++i) {
                    Vec3<Length> const c = pose->rings[i].center;
                    EXPECT_QUANTITY_NEAR(0.0 * mm, off_line(c), k_line_tol);
                    Length const back = from_tip(c);
                    EXPECT_GT(back, prev) << "ring " << i;
                    EXPECT_LT(back, total) << "ring " << i;
                    if (i > 0) {
                        if (gap) EXPECT_QUANTITY_NEAR(*gap, back - prev, k_line_tol);
                        gap = back - prev;
                    }
                    prev = back;
                }
            }
        }
    }
}

// Lit set per wielder speed `factor * speedLanceOneShotSpeed(ref)` along the lance.
std::size_t litAt(suit::SuitType wielder, double factor, suit::SuitType ref, double yaw = 0.0,
                  double pitch = 0.0) {
    PlayerState state = agent(wielder);
    look(state, yaw, pitch);
    setVelocity(state, speedLanceAxis(state).direction, factor * speedLanceOneShotSpeed(ref));
    std::optional<SpeedLancePose> const pose = speedLancePose(state);
    EXPECT_TRUE(pose.has_value());
    if (!pose) return 99;
    EXPECT_TRUE(litIsPrefix(*pose));
    return litCount(*pose);
}

TEST(SpeedLancePose, LitClassesFollowTheOneShotSpeeds) {
    using suit::SuitType;
    for (SuitType wielder : k_suits) {
        SCOPED_TRACE(static_cast<int>(wielder));
        EXPECT_EQ(litAt(wielder, 0.0, SuitType::k_light), 0u);
        EXPECT_EQ(litAt(wielder, 0.99, SuitType::k_light), 0u);
        EXPECT_EQ(litAt(wielder, 1.01, SuitType::k_light), 1u);
        EXPECT_EQ(litAt(wielder, 0.99, SuitType::k_medium), 1u);
        EXPECT_EQ(litAt(wielder, 1.01, SuitType::k_medium), 2u);
        EXPECT_EQ(litAt(wielder, 0.99, SuitType::k_heavy), 2u);
        EXPECT_EQ(litAt(wielder, 1.01, SuitType::k_heavy), 3u);
        EXPECT_EQ(litAt(wielder, 1.01, SuitType::k_heavy, 90.0, 60.0), 3u);
    }
}

TEST(SpeedLancePose, MovingAwayFromTheTipLightsNothing) {
    for (suit::SuitType wielder : k_suits) {
        EXPECT_EQ(litAt(wielder, -1.5, suit::SuitType::k_heavy), 0u);
    }
}

TEST(SpeedLancePose, MovingPerpendicularLightsNothing) {
    for (suit::SuitType wielder : k_suits) {
        PlayerState state = agent(wielder);
        Vec3<double> const d = speedLanceAxis(state).direction;
        Vec3<double> const side = normalized(cross(d, Vec3<double>{0.0, 0.0, 1.0}));
        setVelocity(state, side, 3.0 * speedLanceOneShotSpeed(suit::SuitType::k_heavy));
        std::optional<SpeedLancePose> const pose = speedLancePose(state);
        ASSERT_TRUE(pose.has_value());
        EXPECT_EQ(litCount(*pose), 0u);
    }
}

TEST(SpeedLancePose, TranslatingTheBodyTranslatesEverythingAndKeepsTheFlags) {
    PlayerState state = agent(suit::SuitType::k_medium);
    look(state, 30.0, 10.0);
    setVelocity(state, speedLanceAxis(state).direction,
                1.01 * speedLanceOneShotSpeed(suit::SuitType::k_light));
    PlayerState moved = state;
    Vec3<ExactLength> const shift{1234 * mm, -567 * mm, 89 * mm};
    moved.live.body.position = moved.live.body.position + shift;
    std::optional<SpeedLancePose> const a = speedLancePose(state);
    std::optional<SpeedLancePose> const b = speedLancePose(moved);
    ASSERT_TRUE(a && b);
    Vec3<Length> const delta{1234.0 * mm, -567.0 * mm, 89.0 * mm};
    expectSamePoint(a->axis.butt + delta, b->axis.butt);
    expectSamePoint(a->axis.tip + delta, b->axis.tip);
    expectSamePoint(a->taper_start + delta, b->taper_start);
    for (std::size_t i = 0; i < k_speed_lance_ring_count; ++i) {
        expectSamePoint(a->rings[i].center + delta, b->rings[i].center);
    }
    EXPECT_EQ(litOf(*a), litOf(*b));
}

// --- speedLanceShaftBox ---

TEST(SpeedLanceShaftBox, SpansTheAxis) {
    for (double pitch : {0.0, 60.0, -60.0}) {
        PlayerState state = agent(suit::SuitType::k_heavy);
        look(state, 45.0, pitch);
        std::optional<SpeedLancePose> const pose = speedLancePose(state);
        ASSERT_TRUE(pose.has_value());
        WeaponBoxPose const box = speedLanceShaftBox(*pose);
        expectSamePoint((pose->axis.butt + pose->axis.tip) * 0.5, box.center);
        EXPECT_NEAR(box.forward.x, pose->axis.direction.x, 1e-12);
        EXPECT_NEAR(box.forward.y, pose->axis.direction.y, 1e-12);
        EXPECT_NEAR(box.forward.z, pose->axis.direction.z, 1e-12);
        EXPECT_NEAR(dot(box.right, box.right), 1.0, 1e-9);
        EXPECT_NEAR(dot(box.forward, box.forward), 1.0, 1e-9);
        EXPECT_NEAR(dot(box.up, box.up), 1.0, 1e-9);
        EXPECT_NEAR(dot(box.right, box.forward), 0.0, 1e-9);
        EXPECT_NEAR(dot(box.right, box.up), 0.0, 1e-9);
        EXPECT_NEAR(dot(box.forward, box.up), 0.0, 1e-9);
        EXPECT_QUANTITY_NEAR(magnitude(pose->axis.tip - pose->axis.butt) * 0.5, box.half_extents.z,
                             k_exact);
        EXPECT_QUANTITY_EQ(box.half_extents.x, box.half_extents.y);
        EXPECT_GT(box.half_extents.x, 0.0 * mm);
    }
}

// --- stateWithLook ---

TEST(StateWithLook, ReplacesOnlyTheLook) {
    PlayerState state = agent(suit::SuitType::k_medium);
    state.live.body.position = Vec3Point<ExactLength>{100 * mm, 200 * mm, 300 * mm};
    setVelocity(state, {1.0, 0.0, 0.0}, 10.0 * m / s);
    look(state, 10.0, 5.0);
    PlayerState const out = stateWithLook(state, 1.0, 0.7);
    EXPECT_EQ(out.live.look.view_yaw, yawToQuantum(1.0));
    EXPECT_EQ(out.live.look.view_pitch, pitchToQuantum(0.7));
    EXPECT_EQ(out.spawn.suit_type, state.spawn.suit_type);
    EXPECT_EQ(out.spawn.loadout.weapons, state.spawn.loadout.weapons);
    EXPECT_QUANTITY_EQ(out.live.body.position.x, state.live.body.position.x);
    EXPECT_QUANTITY_EQ(out.live.body.position.y, state.live.body.position.y);
    EXPECT_QUANTITY_EQ(out.live.body.position.z, state.live.body.position.z);
    EXPECT_QUANTITY_EQ(out.live.body.velocity.x, state.live.body.velocity.x);
    EXPECT_EQ(out.live.melee.deployed, state.live.melee.deployed);
    EXPECT_EQ(out.live.melee.cooldown_remaining, state.live.melee.cooldown_remaining);
    EXPECT_EQ(out.live.slots.current, state.live.slots.current);
}

TEST(StateWithLook, TipSitsOnTheFramesRay) {
    for (suit::SuitType suit : k_suits) {
        PlayerState const state = agent(suit);
        for (double yaw : {0.0, 1.0, -2.5}) {
            for (double pitch : {0.0, 0.7, -1.2}) {
                Vec3<Length> const expected =
                    eyePointForLook(state, yaw, pitch) +
                    aimDirFromYawPitch(yaw, pitch) * MilliMeterF64{k_speed_lance_tip_distance};
                expectSamePoint(expected, speedLanceAxis(stateWithLook(state, yaw, pitch)).tip,
                                1.0 * mm);
            }
        }
    }
}

// --- smoke ---

TEST(SpeedLanceSmoke, DeployLightRingsRetract) {
    PlayerState state = agent(suit::SuitType::k_light, WeaponType::k_speed_lance, false);
    EXPECT_FALSE(speedLancePose(state).has_value());
    EXPECT_TRUE(meleeEntry(state).has_value());

    state.live.melee.deployed = true;
    state.live.melee.cooldown_remaining = meleeCooldown(WeaponType::k_speed_lance);
    std::optional<SpeedLancePose> pose = speedLancePose(state);
    ASSERT_TRUE(pose.has_value());
    expectSamePoint(speedLanceAxis(state).tip, pose->axis.tip);
    EXPECT_FALSE(meleeEntry(state).has_value());
    EXPECT_FALSE(meleeSwingProgress(state).has_value());
    EXPECT_EQ(litCount(*pose), 0u);

    setVelocity(state, speedLanceAxis(state).direction,
                1.01 * speedLanceOneShotSpeed(suit::SuitType::k_medium));
    pose = speedLancePose(state);
    ASSERT_TRUE(pose.has_value());
    EXPECT_EQ(litOf(*pose), (std::array<bool, k_speed_lance_ring_count>{true, true, false}));

    state.live.melee.deployed = false;
    EXPECT_FALSE(speedLancePose(state).has_value());
    EXPECT_TRUE(meleeEntry(state).has_value());
}

}  // namespace
}  // namespace unbound
