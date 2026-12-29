/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// SharedSnapshot and SnapshotGroups: every viewer's parts equal the ones encoded for that viewer
// alone (record_delta_oracle), and shared entries are encoded once.
#include "src/unbound/sync/snapshot_groups.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/record_delta.hpp"
#include "src/unbound/sync/record_delta_oracle.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/testing/sent_world.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using Parts = std::vector<std::vector<std::byte>>;
using Viewer = std::optional<std::uint64_t>;
using Ids = std::vector<std::uint64_t>;

constexpr AgentEntryCoding k_coding = AgentEntryCoding::k_fields;
/// About what a part has on the wire; a few entries; less than any entry.
constexpr std::size_t k_limits[] = {1164, 220, 1};
constexpr std::uint64_t k_nobody = 999;

// Agents of the scene: gone and new are relative to the base and the target.
constexpr std::uint64_t k_gone_agent = 5;
constexpr std::uint64_t k_new_agent = 9;

std::vector<SnapshotRecord> const& section(SnapshotRecords const& r, RecordSection s) {
    return r.sections[static_cast<std::size_t>(s)];
}

std::set<std::uint64_t> keys(SharedSnapshot const& s, RecordSection of) {
    std::set<std::uint64_t> out;
    for (SnapshotRecord const& r : section(s.records, of)) out.insert(r.key);
    return out;
}

