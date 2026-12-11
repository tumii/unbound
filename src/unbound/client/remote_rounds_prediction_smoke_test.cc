/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke test: a remote shooter's discs through an in-process server, predicted by a GameClient fed
// from a RemoteProjectileReconstructor in the joined session's order (predict, note each fed round
// contact, step the reconstructor at the client's tick with the client's agents, add its new
// rounds). The client runs 5 ticks ahead of the server, gets the server's events 8 ticks after
// their tick and a snapshot every 5 server ticks (three lean, the fourth full). A disc at the
// ego's feet pushes the predicted ego exactly as the server does, before any snapshot shows it; a
// disc into a standing remote ends where the prediction ended it.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/client/game_client.hpp"
#include "src/unbound/client/remote_projectile_reconstructor.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr std::uint8_t k_gun_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
constexpr int k_settle_ticks = 300;  // a spawn falls about 1.5 s; wait until all stand
constexpr int k_lead_ticks = 5;
constexpr int k_event_delay_ticks = 8;
constexpr int k_snapshot_every = 5;
constexpr int k_run_ticks = 400;
constexpr int k_second_shot = 200;

PlayerState const* findAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

ProjectileState const* findRound(std::vector<ProjectileState> const& list, std::uint64_t id) {
    for (ProjectileState const& p : list) {
        if (p.spawn.id == id) return &p;
    }
    return nullptr;
}

struct EgoKinematics {
    Vec3Point<ExactLength> position;
    Vec3<ExactSpeed> velocity;
};

EgoKinematics egoOf(WorldState const& w, std::uint64_t id) {
    PlayerState const* a = findAgent(w, id);
    EXPECT_NE(a, nullptr);
    if (a == nullptr) return {};
    return {a->live.body.position, a->live.body.velocity};
}

void expectSameKinematics(EgoKinematics const& got, EgoKinematics const& want, char const* what,
                          std::int64_t tick_ns) {
    EXPECT_QUANTITY_EQ(got.position.x, want.position.x) << what << " at " << tick_ns;
    EXPECT_QUANTITY_EQ(got.position.y, want.position.y) << what << " at " << tick_ns;
    EXPECT_QUANTITY_EQ(got.position.z, want.position.z) << what << " at " << tick_ns;
    EXPECT_QUANTITY_EQ(got.velocity.x, want.velocity.x) << what << " at " << tick_ns;
    EXPECT_QUANTITY_EQ(got.velocity.y, want.velocity.y) << what << " at " << tick_ns;
    EXPECT_QUANTITY_EQ(got.velocity.z, want.velocity.z) << what << " at " << tick_ns;
}

