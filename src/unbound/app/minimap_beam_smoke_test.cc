/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke scenario, through stepWorld, RoundLedger and buildOverviewFrame as the app chains them:
// one agent with the railgun on the arm fires once, slightly down at a flat floor. From the fire
// tick until the round is k_trail_history_retention_ns old, the overview holds exactly one beam,
// starting at the shot's FireEvent position to the mm, both while the slug flies and after it
// ended. Run free-heading, with a late fire (an authored action applied after its tick) and
// clamped to a slice.

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/overview/overview.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/session/round_ledger.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::uint64_t k_shooter = 5;

PlayerState railgunner() {
    suit::SuitType const suit = suit::SuitType::k_medium;
    PlayerState a;
    a.spawn.agent_id = k_shooter;
    a.spawn.suit_type = suit;
    a.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    a.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_railgun;
    a.live.arm.items_ready = armCapacity(suit, a.live.arm.item);
    a.live.vitals.energy = suit::describe(suit).energy;
    a.live.vitals.armor = suit::describe(suit).armor;
    a.live.body.grounded = true;
    a.live.body.position = Vec3Point<ExactLength>{-3000 * mm, 0 * mm, 0 * mm};
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        a.live.slots.magazine_rounds[i] = magazineRounds(a.spawn.loadout.weapons[i]);
    }
    a.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    return a;
}

std::int64_t wholeMm(ExactLength v) { return v.numerical_value_in(mm); }

bool isLive(WorldState const& w, std::uint64_t id) {
    for (ProjectileState const& p : w.projectiles) {
        if (p.spawn.id == id) return true;
    }
    return false;
}

enum class Scenario : std::uint8_t { k_free, k_late, k_clamped };

