/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke test: a remote disc fired at a wall 18 m away, through an in-process server whose events
// reach a RemoteProjectileReconstructor and a RemoteExplosionFeed 200 ms late, the reconstructor
// stepped every tick with the server's agents (the client session's entry points). Far from the
// local agent, the disc is drawn from its fire-tick state and catches up, and its blast waits for
// the drawn disc; near the local agent, the disc is drawn at truth throughout.

#include <cmath>
#include <cstdint>
#include <deque>
#include <iostream>
#include <optional>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/client/catch_up_clock.hpp"
#include "src/unbound/client/remote_explosion_feed.hpp"
#include "src/unbound/client/remote_projectile_reconstructor.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr std::uint8_t k_gun_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
constexpr weapon::WeaponType k_disc = weapon::WeaponType::k_disc_launcher_s;
constexpr int k_delay_ticks = 20;
constexpr int k_settle_ticks = 300;  // a spawn falls about 1.5 s; wait until all stand
constexpr int k_run_ticks = 200;
// Agents spawn on y = 0; the shooter stands at the origin and fires at a wall face 3 m to the side
// of that line, 18 m out: hit while the late drawing is still behind.
constexpr double k_hit_x_mm = 18'000.0;
constexpr double k_wall_face_y_mm = 3'000.0;

// A wide floor with a wall whose -y face the disc meets at (k_hit_x_mm, k_wall_face_y_mm).
GameMap wallMap() {
    GameMap map = vastFlatFloor();
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = k_hit_x_mm;
    wall.center_y_mm = k_wall_face_y_mm + 1'000.0;
    wall.center_z_mm = 4'000.0;
    wall.half_x_mm = 4'000.0;
    wall.half_y_mm = 1'000.0;
    wall.half_z_mm = 4'000.0;
    map.structures.push_back(wall);
    return map;
}

PlayerState const* findAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

std::optional<ProjectileState> findRound(std::vector<ProjectileState> const& list,
                                         std::uint64_t id) {
    for (ProjectileState const& p : list) {
        if (p.spawn.id == id) return p;
    }
    return std::nullopt;
}

bool hasDetonation(std::vector<ExplosionEvent> const& list, std::uint64_t id) {
    for (ExplosionEvent const& e : list) {
        if (e.projectile_id == id) return true;
    }
    return false;
}

// What one run saw, per client step.
struct Step {
    TickPoint now;
    std::optional<ProjectileState> truth;
    std::optional<ProjectileState> drawn;
    std::optional<CatchUpClock> clock;
    bool detonated = false;
    std::vector<Explosion> blasts;
};

struct ShotRun {
    std::vector<Step> steps;
    std::optional<std::uint64_t> disc_id;
    std::optional<ProjectileState> server_fire_tick_state;
    std::optional<TickPoint> server_blast_tick;
    int fires = 0;
    std::vector<Explosion> recorded;
};

