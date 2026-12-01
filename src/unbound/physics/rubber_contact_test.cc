/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/impact_damage.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/game/rubber_patch.hpp"
#include "unbound/kinematics/rubber_patch.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// Agent contacts on a rubber patch through stepWorld (which forwards WorldState::rubber_patches to
// every agent step): a fall rebounds at full speed and costs nothing, the same fall off the patch
// hurts and rebounds slower, oblique and wall contacts reflect, resting and walking never hop, and
// the patch stops acting and is dropped at its lifetime. Speeds are relations, never literals.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::uint64_t k_id = 9;

ExactSpeed mms(double v_ms) {
    return static_cast<std::int64_t>(std::llround(v_ms * 1000.0)) * mm / s;
}

PlayerState bodyAt(suit::SuitType suit, double x_mm, double z_mm, double vx, double vz) {
    PlayerState p;
    p.spawn.agent_id = k_id;
    p.spawn.suit_type = suit;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.body.position =
        Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)), exactLengthFromMm(0),
                               exactLengthFromMm(std::llround(z_mm))};
    p.live.body.prev_position = p.live.body.position;
    p.live.body.velocity = Vec3<ExactSpeed>{mms(vx), mms(0.0), mms(vz)};
    return p;
}

RubberPatch patchAt(double x_mm, double z_mm, TickPoint spawn) {
    RubberPatch p;
    p.center = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)), exactLengthFromMm(0),
                                      exactLengthFromMm(std::llround(z_mm))};
    p.source_weapon = weapon::WeaponType::k_grenade_impact_rubber;
    p.spawn_tick = spawn;
    return p;
}

double radiusMm() {
    return rubberPatchRadius(patchAt(0, 0, tickFromNanos(0))).numerical_value_in(mm);
}

Speed gravityTick() { return k_gravity * k_physics_tick; }
// A hard landing, well below `surfaceLethalClosingSpeed`.
constexpr double k_hard_landing_ms = 37.1;

struct Trace {
    std::vector<PlayerState> states;  // states[0] is the start, states[i] after tick i
    bool environment_damage = false;
};

// Steps `world` (one agent, id k_id) for `ticks` ticks with `controls` held.
Trace run(WorldState world, GameMap const& map, int ticks, PlayerControls controls = {}) {
    Trace trace;
    trace.states.push_back(world.agents.front());
    for (int t = 0; t < ticks; ++t) {
        WorldInput input;
        PlayerInputState in;
        in.controls = controls;
        input.agent_inputs.push_back(in);
        WorldStepEvents events;
        world = stepWorld(world, input, map, nullptr, &events);
        for (DamageEvent const& d : events.damage) {
            if (d.source == DamageSource::k_environment && d.target_agent == k_id) {
                trace.environment_damage = true;
            }
        }
        if (world.agents.empty() || world.agents.front().spawn.agent_id != k_id) break;
        trace.states.push_back(world.agents.front());
    }
    return trace;
}

WorldState worldWith(PlayerState const& body, std::vector<RubberPatch> patches) {
    WorldState w;
    w.agents = {body};
    w.rubber_patches = std::move(patches);
    return w;
}

Speed vz(PlayerState const& p) { return Speed{p.live.body.velocity.z}; }
Speed vx(PlayerState const& p) { return Speed{p.live.body.velocity.x}; }

// The first tick whose resulting vertical velocity points up after a downward one: the floor
// contact. Returns the index into trace.states of the state after that tick.
std::optional<std::size_t> floorContact(Trace const& trace) {
    for (std::size_t i = 1; i < trace.states.size(); ++i) {
        if (vz(trace.states[i - 1]) < 0.0 * m / s && vz(trace.states[i]) > 0.0 * m / s) return i;
    }
    return std::nullopt;
}

int armorLost(Trace const& trace) {
    return trace.states.front().live.vitals.armor - trace.states.back().live.vitals.armor;
}

// A fall onto the floor at x = 0 starting 100 mm above it, with a patch whose burst was 500 mm
// above the floor at `patch_x_mm`.
Trace fall(suit::SuitType suit, double vx_ms, double vz_ms, std::optional<double> patch_x_mm,
           int ticks = 3) {
    std::vector<RubberPatch> patches;
    if (patch_x_mm) patches.push_back(patchAt(*patch_x_mm, 500.0, tickFromNanos(0)));
    return run(worldWith(bodyAt(suit, 0.0, 100.0, vx_ms, vz_ms), std::move(patches)), flatFloor(),
               ticks);
}