// Fire held, aimed 2 degrees down along +x.
PlayerInputState aimedFire(WorldState const& world) {
    double const pitch = -2.0 * std::numbers::pi / 180.0;
    Vec3<Length> const eye = eyePoint(world.agents.front());
    Vec3<Length> const target = eye + aimDirFromYawPitch(0.0, pitch) * (20'000.0 * mm);
    PlayerInputState in;
    in.controls.aim_target =
        Vec3Point<ExactLength>{std::llround(target.x.numerical_value_in(mm)) * mm,
                               std::llround(target.y.numerical_value_in(mm)) * mm,
                               std::llround(target.z.numerical_value_in(mm)) * mm};
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;
    return in;
}

// The k_fire action the sim decides for `in` stepping a copy of `world`, as an authored action.
std::optional<AgentAction> decidedFire(WorldState world, PlayerInputState in, GameMap const& map) {
    for (int t = 0; t < 200; ++t) {
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        WorldStepEvents events;
        world = stepWorld(world, wi, map, nullptr, &events);
        for (AgentActionRecord const& r : events.actions) {
            if (r.agent_id == k_shooter && r.action.kind == ActionKind::k_fire) {
                AgentAction a = r.action;
                a.seq = 1;
                return a;
            }
        }
    }
    return std::nullopt;
}

void runScenario(Scenario scenario) {
    GameMap const map = flatFloor();
    WorldState world;
    // Free heading is the 3D game's mode; the clamped run projects the slug onto its slice.
    world.rules.constraint = scenario == Scenario::k_clamped ? clampedTo(Slice{}) : freeHeading();
    world.agents.push_back(railgunner());
    RoundLedger ledger;
    PlayerInputState in = aimedFire(world);

    std::optional<AgentAction> authored;
    if (scenario == Scenario::k_late) {
        authored = decidedFire(world, in, map);
        ASSERT_TRUE(authored.has_value()) << "setup: the railgun never decided a fire";
        // The real world idles until the action's tick has passed by two ticks.
        in.controls.fire_held = false;
        in.intents.fire_pressed = false;
        while (toNanos(world.tick) < toNanos(authored->tick) + 2 * k_physics_tick_ns) {
            in.controls.tick = world.tick + k_physics_tick_ns * ns;
            WorldInput wi;
            wi.agent_inputs.push_back(AgentInput(in));
            world = stepWorld(world, wi, map);
            ledger.observe(world);
        }
    }

    std::optional<FireEvent> fire;
    bool saw_live = false;
    bool saw_ended = false;
    for (int t = 0; t < 2000; ++t) {
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        WorldInput wi;
        if (authored && !fire) {
            wi.agent_inputs.push_back(AgentInput(in.controls, std::vector<AgentAction>{*authored}));
        } else {
            wi.agent_inputs.push_back(AgentInput(in));
        }
        WorldStepEvents events;
        world = stepWorld(world, wi, map, nullptr, &events);
        ledger.observe(world);
        if (!fire) {
            ASSERT_TRUE(events.rejected_actions.empty()) << "setup: the late fire was refused";
            for (FireEvent const& f : events.fires) {
                if (f.owner == k_shooter) fire = f;
            }
            ASSERT_TRUE(fire.has_value() || !authored) << "setup: the late fire did not fire";
            if (!fire) continue;
            ASSERT_EQ(fire->weapon, weapon::WeaponType::k_railgun);
            if (authored) {
                ASSERT_LT(toNanos(fire->tick), toNanos(world.tick) - k_physics_tick_ns)
                    << "setup: the fire was not late";
            }
            in.controls.fire_held = false;
            in.intents.fire_pressed = false;
        }
        std::int64_t const age_ns = toNanos(world.tick) - toNanos(fire->tick);
        if (age_ns >= k_trail_history_retention_ns) break;

        OverviewSource source;
        source.agents = world.agents;
        source.projectiles = world.projectiles;
        source.explosions = world.explosions;
        source.flags = world.flags;
        source.now = world.tick;
        source.ended_rounds = ledger.ended();
        OverviewFrame const frame = buildOverviewFrame(source, map);

        bool const live = isLive(world, fire->projectile_id);
        saw_live = saw_live || live;
        saw_ended = saw_ended || !live;
        SCOPED_TRACE("tick " + std::to_string(t) + (live ? " live" : " ended"));
        ASSERT_EQ(frame.beams.size(), 1u);
        OverviewBeam const& beam = frame.beams.front();
        EXPECT_EQ(beam.round_id, fire->projectile_id);
        EXPECT_EQ(beam.owner, k_shooter);
        EXPECT_EQ(beam.start_x_mm, wholeMm(fire->position.x));
        EXPECT_EQ(beam.start_y_mm, wholeMm(fire->position.y));

        if (scenario == Scenario::k_free) {
            // end - start lies along the horizontal velocity, forwards.
            double const vx = static_cast<double>(fire->velocity.x.numerical_value_in(mm / s));
            double const vy = static_cast<double>(fire->velocity.y.numerical_value_in(mm / s));
            double const v = std::hypot(vx, vy);
            ASSERT_GT(v, 0.0);
            double const dx = static_cast<double>(beam.end_x_mm) - beam.start_x_mm;
            double const dy = static_cast<double>(beam.end_y_mm) - beam.start_y_mm;
            double const len = std::hypot(dx, dy);
            ASSERT_GT(len, 0.0);
            EXPECT_GT((dx * vx + dy * vy) / (v * len), 0.999);  // within ~2.5 degrees
            EXPECT_LT(std::abs(dx * vy - dy * vx) / (v * len), 1e-3);
        }
    }
    ASSERT_TRUE(fire.has_value()) << "the railgun never fired";
    EXPECT_TRUE(saw_live);
    EXPECT_TRUE(saw_ended);
}

TEST(MinimapBeamSmokeTest, OneRailShotGivesOneBeamFromItsFirePositionUntilItFades) {
    runScenario(Scenario::k_free);
}

TEST(MinimapBeamSmokeTest, ALateRailShotGivesOneBeamFromItsFirePositionUntilItFades) {
    runScenario(Scenario::k_late);
}

TEST(MinimapBeamSmokeTest, AClampedRailShotGivesOneBeamFromItsFirePositionUntilItFades) {
    runScenario(Scenario::k_clamped);
}

}  // namespace
}  // namespace unbound
