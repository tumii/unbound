/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cstddef>
#include <cstdint>
#include <numbers>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/client/game_client.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/held_controls.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// GameClient predicts every remote with the controls its own state carries (predict()): its view,
// laser bit and held levels, no actions. Against a server that steps the remote on fixed controls,
// the client's prediction of that remote is therefore exact while those controls stay constant.
namespace unbound {
namespace {

constexpr std::uint64_t k_local = 1;
constexpr std::uint64_t k_remote = 2;

PlayerState const* findAgent(WorldState const& world, std::uint64_t id) {
    for (PlayerState const& a : world.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

PlayerState& agentIn(WorldState& world, std::uint64_t id) {
    for (PlayerState& a : world.agents) {
        if (a.spawn.agent_id == id) return a;
    }
    ADD_FAILURE() << "no agent " << id;
    return world.agents.front();
}

std::uint16_t const k_remote_yaw = yawToQuantum(std::numbers::pi / 2.0);

/// The fixed controls the server steps remote 2 with at `tick`: `held`'s levels and view `yaw`.
PlayerControls remoteControls(HeldControls const& held, TickPoint tick, std::uint16_t yaw) {
    return withHeld(PlayerControls{.tick = tick, .view_yaw = yaw}, held);
}

/// Local agent 1 at x = `local_x`, remote 2 at x = `remote_x`, both at the given heights.
WorldState pair(double local_x, double local_z, double remote_x, double remote_z) {
    WorldState w;
    w.agents.push_back(makeAgent(local_x, local_z, k_local));
    w.agents.push_back(makeAgent(remote_x, remote_z, k_remote));
    return w;
}

/// A client and a server world started from the same state. Each step() predicts the local agent
/// idle and steps the server with the local agent's predicted controls and actions and remote 2 on
/// its fixed controls (view yaw 90 deg unless given).
class Session {
   public:
    Session(GameMap map, WorldState const& initial, HeldControls held,
            std::uint16_t yaw = k_remote_yaw)
        : m_map(std::move(map)),
          m_server(initial),
          m_client(m_map, k_local, initial, 512),
          m_held(held),
          m_yaw(yaw) {}

    void step() {
        PredictedTick const tick = m_client.predict(PlayerInputState{});
        WorldInput wi;
        for (PlayerState const& a : m_server.agents) {
            if (a.spawn.agent_id == k_local) {
                wi.agent_inputs.push_back(AgentInput{tick.controls, tick.actions});
            } else {
                wi.agent_inputs.push_back(AgentInput{
                    remoteControls(m_held, tick.controls.tick, m_yaw), std::vector<AgentAction>{}});
            }
        }
        m_server = stepWorld(m_server, wi, m_map);
    }

    /// Steps `n` ticks, then applies the server's world as a snapshot of the client's own tick.
    void leadAndSnapshot(int n) {
        for (int t = 0; t < n; ++t) step();
        m_client.applySnapshot(m_server);
    }

    GameClient& client() { return m_client; }
    WorldState const& server() const { return m_server; }

   private:
    GameMap m_map;
    WorldState m_server;
    GameClient m_client;
    HeldControls m_held;
    std::uint16_t m_yaw;
};

/// Remote 2 in the client's prediction equals remote 2 on the server: body, look and the fields
/// the held levels drive.
void expectRemoteMatches(Session& s) {
    PlayerState const* got = findAgent(s.client().state(), k_remote);
    PlayerState const* want = findAgent(s.server(), k_remote);
    ASSERT_NE(got, nullptr);
    ASSERT_NE(want, nullptr);
    EXPECT_EQ(toNanos(s.client().tick()), toNanos(s.server().tick));
    AgentBody const& a = got->live.body;
    AgentBody const& b = want->live.body;
    EXPECT_QUANTITY_EQ(a.position.x, b.position.x);
    EXPECT_QUANTITY_EQ(a.position.y, b.position.y);
    EXPECT_QUANTITY_EQ(a.position.z, b.position.z);
    EXPECT_QUANTITY_EQ(a.velocity.x, b.velocity.x);
    EXPECT_QUANTITY_EQ(a.velocity.y, b.velocity.y);
    EXPECT_QUANTITY_EQ(a.velocity.z, b.velocity.z);
    EXPECT_EQ(a.jetting, b.jetting);
    EXPECT_EQ(a.jet_thrust_dir.x, b.jet_thrust_dir.x);
    EXPECT_EQ(a.jet_thrust_dir.y, b.jet_thrust_dir.y);
    EXPECT_EQ(a.jet_thrust_dir.z, b.jet_thrust_dir.z);
    EXPECT_EQ(a.skiing, b.skiing);
    EXPECT_EQ(a.ski_locked, b.ski_locked);
    EXPECT_EQ(a.attach_work_mm_s, b.attach_work_mm_s);
    EXPECT_QUANTITY_EQ(got->live.slots.spin_ns, want->live.slots.spin_ns);
    EXPECT_EQ(got->live.look.view_yaw, want->live.look.view_yaw);
    EXPECT_EQ(got->live.look.view_pitch, want->live.look.view_pitch);
    EXPECT_EQ(got->live.look.laser_on, want->live.look.laser_on);
    EXPECT_EQ(got->live.look.held, want->live.look.held);
}

/// Leads `lead` ticks, applies the server's snapshot at T and predicts 10 ticks, checking remote 2
/// at T + 1, T + 5 and T + 10. Returns whether `driven` held for remote 2 on the server at any of
/// those ticks (the positive control that the level does something here).
template <typename Driven>
bool expectExactAfterSnapshot(Session& s, int lead, Driven driven) {
    s.leadAndSnapshot(lead);
    bool seen = false;
    for (int k = 1; k <= 10; ++k) {
        s.step();
        if (k == 1 || k == 5 || k == 10) {
            SCOPED_TRACE(k);
            expectRemoteMatches(s);
        }
        seen |= driven(*findAgent(s.server(), k_remote));
    }
    return seen;
}

constexpr int k_lead = 6;  // remote 2 holds its controls from T - 6 on

TEST(CarriedRemoteTest, ARemoteOnConstantControlsIsPredictedExactly) {
    HeldControls held;
    held.jet_held = true;
    held.move_forward = true;
    Session s(makeFlatMap(), pair(-3000.0, 0.0, 3000.0, 0.0), held);
    bool const jetted = expectExactAfterSnapshot(
        s, k_lead, [](PlayerState const& r) { return r.live.body.jetting; });
    EXPECT_TRUE(jetted) << "setup: the server's remote must jet";
    EXPECT_EQ(findAgent(s.client().state(), k_remote)->live.look.view_yaw, k_remote_yaw);
}

/// 9x9 cells, 2000 mm apart, one floor tilted along +x at slope 0.2 (height 0.2 * x mm).
GameMap slope() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(map_fixtures_detail::buildTiltedLayer(
        k_n, k_n, k_cell, 0.2, 0.0, [](double x_mm, double) { return 0.2 * x_mm; }));
    buildRegionIndex(&map);
    return map;
}

TEST(CarriedRemoteTest, ACarriedSkiLevelOnASlopeIsPredictedExactly) {
    HeldControls held;
    held.ski_held = true;
    Session s(slope(), pair(-6000.0, -1200.0 + 300.0, 2000.0, 400.0 + 300.0), held);
    bool const skied = expectExactAfterSnapshot(
        s, k_lead, [](PlayerState const& r) { return r.live.body.skiing; });
    EXPECT_TRUE(skied) << "setup: the server's remote must ski";
}

TEST(CarriedRemoteTest, ACarriedAttachLevelAgainstAWallIsPredictedExactly) {
    HeldControls held;
    held.ski_held = true;
    held.attach_held = true;
    double const r = toMillimetersF64(suit::describe(suit::SuitType::k_light).radius);
    WorldState initial = pair(-4000.0, 0.0, 7800.0 - r - 20.0, 1500.0);
    initial.rules.constraint = freeHeading();
    Session s(verticalSideCavern(), initial, held);  // looking along the wall
    bool const attached = expectExactAfterSnapshot(s, 2, [](PlayerState const& p) {
        return p.live.body.ski_locked || p.live.body.attach_work_mm_s > 0;
    });
    EXPECT_TRUE(attached) << "setup: the server's remote must lock to the wall";
}

constexpr auto k_chaingun_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);

/// pair() with remote 2's chaingun slot current.
WorldState chaingunPair() {
    WorldState w = pair(-3000.0, 0.0, 3000.0, 0.0);
    agentIn(w, k_remote).live.slots.current = k_chaingun_slot;
    return w;
}

HeldControls firing() {
    HeldControls held;
    held.fire_held = true;
    return held;
}

TEST(CarriedRemoteTest, ACarriedFireLevelSpinsTheChaingunExactly) {
    Session s(makeFlatMap(), chaingunPair(), firing());
    bool const spun = expectExactAfterSnapshot(
        s, k_lead, [](PlayerState const& r) { return r.live.slots.spin_ns > 0 * ns; });
    EXPECT_TRUE(spun) << "setup: the server's remote must spin its chaingun";
}

TEST(CarriedRemoteTest, ACarriedFireLevelKeepsTheSpinRisingAcrossSnapshots) {
    Session s(makeFlatMap(), chaingunPair(), firing());
    weapon::WeaponType const gun =
        findAgent(s.server(), k_remote)->spawn.loadout.weapons[k_chaingun_slot];
    NanosecondI64 const spinup = weaponSpinup(gun);
    NanosecondI64 last = 0 * ns;
    auto const check = [&](char const* when) {
        SCOPED_TRACE(when);
        PlayerState const* r = findAgent(s.client().state(), k_remote);
        ASSERT_NE(r, nullptr);
        EXPECT_TRUE(presentationOf(s.client().presentation(), k_remote).spin_rising);
        EXPECT_GE(r->live.slots.spin_ns, last);
        last = r->live.slots.spin_ns;
    };
    s.leadAndSnapshot(4);
    check("first snapshot");
    for (int t = 0; t < 3; ++t) {
        s.step();
        check("predicted");
    }
    s.leadAndSnapshot(0);
    check("second snapshot");
    for (int t = 0; t < 3; ++t) {
        s.step();
        check("predicted");
    }
    EXPECT_LT(last, spinup) << "setup: still below spin-up";
}

TEST(CarriedRemoteTest, ACarriedFireLevelCreatesNoRemoteProjectileInPrediction) {
    Session s(makeFlatMap(), chaingunPair(), firing());
    weapon::WeaponType const gun =
        findAgent(s.server(), k_remote)->spawn.loadout.weapons[k_chaingun_slot];
    for (int t = 0; t < 60; ++t) s.step();
    // The snapshot's truth: no round of remote 2 in flight.
    WorldState snapshot = s.server();
    std::erase_if(snapshot.projectiles,
                  [](ProjectileState const& p) { return p.spawn.owner == k_remote; });
    s.client().applySnapshot(snapshot);
    ASSERT_EQ(findAgent(s.client().state(), k_remote)->live.slots.spin_ns, weaponSpinup(gun))
        << "setup: the chaingun is spun up";
    for (int t = 0; t < 20; ++t) {
        (void)s.client().predict(PlayerInputState{});
        for (ProjectileState const& p : s.client().state().projectiles) {
            EXPECT_NE(p.spawn.owner, k_remote) << "predicted tick " << t;
        }
    }
}

TEST(CarriedRemoteTest, AnUncoveredRemoteKeepsItsStateAndNextStepsOnItsHeldLevels) {
    HeldControls held;
    held.jet_held = true;
    held.move_forward = true;
    Session s(makeFlatMap(), pair(-3000.0, 0.0, 3000.0, 0.0), held);
    s.leadAndSnapshot(k_lead);
    for (int t = 0; t < 3; ++t) s.step();
    PlayerState const before = *findAgent(s.client().state(), k_remote);
    ASSERT_EQ(before.live.look.held, held) << "setup: the client's remote carries the levels";

    WorldState partial = s.server();
    std::erase_if(partial.agents,
                  [](PlayerState const& a) { return a.spawn.agent_id == k_remote; });
    s.client().applySnapshot(partial, /*full=*/false, k_every_action_received,
                             /*complete=*/false);
    PlayerState const* kept = findAgent(s.client().state(), k_remote);
    ASSERT_NE(kept, nullptr);
    EXPECT_QUANTITY_EQ(kept->live.body.position.x, before.live.body.position.x);
    EXPECT_QUANTITY_EQ(kept->live.body.position.z, before.live.body.position.z);
    EXPECT_QUANTITY_EQ(kept->live.body.velocity.z, before.live.body.velocity.z);
    EXPECT_EQ(kept->live.look.held, before.live.look.held);
    EXPECT_EQ(kept->live.look.view_yaw, before.live.look.view_yaw);

    // The remote before the call was exact, so its next step on its held levels is the server's.
    s.step();
    expectRemoteMatches(s);
}

// ---- presentation(): dash and shield block stamped at the client's present --------------------

/// A client of local 1 and remote 2 that has applied one unchanged snapshot; `previous` gets it.
GameClient baselined(WorldState* previous) {
    GameClient client(makeFlatMap(), k_local, pair(-3000.0, 0.0, 3000.0, 0.0), 512);
    (void)client.predict(PlayerInputState{});
    *previous = client.state();
    client.applySnapshot(*previous);
    return client;
}

/// Records the client's world one tick on, then predicts `ahead` more ticks: a snapshot base
/// behind the client's present.
WorldState laggingBase(GameClient& client, int ahead) {
    (void)client.predict(PlayerInputState{});
    WorldState const base = client.state();
    for (int t = 0; t < ahead; ++t) (void)client.predict(PlayerInputState{});
    return base;
}

TEST(CarriedRemoteTest, ARevealedDashIsStampedAtTheClientsPresent) {
    WorldState previous;
    GameClient client = baselined(&previous);
    WorldState snap = laggingBase(client, 5);
    TickPoint const present = client.tick();
    ASSERT_NE(toNanos(present), toNanos(snap.tick)) << "setup: the snapshot lags";
    NanosecondI64 const raised =
        agentIn(previous, k_remote).live.vitals.overcharge_remaining_ns + 500'000'000 * ns;
    agentIn(snap, k_remote).live.vitals.overcharge_remaining_ns = raised;
    client.applySnapshot(snap);
    EXPECT_EQ(presentationOf(client.presentation(), k_remote).last_dash_at, present);

    // A later snapshot of the same overcharge (no new rise) leaves the stamp.
    WorldState same = laggingBase(client, 3);
    agentIn(same, k_remote).live.vitals.overcharge_remaining_ns = raised;
    client.applySnapshot(same);
    EXPECT_EQ(presentationOf(client.presentation(), k_remote).last_dash_at, present);

    // A later rise is stamped at the later present.
    WorldState again = laggingBase(client, 3);
    TickPoint const later = client.tick();
    agentIn(again, k_remote).live.vitals.overcharge_remaining_ns = raised + 500'000'000 * ns;
    client.applySnapshot(again);
    EXPECT_EQ(presentationOf(client.presentation(), k_remote).last_dash_at, later);
}

TEST(CarriedRemoteTest, ARevealedShieldBlockIsStampedAtTheClientsPresentForEveryAgent) {
    WorldState previous;
    GameClient client = baselined(&previous);
    WorldState snap = laggingBase(client, 5);
    TickPoint const present = client.tick();
    ASSERT_NE(toNanos(present), toNanos(snap.tick)) << "setup: the snapshot lags";
    for (std::uint64_t const id : {k_local, k_remote}) {
        PlayerState& a = agentIn(snap, id);
        a.live.vitals.shield = agentIn(previous, id).live.vitals.shield - 100;
        a.live.vitals.last_damage = snap.tick;
    }
    client.applySnapshot(snap);
    EXPECT_EQ(presentationOf(client.presentation(), k_remote).last_shield_block, present);
    EXPECT_EQ(presentationOf(client.presentation(), k_local).last_shield_block, present);

    // A later snapshot of the same hit leaves the stamp; a later hit moves it to the new present.
    WorldState same = laggingBase(client, 3);
    TickPoint const hit = snap.tick;
    agentIn(same, k_remote).live.vitals.shield = agentIn(snap, k_remote).live.vitals.shield - 100;
    agentIn(same, k_remote).live.vitals.last_damage = hit;
    client.applySnapshot(same);
    EXPECT_EQ(presentationOf(client.presentation(), k_remote).last_shield_block, present);

    WorldState again = laggingBase(client, 3);
    TickPoint const later = client.tick();
    agentIn(again, k_remote).live.vitals.shield = agentIn(same, k_remote).live.vitals.shield - 100;
    agentIn(again, k_remote).live.vitals.last_damage = again.tick;
    client.applySnapshot(again);
    EXPECT_EQ(presentationOf(client.presentation(), k_remote).last_shield_block, later);
}

// ---- carried over from the removed carry tests: still promised -------------------------------

TEST(CarriedRemoteTest, ARemoteAbsentFromACompleteSnapshotIsAbsentFromState) {
    GameClient client(makeFlatMap(), k_local, pair(-3000.0, 0.0, 3000.0, 0.0), 512);
    (void)client.predict(PlayerInputState{});
    WorldState snapshot = client.state();
    std::erase_if(snapshot.agents,
                  [](PlayerState const& a) { return a.spawn.agent_id == k_remote; });
    client.applySnapshot(snapshot);
    EXPECT_EQ(findAgent(client.state(), k_remote), nullptr);
    (void)client.predict(PlayerInputState{});
    EXPECT_EQ(findAgent(client.state(), k_remote), nullptr);
}

TEST(CarriedRemoteTest, TheLocalAgentDecidesFromItsInputNotFromItsCarriedLevels) {
    GameClient client(makeFlatMap(), k_local, pair(-3000.0, 0.0, 3000.0, 0.0), 512);
    (void)client.predict(PlayerInputState{});
    WorldState snapshot = client.state();
    PlayerState& local = agentIn(snapshot, k_local);
    local.live.look.held.jet_held = true;
    local.live.look.view_yaw = k_remote_yaw;
    client.applySnapshot(snapshot);

    PlayerInputState in;
    in.controls.view_yaw = yawToQuantum(1.0);
    (void)client.predict(in);
    PlayerState const* got = findAgent(client.state(), k_local);
    ASSERT_NE(got, nullptr);
    EXPECT_EQ(got->live.look.view_yaw, yawToQuantum(1.0));
    EXPECT_FALSE(got->live.body.jetting);
    EXPECT_FALSE(got->live.look.held.jet_held);
}

}  // namespace
}  // namespace unbound