TEST(RemoteRoundsPredictionSmoke, FedDiscsPushTheEgoAsTheServerAndEndWhereThePredictionEndedThem) {
    GameMap const map = wideFlatFloor();
    GameServer server(map, Slice{}, 512);
    std::uint64_t const ego =
        server.addAgent(makeAgent(-20'000.0, 0.0, 0, suit::SuitType::k_light));
    PlayerState shooter = makeAgent(0.0, 0.0, 0, suit::SuitType::k_light);
    shooter.spawn.loadout.weapons[k_gun_slot] = weapon::WeaponType::k_disc_launcher_m;
    shooter.live.slots.current = k_gun_slot;
    std::uint64_t const a = server.addAgent(shooter);
    std::uint64_t const b = server.addAgent(makeAgent(20'000.0, 0.0, 0, suit::SuitType::k_light));

    PlayerInputState idle;
    idle.intents.select_slot = k_gun_slot;
    for (int t = 0; t < k_settle_ticks; ++t) {
        server.setInput(a, idle);
        server.tick();
    }
    for (std::uint64_t const id : {ego, a, b}) {
        PlayerState const* agent = findAgent(server.state(), id);
        ASSERT_NE(agent, nullptr);
        ASSERT_TRUE(agent->live.body.grounded) << "test setup: " << id << " stands";
    }
    PlayerState const ego_body = *findAgent(server.state(), ego);
    PlayerState const b_body = *findAgent(server.state(), b);
    std::int64_t const centre_mm =
        std::llround(suitCapsule(suit::SuitType::k_light).heightMm().numerical_value_in(mm) / 2.0);
    // At the floor 1 m in front of the ego's feet, then at B's body.
    Vec3Point<ExactLength> const at_feet{ego_body.live.body.position.x + 1'000 * mm,
                                         ego_body.live.body.position.y,
                                         ego_body.live.body.position.z};
    Vec3Point<ExactLength> const at_body{b_body.live.body.position.x, b_body.live.body.position.y,
                                         b_body.live.body.position.z + centre_mm * mm};

    GameClient client(map, ego, server.state(), 512);
    client.setRemoteRoundSource(RemoteRoundSource::k_feed);
    RemoteProjectileReconstructor reconstructor(ego);

    std::deque<NetGameEvent> pending;
    std::vector<std::uint64_t> disc_ids;
    std::optional<TickPoint> first_burst;
    std::map<std::int64_t, EgoKinematics> server_ego;
    std::map<std::int64_t, EgoKinematics> predicted_ego;  // first prediction of each tick
    std::optional<std::int64_t> newest_applied;
    std::optional<std::int64_t> first_join;
    std::map<std::int64_t, std::int64_t> newest_applied_when_predicted;
    struct Contact {
        FedRoundContact entry;
        bool held_at_entry = false;
    };
    std::vector<Contact> second_contacts;
    std::optional<TickPoint> second_contact_tick;
    int snapshots = 0;

    for (int i = 0; i < k_run_ticks; ++i) {
        PlayerInputState in = idle;
        if (i == 0 || i == k_second_shot) {
            in.controls.aim_target = i == 0 ? at_feet : at_body;
            in.controls.fire_held = true;
            in.intents.fire_pressed = true;
        }
        server.setInput(a, in);
        server.tick();
        server_ego[toNanos(server.state().tick)] = egoOf(server.state(), ego);
        for (NetGameEvent const& e : toNetEvents(server.events())) {
            if (e.kind == NetEventKind::k_fire && e.owner == a) disc_ids.push_back(e.projectile_id);
            if (e.kind == NetEventKind::k_explosion && !disc_ids.empty() &&
                e.projectile_id == disc_ids[0] && !first_burst) {
                first_burst = e.tick;
            }
            pending.push_back(e);
        }

        // The client: k_lead_ticks ahead of the server.
        TickPoint const target =
            tickFromNanos(toNanos(server.state().tick) + k_lead_ticks * k_test_tick_ns);
        while (client.tick() < target) {
            std::vector<NetGameEvent> due;
            while (!pending.empty() &&
                   toNanos(pending.front().tick) + k_event_delay_ticks * k_test_tick_ns <=
                       toNanos(client.tick())) {
                due.push_back(pending.front());
                pending.pop_front();
            }
            reconstructor.ingest(due, client.state().rules.constraint);
            for (NetGameEvent const& e : due) {
                if ((e.kind == NetEventKind::k_explosion || e.kind == NetEventKind::k_despawn) &&
                    isAgentMintedProjectileId(e.projectile_id)) {
                    client.endRound(e.projectile_id, e.tick);
                }
            }
            PredictedTick const predicted = client.predict(PlayerInputState{});
            std::int64_t const produced = toNanos(predicted.controls.tick);
            predicted_ego.try_emplace(produced, egoOf(client.state(), ego));
            newest_applied_when_predicted.try_emplace(produced, newest_applied.value_or(-1));
            for (FedRoundContact const& c : predicted.fed_round_contacts) {
                reconstructor.notePredictedContact(c.projectile_id, c.tick, c.position);
            }
            WorldState const& w = client.state();
            reconstructor.step(client.tick(), map, w.rules.constraint, w.deployables, w.agents,
                               w.rubber_patches);
            if (!reconstructor.newRounds().empty() && !first_join) {
                first_join = toNanos(client.tick());
            }
            client.addRemoteRounds(reconstructor.newRounds());

            if (second_contact_tick) {
                EXPECT_EQ(findRound(reconstructor.projectiles(), disc_ids[1]), nullptr)
                    << "omitted after its contact, at " << toNanos(client.tick());
            }
            for (FedRoundContact const& c : predicted.fed_round_contacts) {
                if (disc_ids.size() < 2 || c.projectile_id != disc_ids[1]) continue;
                Contact seen{c, false};
                if (ProjectileState const* p =
                        findRound(reconstructor.projectiles(), c.projectile_id)) {
                    seen.held_at_entry =
                        p->live.should_despawn && p->live.position.x == c.position.x &&
                        p->live.position.y == c.position.y && p->live.position.z == c.position.z;
                }
                second_contacts.push_back(seen);
                second_contact_tick = c.tick;
            }
        }

        // Snapshots: every k_snapshot_every server ticks, three lean then a full one.
        if ((i + 1) % k_snapshot_every == 0) {
            ++snapshots;
            bool const full = snapshots % 4 == 0;
            WorldState snap = server.state();
            if (!full) {
                snap.projectiles.clear();
                snap.explosions.clear();
            }
            EgoKinematics const before = egoOf(client.state(), ego);
            client.applySnapshot(snap, full);
            newest_applied = toNanos(snap.tick);
            if (first_join) {
                expectSameKinematics(egoOf(client.state(), ego), before, "apply",
                                     toNanos(snap.tick));
            }
        }
    }

    ASSERT_EQ(disc_ids.size(), 2U) << "test setup: two discs fired";
    ASSERT_TRUE(first_burst.has_value()) << "test setup: the first disc burst";
    ASSERT_TRUE(first_join.has_value());

    // The push: predicted at the burst tick before any snapshot at or after it was applied, and
    // equal to the server's.
    std::int64_t const h = toNanos(*first_burst);
    ASSERT_TRUE(newest_applied_when_predicted.contains(h));
    EXPECT_LT(newest_applied_when_predicted[h], h);
    ASSERT_TRUE(predicted_ego.contains(h) && predicted_ego.contains(h - k_test_tick_ns));
    ASSERT_TRUE(server_ego.contains(h) && server_ego.contains(h - k_test_tick_ns));
    EgoKinematics const& at_h = predicted_ego[h];
    EgoKinematics const& before_h = predicted_ego[h - k_test_tick_ns];
    EXPECT_TRUE(at_h.velocity.x != before_h.velocity.x || at_h.velocity.z != before_h.velocity.z)
        << "the ego is pushed in the prediction at the burst tick";
    for (int k = 0; k < 10; ++k) {
        std::int64_t const t = h + k * k_test_tick_ns;
        if (!predicted_ego.contains(t) || !server_ego.contains(t)) continue;
        expectSameKinematics(predicted_ego[t], server_ego[t], "predicted vs server", t);
    }

    // The second disc: one fed contact, held at its point by the reconstructor.
    ASSERT_EQ(second_contacts.size(), 1U);
    EXPECT_EQ(second_contacts[0].entry.agent_id, b);
    EXPECT_TRUE(second_contacts[0].held_at_entry)
        << "the reconstructor holds it at the entry's position with should_despawn";
}

}  // namespace
}  // namespace unbound