TEST(RubberContactTest, StraightFallOnAPatchReboundsAtFullSpeedAndCostsNothing) {
    double const speed = k_hard_landing_ms;
    for (suit::SuitType const suit : k_suits) {
        Trace const off = fall(suit, 0.0, -speed, std::nullopt);
        ASSERT_GT(armorLost(off), 0) << "test setup: the fall must hurt off the patch";
        Trace const on = fall(suit, 0.0, -speed, 0.0);
        std::optional<std::size_t> const hit = floorContact(on);
        ASSERT_TRUE(hit.has_value()) << static_cast<int>(suit);
        Speed const impact = -vz(on.states[*hit - 1]);
        EXPECT_GE(vz(on.states[*hit]), impact - 2.0 * gravityTick()) << static_cast<int>(suit);
        EXPECT_EQ(armorLost(on), 0) << static_cast<int>(suit);
        EXPECT_FALSE(on.environment_damage) << static_cast<int>(suit);
    }
}

TEST(RubberContactTest, TheSameFallOffThePatchHurtsAndReboundsSlower) {
    double const speed = k_hard_landing_ms;
    for (suit::SuitType const suit : k_suits) {
        // The patch burst far to the side of the landing spot.
        Trace const off = fall(suit, 0.0, -speed, 10.0 * radiusMm());
        EXPECT_GT(armorLost(off), 0) << static_cast<int>(suit);
        EXPECT_TRUE(off.environment_damage) << static_cast<int>(suit);
        Speed const impact = -vz(off.states.front());
        for (PlayerState const& p : off.states) {
            EXPECT_LT(vz(p), impact - 2.0 * gravityTick()) << static_cast<int>(suit);
        }
    }
}

TEST(RubberContactTest, ObliqueFallKeepsTheTangentialSpeedAndReflectsTheNormal) {
    double const speed = k_hard_landing_ms;
    double const along = 8.0;
    for (suit::SuitType const suit : k_suits) {
        Trace const on = fall(suit, along, -speed, 0.0);
        std::optional<std::size_t> const hit = floorContact(on);
        ASSERT_TRUE(hit.has_value()) << static_cast<int>(suit);
        PlayerState const& before = on.states[*hit - 1];
        PlayerState const& after = on.states[*hit];
        EXPECT_QUANTITY_NEAR(vx(after), vx(before), 0.02 * vx(before)) << static_cast<int>(suit);
        EXPECT_GE(vz(after), -vz(before) - 2.0 * gravityTick()) << static_cast<int>(suit);
        EXPECT_EQ(armorLost(on), 0) << static_cast<int>(suit);
    }
}

TEST(RubberContactTest, FlyingIntoAWallInsideACornerBurstReflectsTheHorizontalSpeed) {
    // verticalSideCavern: the east wall's face at x = 7800 mm looks -x, the floor at z = 0.
    double const face_x = 7800.0;
    double const r = radiusMm();
    double const speed = 15.0;
    for (suit::SuitType const suit : k_suits) {
        double const capsule_r = suitCapsule(suit).radius_mm.numerical_value_in(mm);
        PlayerState const body = bodyAt(suit, face_x - capsule_r - 50.0, 200.0, speed, 0.0);
        Trace const on =
            run(worldWith(body, {patchAt(face_x - 0.25 * r, 0.25 * r, tickFromNanos(0))}),
                verticalSideCavern(), 3);
        bool reflected = false;
        for (std::size_t i = 1; i < on.states.size(); ++i) {
            if (vx(on.states[i]) < 0.0 * m / s) {
                EXPECT_LE(vx(on.states[i]), -0.95 * vx(on.states[i - 1])) << static_cast<int>(suit);
                reflected = true;
                break;
            }
        }
        EXPECT_TRUE(reflected) << static_cast<int>(suit);
        EXPECT_FALSE(on.environment_damage) << static_cast<int>(suit);
    }
}

// Highest feet height a trace reaches above its start, in mm.
double maxRiseMm(Trace const& trace) {
    double const start =
        static_cast<double>(toMillimeters(trace.states.front().live.body.position.z));
    double rise = 0.0;
    for (PlayerState const& p : trace.states) {
        rise = std::max(rise, static_cast<double>(toMillimeters(p.live.body.position.z)) - start);
    }
    return rise;
}

TEST(RubberContactTest, StandingOnAPatchNeverLeavesTheFloor) {
    for (suit::SuitType const suit : k_suits) {
        Trace const t = run(
            worldWith(bodyAt(suit, 0.0, 0.0, 0.0, 0.0), {patchAt(0.0, 500.0, tickFromNanos(0))}),
            flatFloor(), 200);
        ASSERT_EQ(t.states.size(), 201U);
        for (std::size_t i = 5; i < t.states.size(); ++i) {
            EXPECT_TRUE(t.states[i].live.body.grounded) << static_cast<int>(suit) << " " << i;
        }
        EXPECT_LT(maxRiseMm(t), 5.0) << static_cast<int>(suit);
    }
}

