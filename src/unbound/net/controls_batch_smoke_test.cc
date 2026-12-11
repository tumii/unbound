/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <map>
#include <optional>
#include <vector>

#include "src/unbound/client/game_client.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/testing/snapshot_receiver.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

// Smoke test: a GameClient joiner sends, every tick, encodeInputs of its last 8 stamped controls
// to a real GameHost over a LoopbackLink, and every 5th of those datagrams is lost. The host
// applies, for every tick, exactly the controls the client stamped for it.
namespace unbound {
namespace {

constexpr std::size_t k_redundant_controls = 8;
constexpr int k_lead_ticks = 4;

std::uint64_t join(GameHost& host, LoopbackLink& link, Loadout const& loadout,
                   ReliableStream& stream, std::int64_t& now) {
    Channel& c = link.client();
    std::uint64_t id = k_unspawned_agent_id;
    bool welcomed = false;
    for (int t = 0; t < 600 && id == k_unspawned_agent_id; ++t) {
        if (!welcomed && t % 10 == 0) c.send(encodeHello());
        if (welcomed && t % 10 == 0)
            c.send(encodeSpawnRequest(SpawnRequestData{loadout, -2000, 0}));
        link.advance();
        host.poll();
        host.tick();
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : c.receive()) {
            try {
                stream.unwrap(std::move(dg), &inner);
            } catch (std::exception const&) {
            }
        }
        for (std::vector<std::byte>& out : stream.drainOutgoing(++now)) c.send(std::move(out));
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            welcomed = true;
            std::uint64_t const got = decodeWelcomeAgentId(dg);
            if (got != k_unspawned_agent_id) id = got;
        }
    }
    return id;
}

void expectSameControls(PlayerControls const& got, PlayerControls const& want) {
    EXPECT_EQ(toNanos(got.tick), toNanos(want.tick));
    EXPECT_EQ(got.move_left, want.move_left);
    EXPECT_EQ(got.move_right, want.move_right);
    EXPECT_EQ(got.move_forward, want.move_forward);
    EXPECT_EQ(got.move_back, want.move_back);
    EXPECT_EQ(got.jet_held, want.jet_held);
    EXPECT_EQ(got.thrust_z, want.thrust_z);
    EXPECT_EQ(got.ski_held, want.ski_held);
    EXPECT_EQ(got.attach_held, want.attach_held);
    EXPECT_EQ(got.laser_held, want.laser_held);
    EXPECT_EQ(got.fire_held, want.fire_held);
    EXPECT_EQ(got.melee_held, want.melee_held);
    EXPECT_EQ(got.view_yaw, want.view_yaw);
    EXPECT_EQ(got.view_pitch, want.view_pitch);
    ASSERT_EQ(got.aim_target.has_value(), want.aim_target.has_value());
    if (want.aim_target) {
        EXPECT_EQ(got.aim_target->x, want.aim_target->x);
        EXPECT_EQ(got.aim_target->y, want.aim_target->y);
        EXPECT_EQ(got.aim_target->z, want.aim_target->z);
    }
}

