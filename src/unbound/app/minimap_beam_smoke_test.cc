/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke scenario, through stepWorld, RoundLedger and buildOverviewFrame as the app chains them:
// one agent with the railgun on the arm fires once, slightly down at a flat floor. From the fire
// tick until the round is k_trail_history_retention_ns old, the overview holds exactly one beam,
// starting at the slug's fire origin and pointing along its horizontal velocity, both while the
// slug flies and after it ended.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>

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

TEST(MinimapBeamSmokeTest, OneRailShotGivesOneBeamFromItsFireOriginAlongItsPathUntilItFades) {
    GameMap const map = flatFloor();
    WorldState world;
    // Free heading, the 3D game's mode: a clamped world projects the slug onto its slice.
    world.rules.constraint = std::nullopt;
    world.agents.push_back(railgunner());
    RoundLedger ledger;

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

    std::optional<FireEvent> fire;
    bool saw_live = false;
    bool saw_ended = false;
    for (int t = 0; t < 2000; ++t) {
        in.controls.tick = world.tick + k_physics_tick_ns * ns;
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(in));
        WorldStepEvents events;
        world = stepWorld(world, wi, map, nullptr, &events);
        ledger.observe(world);
        if (!fire) {
            for (FireEvent const& f : events.fires) {
                if (f.owner == k_shooter) fire = f;
            }
            if (!fire) continue;
            ASSERT_EQ(fire->weapon, weapon::WeaponType::k_railgun);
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
        // A live stepWorld slug's position is rounded to whole mm every tick, so beamFireOrigin
        // recovers its origin within (n + 1) / 2 mm per axis at age n ticks (beam_origin.hpp); an
        // ended one keeps the muzzle the ledger saw at age 0, within 1 mm.
        std::int64_t const n = age_ns / k_physics_tick_ns;
        std::int64_t const tol = live ? std::max<std::int64_t>(1, (n + 1) / 2) : 1;
        EXPECT_LE(std::abs(beam.start_x_mm - wholeMm(fire->position.x)), tol);
        EXPECT_LE(std::abs(beam.start_y_mm - wholeMm(fire->position.y)), tol);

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
    ASSERT_TRUE(fire.has_value()) << "the railgun never fired";
    EXPECT_TRUE(saw_live);
    EXPECT_TRUE(saw_ended);
}

}  // namespace
}  // namespace unbound