TEST(RubberContactTest, WalkingOnAPatchNeverLeavesTheFloor) {
    PlayerControls walk;
    walk.move_right = true;
    walk.move_forward = true;
    for (suit::SuitType const suit : k_suits) {
        Trace const t = run(
            worldWith(bodyAt(suit, 0.0, 0.0, 0.0, 0.0), {patchAt(0.0, 500.0, tickFromNanos(0))}),
            flatFloor(), 200, walk);
        ASSERT_EQ(t.states.size(), 201U);
        for (std::size_t i = 5; i < t.states.size(); ++i) {
            EXPECT_TRUE(t.states[i].live.body.grounded) << static_cast<int>(suit) << " " << i;
        }
        EXPECT_LT(maxRiseMm(t), 5.0) << static_cast<int>(suit);
    }
}

// --- the activity window and the prune, through stepWorld ---

TEST(RubberContactTest, ExpiredPatchIsDroppedAndContactsResolveNormally) {
    double const speed = k_hard_landing_ms;
    for (suit::SuitType const suit : k_suits) {
        // The world's tick is the patch's spawn + lifetime - 1 tick: the next tick is the first
        // one at the lifetime, where the patch is gone.
        WorldState w = worldWith(bodyAt(suit, 0.0, 100.0, 0.0, -speed),
                                 {patchAt(0.0, 500.0, tickFromNanos(0))});
        w.tick = tickFromNanos(0) + k_rubber_patch_lifetime_ns - k_physics_tick_ns * ns;
        Trace const t = run(w, flatFloor(), 3);
        EXPECT_GT(armorLost(t), 0) << static_cast<int>(suit);
        EXPECT_TRUE(t.environment_damage) << static_cast<int>(suit);

        WorldInput input;
        input.agent_inputs.push_back(PlayerInputState{});
        WorldState const next = stepWorld(w, input, flatFloor());
        EXPECT_TRUE(next.rubber_patches.empty()) << static_cast<int>(suit);
    }
}

TEST(RubberContactTest, PatchStaysInTheListUntilItsLifetime) {
    WorldState w = worldWith(bodyAt(suit::SuitType::k_light, 0.0, 0.0, 0.0, 0.0),
                             {patchAt(0.0, 500.0, tickFromNanos(0))});
    w.tick = tickFromNanos(0) + k_rubber_patch_lifetime_ns - 2 * k_physics_tick_ns * ns;
    WorldInput input;
    input.agent_inputs.push_back(PlayerInputState{});
    WorldState const next = stepWorld(w, input, flatFloor());
    ASSERT_EQ(next.rubber_patches.size(), 1U);
    EXPECT_EQ(next.rubber_patches.front().spawn_tick, tickFromNanos(0));
    WorldState const gone = stepWorld(next, input, flatFloor());
    EXPECT_TRUE(gone.rubber_patches.empty());
}

TEST(RubberContactTest, PatchActsFromTheTickAfterItsSpawn) {
    double const speed = k_hard_landing_ms;
    for (suit::SuitType const suit : k_suits) {
        // Spawned at the world's current tick: the very next step already sees it active.
        WorldState w = worldWith(bodyAt(suit, 0.0, 100.0, 0.0, -speed), {});
        w.tick = tickFromNanos(2'000'000'000);
        w.rubber_patches = {patchAt(0.0, 500.0, w.tick)};
        Trace const t = run(w, flatFloor(), 3);
        EXPECT_EQ(armorLost(t), 0) << static_cast<int>(suit);
        EXPECT_FALSE(t.environment_damage) << static_cast<int>(suit);
    }
}

TEST(RubberContactTest, NoPatchesGivesTheSameWorldAsAnEmptyList) {
    // A patch far outside the map changes nothing about a landing.
    double const speed = k_hard_landing_ms;
    Trace const none = fall(suit::SuitType::k_medium, 3.0, -speed, std::nullopt);
    Trace const far = fall(suit::SuitType::k_medium, 3.0, -speed, 100.0 * radiusMm());
    ASSERT_EQ(none.states.size(), far.states.size());
    for (std::size_t i = 0; i < none.states.size(); ++i) {
        EXPECT_EQ(none.states[i].live.body.position.z, far.states[i].live.body.position.z) << i;
        EXPECT_EQ(none.states[i].live.body.velocity.z, far.states[i].live.body.velocity.z) << i;
        EXPECT_EQ(none.states[i].live.vitals.armor, far.states[i].live.vitals.armor) << i;
    }
}

}  // namespace
}  // namespace unbound
