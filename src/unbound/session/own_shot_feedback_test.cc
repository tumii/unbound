/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// A joined client's own shots end to end: a rejected own round ends its trail where it was last
// seen, and an own disc into the floor is led once by the client and neither drawn nor sounded a
// second time when the server's event arrives.
#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/audio/spatial.hpp"
#include "src/unbound/client/game_client.hpp"
#include "src/unbound/client/remote_explosion_feed.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/session/round_ledger.hpp"
#include "src/unbound/session/sound_feed.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr auto k_side = static_cast<std::size_t>(InventorySlot::k_weapon_1);
constexpr std::int64_t k_epoch_ns = 5;

PlayerState gunner(std::uint64_t id, WeaponType side, std::uint8_t team, std::int64_t x_mm) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit::SuitType::k_heavy;
    p.spawn.team_id = team;
    p.spawn.loadout.weapons[k_side] = side;
    p.live.slots.magazine_rounds[k_side] = magazineRounds(side);
    p.live.slots.current = static_cast<std::uint8_t>(k_side);
    p.live.vitals.energy = suit::describe(p.spawn.suit_type).energy;
    p.live.vitals.armor = suit::describe(p.spawn.suit_type).armor;
    p.live.body.grounded = true;
    p.live.body.position.x = exactLengthFromMm(x_mm);
    p.live.body.prev_position = p.live.body.position;
    return p;
}

TickPoint tickAt(int t) { return tickFromNanos(static_cast<std::int64_t>(t) * k_physics_tick_ns); }

PlayerInputState shootingAt(int t, bool fire, Vec3Point<ExactLength> target) {
    PlayerInputState in;
    in.controls.tick = tickAt(t);
    in.controls.aim_target = target;
    in.intents.fire_pressed = fire;
    in.controls.fire_held = fire;
    return in;
}

ProjectileState const* roundIn(WorldState const& w, std::uint64_t id) {
    for (ProjectileState const& p : w.projectiles) {
        if (p.spawn.id == id) return &p;
    }
    return nullptr;
}

TEST(OwnShotVerdictTest, ARejectedOwnRoundEndsInTheLedgerAtItsLastObservedPosition) {
    WorldState initial;
    // Ids above 0: an agent 0's first round has id 0, which names no round (applyVerdicts).
    constexpr std::uint64_t k_local = 3;
    initial.agents = {gunner(k_local, WeaponType::k_pistol, 1, 0),
                      gunner(4, WeaponType::k_pistol, 2, 40'000)};
    GameClient client(flatFloor(), k_local, initial, 512);
    RoundLedger ledger;
    Vec3Point<ExactLength> const far_up{-40'000 * mm, 0 * mm, 20'000 * mm};

    std::optional<AgentAction> shot;
    std::uint64_t round_id = 0;
    int t = 1;
    for (; t <= 4 || !shot; ++t) {
        ASSERT_LT(t, 20) << "test setup: the shot is fired";
        PredictedTick const predicted = client.predict(shootingAt(t, t == 2, far_up));
        for (AgentAction const& a : predicted.actions) {
            if (a.kind == ActionKind::k_fire) shot = a;
        }
        if (!predicted.fires.empty()) round_id = predicted.fires.front().projectile_id;
        ledger.observe(client.state());
    }
    ProjectileState const* alive = roundIn(client.state(), round_id);
    ASSERT_NE(alive, nullptr) << "test setup: the round is still flying";
    Vec3Point<ExactLength> const last_position = alive->live.position;
    TickPoint const last_tick = client.state().tick;

    ASSERT_EQ(shot->first_projectile_id, round_id) << "the fire action names its round";
    client.applyVerdicts({ActionVerdict{.seq = shot->seq, .kind = VerdictKind::k_rejected}});
    EXPECT_EQ(roundIn(client.state(), round_id), nullptr) << "the rejected round leaves state()";
    (void)client.predict(shootingAt(t, false, far_up));
    ledger.observe(client.state());

    int ended = 0;
    for (EndedRound const& r : ledger.ended()) {
        if (r.id != round_id) continue;
        ++ended;
        EXPECT_QUANTITY_EQ(r.end_position.x, last_position.x);
        EXPECT_QUANTITY_EQ(r.end_position.y, last_position.y);
        EXPECT_QUANTITY_EQ(r.end_position.z, last_position.z);
        EXPECT_EQ(r.end_tick, last_tick);
    }
    EXPECT_EQ(ended, 1);
}

TEST(OwnShotFeedbackSmoke, AnOwnDiscIntoTheFloorIsLedOnceAndNotDoubledByTheServer) {
    GameMap const map = flatFloor();
    GameServer server(map, Slice{}, 256);
    std::uint64_t const local = server.addAgent(gunner(0, WeaponType::k_disc_launcher_m, 1, 0));
    (void)server.addAgent(gunner(0, WeaponType::k_disc_launcher_m, 2, 40'000));
    GameClient client(map, local, server.state(), 256);

    OwnBlastLeads own_leads;
    LedExplosions led_sounds;
    RemoteExplosionFeed feed;
    Vec3Point<ExactLength> const floor_behind{-6'000 * mm, 0 * mm, 0 * mm};
    std::size_t explosion_sounds = 0;
    std::vector<TickPoint> predicted_blast_ticks;

    for (int t = 1; t <= 400; ++t) {
        std::int64_t const now_ns = static_cast<std::int64_t>(t) * k_physics_tick_ns;
        PlayerInputState const in = shootingAt(t, t == 5, floor_behind);
        PredictedTick const predicted = client.predict(in);
        OwnStepCues const cues =
            ownStepCues(predicted.fires, predicted.explosions, predicted.local_blocked_hit,
                        client.state().agents, now_ns, k_epoch_ns, &own_leads);
        for (ExplosionEvent const& e : cues.led) {
            predicted_blast_ticks.push_back(e.tick);
            feed.lead(e.projectile_id, Explosion{.position = e.position,
                                                 .source_weapon = e.weapon,
                                                 .spawn_timestamp = e.tick});
            led_sounds.lead(e.projectile_id, toSoundVec3(e.position), now_ns);
        }
        for (SoundEvent const& s : cues.sounds) {
            explosion_sounds += s.kind == SoundKind::k_explosion ? 1U : 0U;
        }

        server.setInput(local, in);
        server.tick();
        std::vector<NetGameEvent> const net = toNetEvents(server.events());
        feed.ingest(net);
        for (SoundEvent const& s : liveNetEventSounds(net, local, server.state().agents, now_ns,
                                                      k_epoch_ns, &led_sounds)) {
            explosion_sounds += s.kind == SoundKind::k_explosion ? 1U : 0U;
        }
    }

    ASSERT_EQ(predicted_blast_ticks.size(), 1U) << "the client leads its disc's blast once";
    EXPECT_EQ(explosion_sounds, 1U);
    ASSERT_EQ(feed.explosions().size(), 1U);
    EXPECT_EQ(feed.explosions()[0].spawn_timestamp, predicted_blast_ticks[0]);
}

}  // namespace
}  // namespace unbound
