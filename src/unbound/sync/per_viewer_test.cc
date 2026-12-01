/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/record_delta.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using Owner = std::optional<std::uint64_t>;
using Bytes = std::vector<std::byte>;

constexpr SnapshotSections k_pv = SnapshotSections::k_per_viewer;
constexpr SnapshotSections k_lean =
    SnapshotSections::k_agents_only | SnapshotSections::k_deployables;
constexpr SnapshotSections k_with_loadouts =
    SnapshotSections::k_full | SnapshotSections::k_loadouts;
constexpr std::uint64_t k_nobody = 999;

std::vector<SnapshotSections> masks() {
    return {SnapshotSections::k_full, k_lean, k_with_loadouts};
}

/// \brief An agent `id` with every owner-only field away from its public value; an aim target
///   when `aim` holds.
PlayerState ownedAgent(std::uint64_t id, bool aim) {
    PlayerState p = makeAgent(1000.0 * static_cast<double>(id), 4000.0, id);
    p.live.body.prev_position = Vec3Point<ExactLength>{
        p.live.body.position.x - 25 * mm, p.live.body.position.y, p.live.body.position.z + 40 * mm};
    p.live.body.ski_lock_drain_millis = 317;
    p.live.body.jet_drain_millis = 642;
    if (aim) p.live.look.aim_target = Vec3Point<ExactLength>{6000 * mm, 10 * mm, 1500 * mm};
    return p;
}

WorldState worldOf(std::vector<PlayerState> agents) {
    WorldState w;
    w.tick = tickFromNanos(37 * k_test_tick_ns);
    w.agents = std::move(agents);
    return w;
}

WorldState severalAgents() {
    return worldOf({ownedAgent(1, true), ownedAgent(2, false), ownedAgent(3, true)});
}

WorldState withRope() {
    WorldState w = worldOf({ownedAgent(4, true), ownedAgent(5, false)});
    w.agents[0].live.grapple.pivot_count = 2;
    return w;
}

struct NamedWorld {
    char const* name;
    WorldState world;
};

std::vector<NamedWorld> worlds() {
    return {{"none", worldOf({})},
            {"one", worldOf({ownedAgent(1, true)})},
            {"several", severalAgents()},
            {"rope", withRope()}};
}

std::vector<Owner> ownersFor(WorldState const& w) {
    std::vector<Owner> out{std::nullopt, k_nobody};
    for (PlayerState const& a : w.agents) out.emplace_back(a.spawn.agent_id);
    return out;
}

bool hasId(WorldState const& w, Owner owner) { return owner.has_value() && hasAgent(w, *owner); }

SnapshotRecord const& agentRecord(SnapshotRecords const& r, std::uint64_t id) {
    for (SnapshotRecord const& rec : r.sections[0]) {
        if (rec.key == id) return rec;
    }
    ADD_FAILURE() << "no agent record " << id;
    static SnapshotRecord const k_none;
    return k_none;
}

// --- publicAgentView ---

TEST(PublicAgentViewTest, ClearsExactlyTheFourOwnerOnlyFields) {
    PlayerState const agent = ownedAgent(1, true);
    PlayerState const view = publicAgentView(agent);
    EXPECT_QUANTITY_EQ(view.live.body.prev_position.x, agent.live.body.position.x);
    EXPECT_QUANTITY_EQ(view.live.body.prev_position.y, agent.live.body.position.y);
    EXPECT_QUANTITY_EQ(view.live.body.prev_position.z, agent.live.body.position.z);
    EXPECT_EQ(view.live.body.ski_lock_drain_millis, 0);
    EXPECT_EQ(view.live.body.jet_drain_millis, 0);
    EXPECT_FALSE(view.live.look.aim_target.has_value());

    // Every other field: put the four back and compare every serialized field.
    PlayerState restored = view;
    restored.live.body.prev_position = agent.live.body.prev_position;
    restored.live.body.ski_lock_drain_millis = agent.live.body.ski_lock_drain_millis;
    restored.live.body.jet_drain_millis = agent.live.body.jet_drain_millis;
    restored.live.look.aim_target = agent.live.look.aim_target;
    EXPECT_EQ(serializeWorldState(worldOf({restored}), k_with_loadouts),
              serializeWorldState(worldOf({agent}), k_with_loadouts));
}