// The shooter fires one disc at the wall; the local agent stands at x = `local_x_mm` on y = 0.
ShotRun runShot(double local_x_mm) {
    GameMap const map = wallMap();
    GameServer server(map, Slice{}, 256);
    PlayerState shooter = makeAgent(0.0, 0.0, 0, suit::SuitType::k_light);
    shooter.spawn.loadout.weapons[k_gun_slot] = k_disc;
    shooter.live.slots.current = k_gun_slot;
    std::uint64_t const shooter_id = server.addAgent(shooter);
    PlayerState local = makeAgent(local_x_mm, 0.0, 0, suit::SuitType::k_light);
    std::uint64_t const local_id = server.addAgent(local);

    PlayerInputState idle;
    idle.intents.select_slot = k_gun_slot;
    for (int t = 0; t < k_settle_ticks; ++t) {
        server.setInput(shooter_id, idle);
        server.tick();
    }
    ShotRun run;
    PlayerState const* standing_shooter = findAgent(server.state(), shooter_id);
    PlayerState const* standing_local = findAgent(server.state(), local_id);
    EXPECT_NE(standing_shooter, nullptr);
    EXPECT_NE(standing_local, nullptr);
    if (standing_shooter == nullptr || standing_local == nullptr) return run;
    EXPECT_TRUE(standing_local->live.body.grounded) << "test setup: the local agent stands";
    double const centre_mm =
        suitCapsule(suit::SuitType::k_light).heightMm().numerical_value_in(mm) / 2.0;
    Vec3Point<ExactLength> const aim{
        std::llround(k_hit_x_mm) * mm, std::llround(k_wall_face_y_mm) * mm,
        standing_shooter->live.body.position.z + std::llround(centre_mm) * mm};

    RemoteProjectileReconstructor reconstructor(local_id);
    RemoteExplosionFeed feed;
    MovementConstraint const constraint;
    std::deque<std::pair<int, std::vector<NetGameEvent>>> in_flight;
    for (int i = 0; i < k_run_ticks; ++i) {
        PlayerInputState in = idle;
        in.controls.aim_target = aim;
        in.controls.fire_held = i == 0;
        in.intents.fire_pressed = i == 0;
        server.setInput(shooter_id, in);
        server.tick();
        std::vector<NetGameEvent> const events = toNetEvents(server.events());
        for (NetGameEvent const& e : events) {
            if (e.kind == NetEventKind::k_fire && e.owner == shooter_id) {
                ++run.fires;
                run.disc_id = e.projectile_id;
                run.server_fire_tick_state = findRound(server.state().projectiles, e.projectile_id);
            }
            if (e.kind == NetEventKind::k_explosion && run.disc_id &&
                e.projectile_id == *run.disc_id) {
                run.server_blast_tick = e.tick;
            }
        }
        in_flight.emplace_back(i + k_delay_ticks, events);
        while (!in_flight.empty() && in_flight.front().first <= i) {
            reconstructor.ingest(in_flight.front().second, constraint);
            feed.ingest(in_flight.front().second);
            in_flight.pop_front();
        }

        TickPoint const now = server.state().tick;
        reconstructor.step(now, map, constraint, {}, server.state().agents);
        // As the client session does: lead every leadable detonation into the feed.
        for (ExplosionEvent const& d : reconstructor.leadableDetonations()) {
            Explosion led;
            led.position = d.position;
            led.source_weapon = d.weapon;
            led.spawn_timestamp = d.tick;
            feed.lead(d.projectile_id, led);
        }
        Step s;
        s.now = now;
        if (run.disc_id) {
            s.truth = findRound(reconstructor.projectiles(), *run.disc_id);
            s.drawn = findRound(reconstructor.presentedProjectiles(), *run.disc_id);
            for (RoundClock const& c : reconstructor.clocks()) {
                if (c.projectile_id == *run.disc_id) s.clock = c.clock;
            }
            s.detonated = hasDetonation(reconstructor.detonations(), *run.disc_id);
        }
        s.blasts = feed.presented(now, reconstructor.clocks());
        run.steps.push_back(s);
        feed.prune(now);
    }
    run.recorded = feed.explosions();
    return run;
}