TEST(ControlsBatchSmokeTest, RedundantBatchesFillEveryFifthDroppedInputDatagram) {
    GameMap const map = flatFloor();
    WorldState initial;
    PlayerState host_ego = makeAgent(3000.0, 0.0, k_ego_agent_id);
    host_ego.live.body.grounded = true;
    initial.agents = {host_ego};
    LinkConditions cond;
    cond.latency_ticks = 1;
    LoopbackLink link(cond);
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double) {
            PlayerState p = makeAgent(x, 0.0);
            p.live.body.grounded = true;
            return p;
        },
        256, 5);

    ReliableStream stream{ReliableStreamConfig{.initial_rto_ticks = 1,
                                               .min_rto_ticks = 1,
                                               .max_rto_ticks = 1,
                                               .max_resends_per_drain = 64}};
    std::int64_t now = 0;
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    std::uint64_t const id = join(host, link, loadout, stream, now);
    ASSERT_NE(id, k_unspawned_agent_id) << "the joiner never spawned";
    GameClient client(map, id, host.state(), 512);
    Channel& c = link.client();

    std::deque<PlayerControls> recent;
    std::map<std::int64_t, PlayerControls> stamped;  // tick ns -> the controls stamped for it
    std::map<std::int64_t, int> stamped_at;          // tick ns -> the loop tick that stamped it
    int sent = 0;
    int dropped = 0;
    int checked = 0;
    std::int64_t step = 0;
    std::int64_t last_snapshot_ns = -1;
    TestSnapshotReceiver snapshots;
    for (int t = 1; t <= 300; ++t) {
        link.advance();
        // Snapshots keep the prediction anchored; everything else is ignored.
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : c.receive()) {
            try {
                stream.unwrap(std::move(dg), &inner);
            } catch (std::exception const&) {
            }
        }
        for (std::vector<std::byte> const& dg : inner) {
            std::optional<ReceivedSnapshot> const received = snapshots.receive(dg);
            if (!received) continue;
            WorldState const& snap = received->world;
            SnapshotSections const sections = received->sections;
            if (toNanos(snap.tick) <= last_snapshot_ns) continue;
            last_snapshot_ns = toNanos(snap.tick);
            client.applySnapshot(snap, hasSection(sections, SnapshotSections::k_projectiles),
                                 received->actions_received);
        }
        for (std::vector<std::byte>& out : stream.drainOutgoing(++now)) c.send(std::move(out));

        while (toNanos(client.state().tick) <
               toNanos(host.state().tick) + k_lead_ticks * k_physics_tick_ns) {
            ++step;
            PlayerInputState in;
            in.controls.view_yaw = static_cast<std::uint16_t>(step * 977);
            in.controls.view_pitch = static_cast<std::int16_t>((step * 131) % 32769 - 16384);
            in.controls.aim_target =
                Vec3Point<ExactLength>{(step * 37) * mm, (-step * 11) * mm, (2000 + step) * mm};
            in.controls.fire_held = step > 40 && step <= 120;
            in.controls.jet_held = (step / 15) % 2 == 1;
            in.controls.thrust_z = in.controls.jet_held ? std::int8_t{1} : std::int8_t{0};
            in.controls.move_right = (step / 25) % 2 == 0;
            PredictedTick const p = client.predict(in);
            stamped[toNanos(p.controls.tick)] = p.controls;
            stamped_at[toNanos(p.controls.tick)] = t;
            recent.push_back(p.controls);
            if (recent.size() > k_redundant_controls) recent.pop_front();
            ++sent;
            if (sent % 5 == 0) {
                ++dropped;  // lost before the host sees it
            } else {
                c.send(encodeInputs(std::vector<PlayerControls>(recent.begin(), recent.end())));
            }
        }

        host.setLocalInput(PlayerInputState{});
        host.poll();
        host.tick();

        WorldInput const* applied = host.lastAppliedInput();
        ASSERT_NE(applied, nullptr);
        auto const want = stamped.find(toNanos(host.state().tick));
        // Ticks before the joiner's first stamp, and those stamped in this very loop tick (the
        // start, before the lead is built up): no datagram can have reached the host yet.
        if (want == stamped.end() || stamped_at[want->first] >= t) continue;
        std::optional<std::size_t> index;
        for (std::size_t i = 0; i < host.state().agents.size(); ++i) {
            if (host.state().agents[i].spawn.agent_id == id) index = i;
        }
        ASSERT_TRUE(index.has_value()) << "the joiner left the host's world";
        ASSERT_LT(*index, applied->agent_inputs.size()) << "tick " << t;
        SCOPED_TRACE(testing::Message() << "tick " << t);
        expectSameControls(applied->agent_inputs[*index].controls, want->second);
        ++checked;
    }
    EXPECT_GT(dropped, 50);
    EXPECT_GT(checked, 280) << "the host applied the joiner's stamped controls on too few ticks";
}

}  // namespace
}  // namespace unbound