TEST(PublicAgentViewTest, AnAlreadyPublicAgentIsUnchanged) {
    PlayerState const agent = makeAgent(1500.0, 3000.0, 6);
    ASSERT_FALSE(agent.live.look.aim_target.has_value());
    EXPECT_EQ(serializeWorldState(worldOf({publicAgentView(agent)}), k_with_loadouts),
              serializeWorldState(worldOf({agent}), k_with_loadouts));
}

// --- viewedBy ---

TEST(ViewedByTest, OwnerClassesDecideWhichAgentsArePublic) {
    WorldState const s = severalAgents();
    auto expect_view = [&](Owner owner, std::optional<std::size_t> kept) {
        WorldState const v = viewedBy(s, owner);
        ASSERT_EQ(v.agents.size(), s.agents.size());
        for (std::size_t i = 0; i < s.agents.size(); ++i) {
            PlayerState const want = kept == i ? s.agents[i] : publicAgentView(s.agents[i]);
            EXPECT_EQ(serializeWorldState(worldOf({v.agents[i]}), k_with_loadouts),
                      serializeWorldState(worldOf({want}), k_with_loadouts))
                << "agent index " << i;
        }
    };
    expect_view(std::nullopt, std::nullopt);
    expect_view(2, 1);
    expect_view(k_nobody, std::nullopt);
}

TEST(ViewedByTest, LeavesProjectilesDeployablesFlagsAndHeadUnchanged) {
    WorldState s = severalAgents();
    ProjectileState shot;
    shot.spawn.id = (1ULL << 32) | 5;
    shot.spawn.owner = 1;
    shot.live.position = Vec3Point<ExactLength>{2000 * mm, 10 * mm, 3000 * mm};
    shot.live.prev_position = Vec3Point<ExactLength>{1990 * mm, 10 * mm, 3050 * mm};
    s.projectiles.push_back(shot);
    DeployableState dep;
    dep.spawn.id = 77;
    s.deployables.push_back(dep);
    s.flags.push_back(FlagState{});
    s.next_deployable_id = 78;
    for (Owner const owner : ownersFor(s)) {
        SnapshotRecords const before = snapshotRecords(s, SnapshotSections::k_full);
        SnapshotRecords const after = snapshotRecords(viewedBy(s, owner), SnapshotSections::k_full);
        EXPECT_EQ(after.head, before.head);
        for (std::size_t sec = 1; sec < k_record_section_count; ++sec) {
            EXPECT_EQ(after.sections[sec], before.sections[sec]) << "section " << sec;
        }
    }
}

// --- serializeWorldState / deserializeWorldState with k_per_viewer ---

TEST(PerViewerSerializationTest, RoundTripIsTheViewedWorldAndReportsTheOwner) {
    for (NamedWorld const& nw : worlds()) {
        for (SnapshotSections const m : masks()) {
            for (Owner const owner : ownersFor(nw.world)) {
                SCOPED_TRACE(::testing::Message()
                             << nw.name << " mask " << static_cast<int>(m) << " owner "
                             << (owner ? static_cast<long long>(*owner) : -1));
                SnapshotSections got_sections = SnapshotSections::k_agents_only;
                Owner got_owner = 12345;
                WorldState const got =
                    deserializeWorldState(serializeWorldState(nw.world, m | k_pv, nullptr, owner),
                                          &got_sections, nullptr, &got_owner);
                EXPECT_EQ(serializeWorldState(got, m),
                          serializeWorldState(viewedBy(nw.world, owner), m));
                EXPECT_EQ(got_sections, m | k_pv);
                EXPECT_EQ(got_owner, hasId(nw.world, owner) ? owner : std::nullopt);
            }
        }
    }
}

TEST(PerViewerSerializationTest, FormByteIsOneForTheOwnerAndZeroForTheOthers) {
    WorldState const s = severalAgents();
    for (Owner const owner : ownersFor(s)) {
        SnapshotRecords const r =
            snapshotRecords(s, SnapshotSections::k_full | k_pv, nullptr, owner);
        ASSERT_EQ(r.sections[0].size(), s.agents.size());
        for (SnapshotRecord const& rec : r.sections[0]) {
            ASSERT_FALSE(rec.bytes.empty());
            EXPECT_EQ(rec.bytes[0], std::byte{owner == rec.key ? std::uint8_t{1} : std::uint8_t{0}})
                << "agent " << rec.key;
        }
    }
}