TEST(RemoteRoundWarpSmoke, AFarDiscIsDrawnFromItsFireTickStateAndItsBlastWaitsForIt) {
    ShotRun const run = runShot(-40'000.0);
    ASSERT_EQ(run.fires, 1) << "test setup: one disc";
    ASSERT_TRUE(run.server_fire_tick_state.has_value());
    ASSERT_TRUE(run.server_blast_tick.has_value()) << "test setup: the disc blew up";
    ASSERT_EQ(run.recorded.size(), 1u);
    EXPECT_EQ(run.recorded[0].spawn_timestamp, *run.server_blast_tick) << "recorded at truth";

    std::optional<std::size_t> first_drawn;
    std::optional<std::size_t> detonation;
    std::optional<std::size_t> drawn_end;
    std::optional<std::size_t> first_blast;
    for (std::size_t k = 0; k < run.steps.size(); ++k) {
        Step const& s = run.steps[k];
        if (s.drawn && !first_drawn) first_drawn = k;
        if (s.detonated && !detonation) detonation = k;
        if (s.drawn && s.drawn->live.should_despawn && !drawn_end) drawn_end = k;
        if (!s.blasts.empty() && !first_blast) first_blast = k;
    }
    ASSERT_TRUE(first_drawn.has_value());
    Step const& first = run.steps[*first_drawn];
    ASSERT_TRUE(detonation.has_value()) << "the client's truth detonates";
    ASSERT_TRUE(drawn_end.has_value()) << "the drawn disc ends";
    ASSERT_TRUE(first_blast.has_value()) << "the blast is drawn";

    ASSERT_TRUE(first.clock.has_value());
    EXPECT_NE(first.clock->origin, first.clock->first_shown) << "warped";
    EXPECT_QUANTITY_EQ(first.now - first.drawn->spawn.spawn_timestamp, 0 * ns);
    EXPECT_QUANTITY_EQ(first.drawn->live.position.x, run.server_fire_tick_state->live.position.x);
    EXPECT_QUANTITY_EQ(first.drawn->live.position.y, run.server_fire_tick_state->live.position.y);
    EXPECT_QUANTITY_EQ(first.drawn->live.position.z, run.server_fire_tick_state->live.position.z);

    EXPECT_LT(*detonation, *first_blast) << "the truth detonates before the blast is drawn";
    std::cout << "measured steps: detonation " << *detonation << " drawn end " << *drawn_end
              << " first blast " << *first_blast << "\n";
    EXPECT_EQ(*first_blast, *drawn_end) << "the blast is first drawn as the drawn disc ends";
    Step const& shown = run.steps[*first_blast];
    ASSERT_EQ(shown.blasts.size(), 1u);
    EXPECT_QUANTITY_EQ(shown.now - shown.blasts[0].spawn_timestamp, 0 * ns);

    TickPoint const synced = shown.now + catchUpWindow(shown.now - *run.server_blast_tick);
    bool checked = false;
    for (std::size_t k = *first_blast; k < run.steps.size(); ++k) {
        Step const& s = run.steps[k];
        if (s.now < synced || s.blasts.empty()) continue;
        checked = true;
        EXPECT_EQ(s.blasts[0].spawn_timestamp, *run.server_blast_tick) << "its true age, " << k;
    }
    EXPECT_TRUE(checked) << "test setup: the run outlasts the blast's catch-up";
}

TEST(RemoteRoundWarpSmoke, ADiscNearTheLocalAgentIsDrawnAtTruthThroughout) {
    ShotRun const run = runShot(k_hit_x_mm);
    ASSERT_EQ(run.fires, 1) << "test setup: one disc";
    ASSERT_TRUE(run.server_blast_tick.has_value()) << "test setup: the disc blew up";
    int listed = 0;
    for (std::size_t k = 0; k < run.steps.size(); ++k) {
        Step const& s = run.steps[k];
        ASSERT_EQ(s.drawn.has_value(), s.truth.has_value()) << k;
        if (s.clock) EXPECT_EQ(s.clock->origin, s.clock->first_shown) << k;
        if (!s.truth) continue;
        ++listed;
        EXPECT_QUANTITY_EQ(s.drawn->live.position.x, s.truth->live.position.x) << k;
        EXPECT_QUANTITY_EQ(s.drawn->live.position.y, s.truth->live.position.y) << k;
        EXPECT_QUANTITY_EQ(s.drawn->live.position.z, s.truth->live.position.z) << k;
        EXPECT_EQ(s.drawn->spawn.spawn_timestamp, s.truth->spawn.spawn_timestamp) << k;
    }
    EXPECT_GT(listed, 0) << "test setup: the disc was drawn";
}

}  // namespace
}  // namespace unbound