/// A round no agent minted.
ProjectileState ball(std::uint32_t n) {
    ProjectileState p;
    p.spawn.owner = 99;
    p.spawn.id = k_deployable_projectile_id_flag | n;
    p.live.position = Vec3Point<ExactLength>{n * 400 * mm, 0 * mm, 50'000 * mm};
    p.live.prev_position = p.live.position;
    p.spawn.origin = p.live.position;
    return p;
}

DeployableState box(std::uint64_t id) {
    DeployableState d;
    d.spawn.id = id;
    d.spawn.half_extents = Vec3<ExactLength>{500 * mm, 500 * mm, 500 * mm};
    d.live.center = Vec3Point<ExactLength>{(100'000 + static_cast<std::int64_t>(id) * 5'000) * mm,
                                           0 * mm, 500 * mm};
    return d;
}

Explosion blast(TickPoint at, std::int64_t x_mm) {
    Explosion e;
    e.position = Vec3Point<ExactLength>{x_mm * mm, 0 * mm, 100 * mm};
    e.source_weapon = weapon::WeaponType::k_boom_blaster;
    e.spawn_timestamp = at;
    return e;
}

/// Every agent moves; odd ids fly the firing pattern.
WorldState step(WorldState const& w, GameMap const& map, int t) {
    WorldInput in;
    for (PlayerState const& a : w.agents) {
        in.agent_inputs.push_back(a.spawn.agent_id % 2 == 1 ? egoInput(t) : botInput(t));
    }
    return stepWorld(w, in, map);
}

/// One stepped match at three ticks: an older snapshot, a delta base and the target.
/// Agents 1..4 are in all three; k_gone_agent left and k_new_agent came before the target. Owner
/// records: agents 2 and 3 in every snapshot, 1 and k_gone_agent only before the target, 4 and
/// k_new_agent only in the target.
struct Scene {
    WorldState target_world;
    SharedSnapshot older;
    SharedSnapshot base;
    SharedSnapshot target;
};

Scene makeScene() {
    GameMap const map = makeFlatMap();
    WorldState w;
    for (std::uint64_t id = 1; id <= k_gone_agent; ++id) {
        w.agents.push_back(makeAgent(static_cast<double>(id) * 3000.0, 3000.0, id));
    }
    w.projectiles = {ball(1), ball(2)};
    w.deployables = {box(1), box(2)};
    w.next_deployable_id = 4;
    FlagState flag;
    flag.spawn.stand = Vec3Point<ExactLength>{200'000 * mm, 0 * mm, 0 * mm};
    flag.live.position = flag.spawn.stand;
    w.flags = {flag};
    RubberPatch patch;
    patch.center = Vec3Point<ExactLength>{150'000 * mm, 0 * mm, 0 * mm};
    patch.source_weapon = weapon::WeaponType::k_grenade_impact_rubber;
    w.rubber_patches = {patch};

    Ids const before{1, 2, 3, k_gone_agent};
    Ids const after{2, 3, 4, k_new_agent};
    Scene s;
    for (int t = 1; t <= 25; ++t) {
        w = step(w, map, t);
        if (t == 10) {
            w.explosions = {blast(w.tick, 60'000)};
            s.older = makeSharedSnapshot(w, before);
        }
        if (t == 20) {
            w.explosions = {blast(w.tick, 70'000)};
            s.base = makeSharedSnapshot(w, before);
            std::erase_if(w.agents,
                          [](PlayerState const& a) { return a.spawn.agent_id == k_gone_agent; });
            w.agents.insert(w.agents.begin(), makeAgent(30'000.0, 3000.0, k_new_agent));
            std::erase_if(w.projectiles,
                          [](ProjectileState const& p) { return p.spawn.id == ball(1).spawn.id; });
            w.projectiles.push_back(ball(3));
            w.deployables.erase(w.deployables.begin());
            w.deployables.push_back(box(3));
        }
    }
    w.explosions = {blast(tickFromNanos(s.base.tick_ns), 70'000), blast(w.tick, 80'000)};
    s.target_world = w;
    s.target = makeSharedSnapshot(w, after);
    return s;
}

Scene const& scene() {
    static Scene const k_scene = makeScene();
    return k_scene;
}

/// How many own rounds `viewer` has in `snapshot`.
std::size_t ownRounds(SharedSnapshot const& snapshot, std::uint64_t viewer) {
    auto const it = std::ranges::find(snapshot.own_rounds, viewer, &ViewerRounds::viewer);
    return it == snapshot.own_rounds.end() ? 0 : it->records.size();
}

/// The records the parts for `viewer` are against, as the contract of SnapshotGroups::parts says.
SnapshotRecords baseRecords(std::optional<SnapshotDeltaBase> const& base) {
    if (!base) return {};
    return viewerRecords(base->snapshot, base->viewer);
}

/// The oracle's parts; nullopt where it finds more than k_max_delta_parts.
std::optional<Parts> oracleParts(SharedSnapshot const& target, Viewer viewer,
                                 std::optional<SnapshotDeltaBase> const& base, std::size_t limit) {
    try {
        return encodeRecordDeltaParts(baseRecords(base), viewerRecords(target, viewer), k_coding,
                                      limit);
    } catch (std::length_error const&) {
        return std::nullopt;
    }
}

/// One call of SnapshotGroups::parts.
struct Request {
    Viewer viewer;
    std::optional<SnapshotDeltaBase> base;
    std::size_t limit = 0;
};

std::string describe(Request const& r) {
    auto id = [](Viewer v) { return v ? std::to_string(*v) : std::string("none"); };
    std::string out = "viewer " + id(r.viewer) + " limit " + std::to_string(r.limit);
    if (!r.base) return out + " no base";
    return out + " base viewer " + id(r.base->viewer);
}

/// Every combination of viewer, base viewer and limit.
/// Viewers: none, every agent of either snapshot, an id in neither.
std::vector<Request> everyRequest(Scene const& s) {
    std::vector<Viewer> const viewers{std::nullopt, 1,           2,       3, 4,
                                      k_gone_agent, k_new_agent, k_nobody};
    std::vector<std::optional<SnapshotDeltaBase>> bases{std::nullopt};
    for (Viewer const base_viewer : viewers) {
        bases.emplace_back(SnapshotDeltaBase{s.base, base_viewer});
    }
    std::vector<Request> out;
    for (Viewer const viewer : viewers) {
        for (std::optional<SnapshotDeltaBase> const& base : bases) {
            for (std::size_t limit : k_limits) out.push_back(Request{viewer, base, limit});
        }
    }
    return out;
}

TEST(SnapshotGroupsTest, TheSceneCoversEveryKindOfEntry) {
    Scene const& s = scene();
    for (RecordSection of :
         {RecordSection::k_agents, RecordSection::k_projectiles, RecordSection::k_deployables}) {
        SCOPED_TRACE(static_cast<int>(of));
        std::set<std::uint64_t> const base = keys(s.base, of);
        std::set<std::uint64_t> const target = keys(s.target, of);
        std::vector<std::uint64_t> kept;
        std::ranges::set_intersection(base, target, std::back_inserter(kept));
        EXPECT_GE(kept.size(), 1U);
        EXPECT_GT(base.size(), kept.size()) << "none is gone";
        EXPECT_GT(target.size(), kept.size()) << "none is new";
    }
    for (SharedSnapshot const* snapshot : {&s.older, &s.base, &s.target}) {
        for (std::size_t of = 0; of < k_record_section_count; ++of) {
            bool const explosions = of == static_cast<std::size_t>(RecordSection::k_explosions);
            EXPECT_EQ(snapshot->records.sections[of].empty(), explosions) << of;
        }
    }
}

// --- makeSharedSnapshot ---

TEST(MakeSharedSnapshotTest, HoldsThePublicRecordsAndTheOwnerRecords) {
    WorldState const& w = scene().target_world;
    Ids const viewers{4, k_nobody, 2};
    SharedSnapshot const shared = makeSharedSnapshot(w, viewers);
    EXPECT_EQ(shared.tick_ns, toNanos(w.tick));
    EXPECT_EQ(shared.records, snapshotRecords(sentWorld(w, {}), k_joined_snapshot_sections));
    EXPECT_TRUE(shared.records.tail.empty());
    ASSERT_EQ(shared.owners.size(), 2U) << "an id that is not in the world has no record";
    for (std::uint64_t id : {2, 4}) {
        EXPECT_EQ(
            std::ranges::count(shared.owners, *ownerAgentRecord(w, k_joined_snapshot_sections, id)),
            1);
    }
    EXPECT_TRUE(makeSharedSnapshot(w, {}).owners.empty());
}

TEST(MakeSharedSnapshotTest, AViewersRecordsAreItsPerViewerSnapshot) {
    WorldState const& w = scene().target_world;
    Ids const viewers{4, k_nobody, 2};
    SharedSnapshot const shared = makeSharedSnapshot(w, viewers);
    for (Viewer const v : {Viewer{}, Viewer{2}, Viewer{4}, Viewer{k_nobody}}) {
        EXPECT_EQ(viewerRecords(shared, v),
                  snapshotRecords(sentWorld(w, v), k_joined_snapshot_sections, nullptr, v));
    }
    // An agent whose id was not listed is seen by itself as by anybody.
    EXPECT_EQ(viewerRecords(shared, 3),
              snapshotRecords(sentWorld(w, {}), k_joined_snapshot_sections));
}

// --- parts ---

TEST(SnapshotGroupsTest, EveryViewersPartsAreTheOnesEncodedForItAlone) {
    Scene const& s = scene();
    SnapshotGroups groups(s.target);
    for (Request const& r : everyRequest(s)) {
        EXPECT_TRUE(groups.parts(r.viewer, r.base, r.limit) ==
                    oracleParts(s.target, r.viewer, r.base, r.limit))
            << describe(r);
    }
}

TEST(SnapshotGroupsTest, EachPartDecodesAloneAndTheyJoinToTheViewersRecords) {
    Scene const& s = scene();
    SnapshotGroups groups(s.target);
    for (Request const& r : everyRequest(s)) {
        SCOPED_TRACE(describe(r));
        SnapshotRecords const base = baseRecords(r.base);
        std::optional<Parts> const parts = groups.parts(r.viewer, r.base, r.limit);
        ASSERT_TRUE(parts.has_value());
        std::vector<SnapshotRecords> decoded;
        for (std::vector<std::byte> const& part : *parts) {
            decoded.push_back(decodeRecordDelta(base, part, k_coding));
            EXPECT_TRUE(encodeRecordDelta(base, decoded.back(), k_coding) == part);
        }
        EXPECT_TRUE(joinRecordParts(decoded) == viewerRecords(s.target, r.viewer));
    }
}

TEST(SnapshotGroupsTest, TheOrderOfTheOwnerRecordsDoesNotMatter) {
    Scene const& s = scene();
    SharedSnapshot target = s.target;
    SharedSnapshot base = s.base;
    ASSERT_GE(target.owners.size(), 2U);
    ASSERT_GE(base.owners.size(), 2U);
    std::ranges::reverse(target.owners);
    std::ranges::reverse(base.owners);
    SnapshotGroups groups(s.target);
    SnapshotGroups reversed(target);
    for (Request const& r : everyRequest(s)) {
        std::optional<SnapshotDeltaBase> reversed_base;
        if (r.base) {
            reversed_base.emplace(SnapshotDeltaBase{base, r.base->viewer});
        }
        EXPECT_TRUE(reversed.parts(r.viewer, reversed_base, r.limit) ==
                    groups.parts(r.viewer, r.base, r.limit))
            << describe(r);
    }
}

TEST(SnapshotGroupsTest, TheTargetItselfMayBeTheBase) {
    Scene const& s = scene();
    SnapshotGroups groups(s.target);
    for (Viewer const base_viewer : {Viewer{}, Viewer{2}, Viewer{3}}) {
        for (std::size_t limit : k_limits) {
            Request const r{2, SnapshotDeltaBase{s.target, base_viewer}, limit};
            EXPECT_TRUE(groups.parts(r.viewer, r.base, r.limit) ==
                        oracleParts(s.target, r.viewer, r.base, r.limit))
                << describe(r);
        }
    }
}

TEST(SnapshotGroupsTest, EveryLimitCutsWhereTheViewersOwnEntrySizesSay) {
    Scene const& s = scene();
    SnapshotGroups groups(s.target);
    std::vector<std::optional<SnapshotDeltaBase>> const bases{
        std::nullopt, SnapshotDeltaBase{s.base, std::nullopt}};
    for (std::optional<SnapshotDeltaBase> const& base : bases) {
        SnapshotRecords const from = baseRecords(base);
        std::size_t const whole =
            encodeRecordDelta(from, viewerRecords(s.target, 2), k_coding).size();
        ASSERT_GT(whole, encodeRecordDelta(from, viewerRecords(s.target, {}), k_coding).size())
            << "setup: the own entry is longer than the public one";
        std::set<std::size_t> part_counts;
        bool differs_from_public = false;
        for (std::size_t limit = whole / 4; limit <= whole + 1; ++limit) {
            std::optional<Parts> const got = groups.parts(2, base, limit);
            ASSERT_TRUE(got.has_value());
            EXPECT_TRUE(got == oracleParts(s.target, 2, base, limit)) << "limit " << limit;
            part_counts.insert(got->size());
            differs_from_public |= got->size() != groups.parts({}, base, limit)->size();
        }
        EXPECT_GE(part_counts.size(), 3U) << "setup: the sweep crossed no cuts";
        EXPECT_TRUE(differs_from_public) << "setup: the own entry's size moved no cut";
    }
}

TEST(SnapshotGroupsTest, TheBytesDoNotDependOnTheOrderOfTheCalls) {
    Scene const& s = scene();
    std::vector<Request> const requests = everyRequest(s);
    SnapshotGroups forward(s.target);
    SnapshotGroups backward(s.target);
    std::vector<std::optional<Parts>> first;
    for (Request const& r : requests) {
        first.push_back(forward.parts(r.viewer, r.base, r.limit));
    }
    for (std::size_t i = requests.size(); i-- > 0;) {
        Request const& r = requests[i];
        EXPECT_TRUE(backward.parts(r.viewer, r.base, r.limit) == first[i]) << describe(r);
    }
}

TEST(SnapshotGroupsTest, TooManyPartsIsNulloptAndLaterCallsAreUnaffected) {
    Scene const& s = scene();
    WorldState crowded = s.target_world;
    for (std::uint32_t n = 100; n < 100 + k_max_delta_parts; ++n) {
        crowded.projectiles.push_back(ball(n));
    }
    SharedSnapshot const target = makeSharedSnapshot(crowded, Ids{2, 3});
    SnapshotGroups groups(target);
    SnapshotDeltaBase const base{s.base, 2};
    ASSERT_FALSE(oracleParts(target, 2, base, 1).has_value());
    EXPECT_FALSE(groups.parts(2, base, 1).has_value());
    std::optional<Parts> const roomy = groups.parts(2, base, k_limits[0]);
    ASSERT_TRUE(roomy.has_value());
    EXPECT_EQ(roomy, oracleParts(target, 2, base, k_limits[0]));
}

TEST(SnapshotGroupsTest, ExactlyTheMostPartsStillComeOut) {
    // At limit 1 every entry that can move has a part of its own, after part 0.
    WorldState w;
    w.agents = {makeAgent(0.0, 3000.0, 1)};
    for (std::uint32_t n = 0; n < k_max_delta_parts - 2; ++n) w.projectiles.push_back(ball(n));
    SharedSnapshot const fits = makeSharedSnapshot(w, Ids{1});
    std::optional<Parts> const parts = SnapshotGroups(fits).parts(1, std::nullopt, 1);
    ASSERT_TRUE(parts.has_value());
    EXPECT_EQ(parts->size(), k_max_delta_parts);
    w.projectiles.push_back(ball(1000));
    SharedSnapshot const over = makeSharedSnapshot(w, Ids{1});
    EXPECT_FALSE(SnapshotGroups(over).parts(1, std::nullopt, 1).has_value());
}

// --- entriesEncoded ---

/// What one parts() call adds to entriesEncoded().
class EncodedCount {
   public:
    explicit EncodedCount(SharedSnapshot const& target) : m_groups(target) {}

    std::size_t of(Viewer viewer, std::optional<SnapshotDeltaBase> const& base,
                   std::size_t limit = k_limits[0]) {
        std::size_t const before = m_groups.entriesEncoded();
        EXPECT_TRUE(m_groups.parts(viewer, base, limit).has_value());
        return m_groups.entriesEncoded() - before;
    }
    [[nodiscard]] std::size_t total() const { return m_groups.entriesEncoded(); }

   private:
    SnapshotGroups m_groups;
};

/// The entries of the target's shared records.
std::size_t sharedEntries(SharedSnapshot const& target) {
    std::size_t entries = 0;
    for (std::vector<SnapshotRecord> const& of : target.records.sections) entries += of.size();
    return entries;
}

TEST(SnapshotGroupsCountTest, SharedEntriesAreEncodedOncePerBaseSnapshot) {
    Scene const& s = scene();
    EncodedCount count(s.target);
    EXPECT_EQ(count.total(), 0U);
    std::size_t const shared = sharedEntries(s.target);
    EXPECT_EQ(count.of({}, std::nullopt), shared);
    EXPECT_EQ(count.of({}, std::nullopt), 0U);
    EXPECT_EQ(count.of({}, SnapshotDeltaBase{s.base, {}}), shared);
    EXPECT_EQ(count.of({}, SnapshotDeltaBase{s.base, {}}, 1), 0U) << "the limit";
    EXPECT_EQ(count.of({}, SnapshotDeltaBase{s.older, {}}), shared);
    EXPECT_EQ(count.total(), 3 * shared);
}

TEST(SnapshotGroupsCountTest, AViewerCostsItsOwnEntriesAtEveryCall) {
    Scene const& s = scene();
    EncodedCount count(s.target);
    auto based = [&](Viewer base_viewer) { return SnapshotDeltaBase{s.base, base_viewer}; };
    auto own = [&](std::uint64_t viewer) { return ownRounds(s.target, viewer); };
    (void)count.of({}, std::nullopt);
    (void)count.of({}, based({}));
    EXPECT_EQ(count.of(2, std::nullopt), own(2) + 1U);
    EXPECT_EQ(count.of(k_nobody, std::nullopt), own(k_nobody) + 0U);
    EXPECT_EQ(count.of(1, std::nullopt), own(1) + 0U) << "no owner record in the target";

    EXPECT_EQ(count.of(2, based(2)), own(2) + 1U) << "the same viewer counts once";
    EXPECT_EQ(count.of(2, based(2)), own(2) + 1U) << "a viewer's own entry is not shared";
    EXPECT_EQ(count.of(2, based(2), 1), own(2) + 1U);
    EXPECT_EQ(count.of(2, based({})), own(2) + 1U);
    EXPECT_EQ(count.of(2, based(3)), own(2) + 2U);
    EXPECT_EQ(count.of(2, based(1)), own(2) + 2U);
    EXPECT_EQ(count.of({}, based(3)), 1U);
    EXPECT_EQ(count.of(1, based(1)), own(1) + 1U) << "owner record only in the base";
    EXPECT_EQ(count.of(4, based(4)), own(4) + 1U) << "owner record only in the target";
    EXPECT_EQ(count.of(2, based(4)), own(2) + 1U) << "the base has no owner record";
    EXPECT_EQ(count.of(2, based(k_gone_agent)), own(2) + 1U) << "not an agent of the target";
    EXPECT_EQ(count.of(k_new_agent, based({})), own(k_new_agent) + 1U);
}

TEST(SnapshotGroupsCountTest, SixtyFourViewersOnThreeBasesEncodeEachAgentOncePerBaseAndViewer) {
    constexpr std::size_t k_agents = 64;
    constexpr std::size_t k_bases = 3;
    GameMap const map = makeFlatMap();
    WorldState w;
    Ids ids;
    for (std::uint64_t id = 1; id <= k_agents; ++id) {
        w.agents.push_back(makeAgent(static_cast<double>(id) * 1500.0, 3000.0, id));
        ids.push_back(id);
    }
    std::vector<SharedSnapshot> bases;
    for (int t = 1; t <= 20; ++t) {
        w = step(w, map, t);
        if (t % 5 == 0 && bases.size() < k_bases) bases.push_back(makeSharedSnapshot(w, ids));
    }
    ASSERT_EQ(bases.size(), k_bases);
    SharedSnapshot const target = makeSharedSnapshot(w, ids);
    ASSERT_EQ(sharedEntries(target), k_agents);
    EncodedCount count(target);
    std::size_t own_rounds = 0;
    for (std::uint64_t const id : ids) {
        own_rounds += ownRounds(target, id);
        (void)count.of(id, SnapshotDeltaBase{bases[id % k_bases], id});
    }
    EXPECT_EQ(count.total(), k_bases * k_agents + k_agents + own_rounds);
}

// --- own rounds ---

constexpr std::uint64_t k_shooter = 1;   // a body and rounds
constexpr std::uint64_t k_unarmed = 2;   // a body, no round
constexpr std::uint64_t k_bot = 3;       // a body and rounds, but no viewer
constexpr std::uint64_t k_bodiless = 7;  // rounds, no body

constexpr std::uint64_t shotId(std::uint64_t owner, std::uint32_t n) { return (owner << 32) | n; }

/// The `n`-th round `owner` fired.
ProjectileState shot(std::uint64_t owner, std::uint32_t n) {
    ProjectileState p = ball(n);
    p.spawn.owner = owner;
    p.spawn.id = shotId(owner, n);
    return p;
}

/// A round no agent minted that `owner` owns, as a turret's its placer.
ProjectileState turretRound(std::uint64_t owner, std::uint32_t n) {
    ProjectileState p = ball(n);
    p.spawn.owner = owner;
    return p;
}

ProjectileState moved(ProjectileState p) {
    p.live.prev_position = p.live.position;
    p.live.position.z -= 100 * mm;
    return p;
}

/// Two snapshots 50 ms apart. From the base to the target each of k_shooter, k_bodiless and the
/// turrets has a round that is gone, one that moved and one that is new; in the target the rounds
/// of k_shooter stand before, between and after the turret rounds.
struct RoundsScene {
    WorldState base_world;
    WorldState target_world;
    SharedSnapshot base;
    SharedSnapshot target;
};

RoundsScene makeRoundsScene() {
    WorldState w;
    for (std::uint64_t const id : {k_shooter, k_unarmed, k_bot}) {
        w.agents.push_back(makeAgent(static_cast<double>(id) * 3000.0, 0.0, id));
    }
    w.deployables = {box(1)};
    RoundsScene s;
    s.base_world = w;
    s.base_world.tick = tickFromNanos(100'000'000);
    s.base_world.projectiles = {shot(k_shooter, 1),  shot(k_bodiless, 1), ball(1),
                                shot(k_bot, 1),      shot(k_shooter, 2),  ball(2),
                                shot(k_bodiless, 2), shot(k_shooter, 3)};
    s.target_world = w;
    s.target_world.tick = tickFromNanos(150'000'000);
    s.target_world.projectiles = {
        shot(k_bodiless, 4),       moved(shot(k_shooter, 2)), moved(ball(2)),
        moved(shot(k_bot, 1)),     shot(k_shooter, 3),        moved(shot(k_bodiless, 2)),
        turretRound(k_shooter, 3), shot(k_shooter, 4),        shot(k_bodiless, 3)};
    Ids const viewers{k_bodiless, k_nobody, k_shooter, k_unarmed};
    s.base = makeSharedSnapshot(s.base_world, viewers);
    s.target = makeSharedSnapshot(s.target_world, viewers);
    return s;
}

std::vector<Viewer> roundsViewers() {
    return {std::nullopt, k_shooter, k_unarmed, k_bodiless, k_nobody};
}

Ids roundIds(SnapshotRecords const& r) {
    Ids ids;
    for (SnapshotRecord const& p : section(r, RecordSection::k_projectiles)) ids.push_back(p.key);
    return ids;
}

/// The records `parts` stand for on `base`.
SnapshotRecords decoded(Parts const& parts, std::optional<SnapshotDeltaBase> const& base) {
    std::vector<SnapshotRecords> out;
    for (std::vector<std::byte> const& part : parts) {
        out.push_back(decodeRecordDelta(baseRecords(base), part, k_coding));
    }
    return joinRecordParts(out);
}

TEST(OwnRoundsTest, AViewersRecordsAreTheRoundsNoAgentMintedThenItsOwnInWorldOrder) {
    RoundsScene const s = makeRoundsScene();
    for (Viewer const v : roundsViewers()) {
        SCOPED_TRACE(v ? std::to_string(*v) : "none");
        EXPECT_EQ(
            viewerRecords(s.base, v),
            snapshotRecords(sentWorld(s.base_world, v), k_joined_snapshot_sections, nullptr, v));
        EXPECT_EQ(
            viewerRecords(s.target, v),
            snapshotRecords(sentWorld(s.target_world, v), k_joined_snapshot_sections, nullptr, v));
    }
    EXPECT_EQ(roundIds(viewerRecords(s.target, k_shooter)),
              (Ids{ball(2).spawn.id, ball(3).spawn.id, shotId(k_shooter, 2), shotId(k_shooter, 3),
                   shotId(k_shooter, 4)}));
}

TEST(OwnRoundsTest, OnlyAViewerWithRoundsHasAnEntryWithOrWithoutABody) {
    RoundsScene const s = makeRoundsScene();
    std::multiset<std::uint64_t> viewers;
    for (ViewerRounds const& v : s.target.own_rounds) {
        viewers.insert(v.viewer);
        EXPECT_FALSE(v.records.empty()) << v.viewer;
    }
    EXPECT_EQ(viewers, (std::multiset<std::uint64_t>{k_shooter, k_bodiless}));
}

TEST(OwnRoundsTest, ARoundWhoseOwnerIsNoViewerIsInNobodysRecords) {
    RoundsScene const s = makeRoundsScene();
    std::vector<Viewer> viewers = roundsViewers();
    viewers.emplace_back(k_bot);
    for (Viewer const v : viewers) {
        Ids const ids = roundIds(viewerRecords(s.target, v));
        EXPECT_EQ(std::ranges::count(ids, shotId(k_bot, 1)), 0);
    }
}

TEST(OwnRoundsTest, PartsEqualTheOraclesOnEveryBaseAndDecodeToTheViewersRecords) {
    RoundsScene const s = makeRoundsScene();
    std::vector<std::optional<SnapshotDeltaBase>> bases{std::nullopt};
    for (Viewer const base_viewer : roundsViewers()) {
        bases.emplace_back(SnapshotDeltaBase{s.base, base_viewer});
        bases.emplace_back(SnapshotDeltaBase{s.target, base_viewer});
    }
    SnapshotGroups groups(s.target);
    for (Viewer const viewer : roundsViewers()) {
        for (std::size_t b = 0; b < bases.size(); ++b) {
            for (std::size_t const limit : k_limits) {
                SCOPED_TRACE(describe(Request{viewer, bases[b], limit}) + " base " +
                             std::to_string(b));
                std::optional<Parts> const got = groups.parts(viewer, bases[b], limit);
                ASSERT_TRUE(got.has_value());
                EXPECT_TRUE(got == oracleParts(s.target, viewer, bases[b], limit));
                EXPECT_TRUE(decoded(*got, bases[b]) == viewerRecords(s.target, viewer));
            }
        }
    }
}

TEST(OwnRoundsTest, TwoViewersNeverGetEachOthersRoundsInEitherOrderOfAsking) {
    RoundsScene const s = makeRoundsScene();
    Ids const turrets{ball(2).spawn.id, ball(3).spawn.id};
    std::map<std::uint64_t, Ids> want{{k_shooter, turrets}, {k_bodiless, turrets}};
    for (std::uint32_t const n : {2U, 3U, 4U}) want[k_shooter].push_back(shotId(k_shooter, n));
    for (std::uint32_t const n : {4U, 2U, 3U}) want[k_bodiless].push_back(shotId(k_bodiless, n));
    for (Ids const& order : {Ids{k_shooter, k_bodiless}, Ids{k_bodiless, k_shooter}}) {
        SnapshotGroups groups(s.target);
        for (std::uint64_t const viewer : order) {
            SnapshotDeltaBase const base{s.base, viewer};
            std::optional<Parts> const got = groups.parts(viewer, base, k_limits[0]);
            ASSERT_TRUE(got.has_value());
            EXPECT_EQ(roundIds(decoded(*got, base)), want[viewer]) << viewer;
        }
    }
}

TEST(OwnRoundsTest, TheOrderOfTheEntriesDoesNotMatter) {
    RoundsScene const s = makeRoundsScene();
    SharedSnapshot base = s.base;
    SharedSnapshot target = s.target;
    std::ranges::reverse(base.own_rounds);
    std::ranges::reverse(target.own_rounds);
    SnapshotGroups groups(s.target);
    SnapshotGroups reversed(target);
    for (Viewer const v : roundsViewers()) {
        EXPECT_TRUE(reversed.parts(v, SnapshotDeltaBase{base, v}, k_limits[0]) ==
                    groups.parts(v, SnapshotDeltaBase{s.base, v}, k_limits[0]));
    }
}

TEST(OwnRoundsTest, OwnRoundsCountAtEveryCallAndTurretRoundsOncePerBaseSnapshot) {
    RoundsScene const s = makeRoundsScene();
    // Three agents, two turret rounds, a box.
    std::size_t const shared = sharedEntries(s.target);
    ASSERT_EQ(shared, 6U);
    EncodedCount count(s.target);
    SnapshotDeltaBase const shooter_base{s.base, k_shooter};
    SnapshotDeltaBase const bodiless_base{s.base, k_bodiless};
    EXPECT_EQ(count.of(k_shooter, shooter_base), shared + 3U + 1U) << "with its owner record";
    EXPECT_EQ(count.of(k_shooter, shooter_base), 3U + 1U);
    EXPECT_EQ(count.of(k_shooter, shooter_base, 1), 3U + 1U) << "the limit";
    EXPECT_EQ(count.of(k_shooter, bodiless_base), 3U + 1U) << "another base viewer";
    EXPECT_EQ(count.of(k_bodiless, bodiless_base), 3U) << "no owner record";
    EXPECT_EQ(count.of({}, SnapshotDeltaBase{s.base, {}}), 0U);
    EXPECT_EQ(count.of(k_bodiless, std::nullopt), shared + 3U) << "no base is one more base";
}

}  // namespace
}  // namespace unbound