TEST(PerViewerSerializationTest, RecordLengthsFollowTheFormat) {
    // The 33/57-byte differences are the documented wire format.
    for (NamedWorld const& nw : {NamedWorld{"several", severalAgents()}, {"rope", withRope()}}) {
        for (SnapshotSections const m : masks()) {
            SnapshotRecords const plain = snapshotRecords(nw.world, m);
            SnapshotRecords const pub = snapshotRecords(nw.world, m | k_pv);
            for (PlayerState const& a : nw.world.agents) {
                std::uint64_t const id = a.spawn.agent_id;
                SnapshotRecords const own = snapshotRecords(nw.world, m | k_pv, nullptr, id);
                std::size_t const owner_len = agentRecord(own, id).bytes.size();
                std::size_t const public_len = agentRecord(pub, id).bytes.size();
                std::size_t const gap = a.live.look.aim_target.has_value() ? 57 : 33;
                EXPECT_EQ(owner_len, agentRecord(plain, id).bytes.size() + 1) << nw.name << id;
                EXPECT_EQ(public_len + gap, owner_len) << nw.name << id;
            }
        }
    }
}

TEST(PerViewerSerializationTest, OwnerIsIgnoredWithoutPerViewer) {
    for (NamedWorld const& nw : worlds()) {
        for (SnapshotSections const m : masks()) {
            for (Owner const owner : ownersFor(nw.world)) {
                EXPECT_EQ(serializeWorldState(nw.world, m, nullptr, owner),
                          serializeWorldState(nw.world, m));
                EXPECT_EQ(snapshotRecords(nw.world, m, nullptr, owner),
                          snapshotRecords(nw.world, m));
            }
        }
    }
}

TEST(PerViewerSerializationTest, SerializeEqualsJoinedRecords) {
    for (NamedWorld const& nw : worlds()) {
        for (SnapshotSections const m : masks()) {
            for (Owner const owner : ownersFor(nw.world)) {
                EXPECT_EQ(joinSnapshotRecords(snapshotRecords(nw.world, m | k_pv, nullptr, owner)),
                          serializeWorldState(nw.world, m | k_pv, nullptr, owner));
            }
        }
    }
}

TEST(OwnerAgentRecordTest, ReplacesTheOwnersPublicRecord) {
    for (NamedWorld const& nw : {NamedWorld{"several", severalAgents()}, {"rope", withRope()}}) {
        for (SnapshotSections const m : {SnapshotSections::k_full, k_with_loadouts}) {
            SnapshotRecords const pub = snapshotRecords(nw.world, m | k_pv);
            for (PlayerState const& a : nw.world.agents) {
                std::uint64_t const id = a.spawn.agent_id;
                std::optional<SnapshotRecord> const rec = ownerAgentRecord(nw.world, m, id);
                ASSERT_TRUE(rec.has_value());
                EXPECT_EQ(rec->key, id);
                SnapshotRecords want = pub;
                for (SnapshotRecord& r : want.sections[0]) {
                    if (r.key == id) r = *rec;
                }
                EXPECT_EQ(snapshotRecords(nw.world, m | k_pv, nullptr, id), want)
                    << nw.name << " agent " << id << " mask " << static_cast<int>(m);
            }
        }
    }
}

TEST(OwnerAgentRecordTest, NulloptForAnUnknownId) {
    EXPECT_FALSE(ownerAgentRecord(severalAgents(), SnapshotSections::k_full, k_nobody).has_value());
    EXPECT_FALSE(ownerAgentRecord(worldOf({}), k_with_loadouts, 1).has_value());
}

TEST(PerViewerSerializationTest, OwnerOutIsEmptyWithoutPerViewerAndNullIsAccepted) {
    WorldState const s = severalAgents();
    Owner got = 12345;
    (void)deserializeWorldState(serializeWorldState(s, SnapshotSections::k_full, nullptr, 2),
                                nullptr, nullptr, &got);
    EXPECT_EQ(got, std::nullopt);
    got = 12345;
    (void)deserializeWorldState(serializeWorldState(s, SnapshotSections::k_full | k_pv), nullptr,
                                nullptr, &got);
    EXPECT_EQ(got, std::nullopt);
    WorldState const decoded =
        deserializeWorldState(serializeWorldState(s, SnapshotSections::k_full | k_pv, nullptr, 2));
    EXPECT_EQ(serializeWorldState(decoded, SnapshotSections::k_full),
              serializeWorldState(viewedBy(s, 2), SnapshotSections::k_full));
}

TEST(PerViewerSerializationTest, AFormByteOfTwoThrows) {
    SnapshotRecords r =
        snapshotRecords(severalAgents(), SnapshotSections::k_full | k_pv, nullptr, 1);
    r.sections[0][1].bytes[0] = std::byte{2};
    EXPECT_THROW((void)deserializeWorldState(joinSnapshotRecords(r)), std::runtime_error);
}

TEST(PerViewerSerializationTest, TwoOwnerRecordsThrow) {
    SnapshotRecords r =
        snapshotRecords(severalAgents(), SnapshotSections::k_full | k_pv, nullptr, 1);
    // Agent 3 as a well-formed owner record, so only the second form-1 record is wrong.
    SnapshotRecord& b = r.sections[0][2];
    ASSERT_EQ(b.key, 3U);
    b = *ownerAgentRecord(severalAgents(), SnapshotSections::k_full, 3);
    EXPECT_THROW((void)deserializeWorldState(joinSnapshotRecords(r)), std::runtime_error);
}

TEST(PerViewerSerializationTest, APatchedSecondFormByteThrows) {
    SnapshotRecords r =
        snapshotRecords(severalAgents(), SnapshotSections::k_full | k_pv, nullptr, 1);
    r.sections[0][1].bytes[0] = std::byte{1};
    EXPECT_THROW((void)deserializeWorldState(joinSnapshotRecords(r)), std::runtime_error);
}

TEST(PerViewerSerializationTest, ACutShortPublicRecordThrows) {
    SnapshotRecords r = snapshotRecords(severalAgents(), k_lean | k_pv, nullptr, 1);
    r.sections[0].back().bytes.pop_back();
    EXPECT_THROW((void)deserializeWorldState(joinSnapshotRecords(r)), std::runtime_error);
}

TEST(PerViewerSerializationTest, DeltaOfThePublicViewIsTheDeltaOfTheViewedWorld) {
    WorldState const w0 = severalAgents();
    WorldState w1 = severalAgents();
    for (PlayerState& a : w1.agents) {
        a.live.body.position.x += 300 * mm;
        a.live.body.prev_position.x += 280 * mm;
        a.live.body.jet_drain_millis += 1;
    }
    SnapshotRecords const r0 = snapshotRecords(w0, k_lean | k_pv, nullptr, 2);
    SnapshotRecords const r1 = snapshotRecords(w1, k_lean | k_pv, nullptr, 2);
    SnapshotRecords const rebuilt = decodeRecordDelta(r0, encodeRecordDelta(r0, r1));
    Owner owner;
    WorldState const got =
        deserializeWorldState(joinSnapshotRecords(rebuilt), nullptr, nullptr, &owner);
    EXPECT_EQ(owner, Owner{2});
    EXPECT_EQ(serializeWorldState(got, k_lean), serializeWorldState(viewedBy(w1, 2), k_lean));
}

// Every agent moves, jets and aims at a point that moves with it: the public records leave the
// changing owner-only fields out, so their delta is strictly smaller.
TEST(PerViewerSerializationTest, PublicRecordsOfAMovingCrowdDeltaSmaller) {
    constexpr std::size_t k_agents = 32;
    GameMap const map = makeFlatMap();
    WorldState w;
    for (std::size_t i = 0; i < k_agents; ++i) {
        w.agents.push_back(makeAgent(static_cast<double>(i) * 1500.0,
                                     3000.0 + static_cast<double>(i % 4) * 500.0, i + 1));
    }
    WorldState const before = w;
    for (int t = 1; t <= 5; ++t) {
        WorldInput in;
        for (PlayerState const& a : w.agents) {
            PlayerInputState pi = botInput(t);
            pi.controls.jet_held = true;
            pi.controls.aim_target =
                Vec3Point<ExactLength>{a.live.body.position.x + 5000 * mm, a.live.body.position.y,
                                       a.live.body.position.z + 1000 * mm};
            in.agent_inputs.push_back(pi);
        }
        w = stepWorld(w, in, map);
    }
    ASSERT_EQ(w.agents.size(), k_agents);
    std::size_t const plain =
        encodeRecordDelta(snapshotRecords(before, k_lean), snapshotRecords(w, k_lean)).size();
    std::size_t const pub =
        encodeRecordDelta(snapshotRecords(before, k_lean | k_pv), snapshotRecords(w, k_lean | k_pv))
            .size();
    EXPECT_LT(pub, plain);
}

}  // namespace
}  // namespace unbound
