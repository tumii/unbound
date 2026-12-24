/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// SharedSnapshot and SnapshotGroups: every viewer's parts equal the ones encoded for that viewer
// alone (record_delta_oracle), and shared entries are encoded once.
#include "src/unbound/sync/snapshot_groups.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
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
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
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

constexpr SnapshotSections k_full_sections = SnapshotSections::k_full | k_network_sections;
constexpr SnapshotSections k_lean_sections = SnapshotSections::k_deployables | k_network_sections;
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
    for (SnapshotRecord const& r : section(s.full, of)) out.insert(r.key);
    return out;
}

ProjectileState ball(std::uint32_t n) {
    ProjectileState p;
    p.spawn.owner = 99;
    p.spawn.id = (std::uint64_t{99} << 32) | n;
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

/// One stepped match at three ticks: a rounds base, a delta base and the target.
/// Agents 1..4 are in all three; k_gone_agent left and k_new_agent came before the target. Owner
/// records: agents 2 and 3 in every snapshot, 1 and k_gone_agent only before the target, 4 and
/// k_new_agent only in the target.
struct Scene {
    WorldState target_world;
    SharedSnapshot rounds;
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
            s.rounds = makeSharedSnapshot(w, before);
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

/// The records the parts for `viewer` are against, as the contract of SnapshotGroups::parts says.
SnapshotRecords baseRecords(bool full, std::optional<SnapshotDeltaBase> const& base) {
    if (!base) return {};
    SnapshotRecords out = viewerRecords(base->snapshot, base->full, base->viewer);
    if (full && base->rounds != nullptr) {
        for (RecordSection s : {RecordSection::k_projectiles, RecordSection::k_explosions}) {
            out.sections[static_cast<std::size_t>(s)] = section(base->rounds->full, s);
        }
    }
    return out;
}

/// The oracle's parts; nullopt where it finds more than k_max_delta_parts.
std::optional<Parts> oracleParts(SharedSnapshot const& target, bool full, Viewer viewer,
                                 std::optional<SnapshotDeltaBase> const& base, std::size_t limit) {
    try {
        return encodeRecordDeltaParts(baseRecords(full, base), viewerRecords(target, full, viewer),
                                      k_coding, limit);
    } catch (std::length_error const&) {
        return std::nullopt;
    }
}

/// One call of SnapshotGroups::parts.
struct Request {
    bool full = false;
    Viewer viewer;
    std::optional<SnapshotDeltaBase> base;
    std::size_t limit = 0;
};

std::string describe(Request const& r) {
    auto id = [](Viewer v) { return v ? std::to_string(*v) : std::string("none"); };
    std::string out = r.full ? "full" : "lean";
    out += " viewer " + id(r.viewer) + " limit " + std::to_string(r.limit);
    if (!r.base) return out + " no base";
    return out + (r.base->full ? " base full" : " base lean") + " base viewer " +
           id(r.base->viewer) + (r.base->rounds != nullptr ? " rounds" : "");
}

/// Every combination of target kind, viewer, base kind, base viewer, rounds base and limit.
/// Viewers: none, every agent of either snapshot, an id in neither.
std::vector<Request> everyRequest(Scene const& s) {
    std::vector<Viewer> const viewers{std::nullopt, 1,           2,       3, 4,
                                      k_gone_agent, k_new_agent, k_nobody};
    std::vector<std::optional<SnapshotDeltaBase>> bases{std::nullopt};
    for (Viewer const base_viewer : viewers) {
        for (bool base_full : {false, true}) {
            for (SharedSnapshot const* rounds :
                 {static_cast<SharedSnapshot const*>(nullptr), &s.rounds}) {
                bases.emplace_back(SnapshotDeltaBase{s.base, base_full, base_viewer, rounds});
            }
        }
    }
    std::vector<Request> out;
    for (bool full : {false, true}) {
        for (Viewer const viewer : viewers) {
            for (std::optional<SnapshotDeltaBase> const& base : bases) {
                for (std::size_t limit : k_limits)
                    out.push_back(Request{full, viewer, base, limit});
            }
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
    for (SharedSnapshot const* snapshot : {&s.rounds, &s.base, &s.target}) {
        for (std::size_t of = 0; of < k_record_section_count; ++of) {
            EXPECT_FALSE(snapshot->full.sections[of].empty()) << of;
        }
    }
    EXPECT_NE(keys(s.rounds, RecordSection::k_explosions),
              keys(s.base, RecordSection::k_explosions));
}

// --- makeSharedSnapshot ---

TEST(MakeSharedSnapshotTest, HoldsThePublicRecordsTheLeanHeadAndTheOwnerRecords) {
    WorldState const& w = scene().target_world;
    Ids const viewers{4, k_nobody, 2};
    SharedSnapshot const shared = makeSharedSnapshot(w, viewers);
    EXPECT_EQ(shared.tick_ns, toNanos(w.tick));
    EXPECT_EQ(shared.full, snapshotRecords(w, k_full_sections));
    EXPECT_TRUE(shared.full.tail.empty());
    EXPECT_EQ(shared.lean_head, snapshotRecords(w, k_lean_sections).head);
    ASSERT_EQ(shared.owners.size(), 2U) << "an id that is not in the world has no record";
    for (std::uint64_t id : {2, 4}) {
        EXPECT_EQ(std::ranges::count(shared.owners, *ownerAgentRecord(w, k_full_sections, id)), 1);
    }
    EXPECT_TRUE(makeSharedSnapshot(w, {}).owners.empty());
}

TEST(MakeSharedSnapshotTest, AViewersRecordsAreItsPerViewerSnapshot) {
    WorldState const& w = scene().target_world;
    Ids const viewers{4, k_nobody, 2};
    SharedSnapshot const shared = makeSharedSnapshot(w, viewers);
    for (Viewer const v : {Viewer{}, Viewer{2}, Viewer{4}, Viewer{k_nobody}}) {
        EXPECT_EQ(viewerRecords(shared, true, v), snapshotRecords(w, k_full_sections, nullptr, v));
        EXPECT_EQ(viewerRecords(shared, false, v), snapshotRecords(w, k_lean_sections, nullptr, v));
    }
    // An agent whose id was not listed is seen by itself as by anybody.
    EXPECT_EQ(viewerRecords(shared, true, 3), snapshotRecords(w, k_full_sections));
}

// --- parts ---

TEST(SnapshotGroupsTest, EveryViewersPartsAreTheOnesEncodedForItAlone) {
    Scene const& s = scene();
    SnapshotGroups groups(s.target);
    for (Request const& r : everyRequest(s)) {
        EXPECT_TRUE(groups.parts(r.full, r.viewer, r.base, r.limit) ==
                    oracleParts(s.target, r.full, r.viewer, r.base, r.limit))
            << describe(r);
    }
}

TEST(SnapshotGroupsTest, EachPartDecodesAloneAndTheyJoinToTheViewersRecords) {
    Scene const& s = scene();
    SnapshotGroups groups(s.target);
    for (Request const& r : everyRequest(s)) {
        SCOPED_TRACE(describe(r));
        SnapshotRecords const base = baseRecords(r.full, r.base);
        std::optional<Parts> const parts = groups.parts(r.full, r.viewer, r.base, r.limit);
        ASSERT_TRUE(parts.has_value());
        std::vector<SnapshotRecords> decoded;
        for (std::vector<std::byte> const& part : *parts) {
            decoded.push_back(decodeRecordDelta(base, part, k_coding));
            EXPECT_TRUE(encodeRecordDelta(base, decoded.back(), k_coding) == part);
        }
        EXPECT_TRUE(joinRecordParts(decoded) == viewerRecords(s.target, r.full, r.viewer));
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
            reversed_base.emplace(
                SnapshotDeltaBase{base, r.base->full, r.base->viewer, r.base->rounds});
        }
        EXPECT_TRUE(reversed.parts(r.full, r.viewer, reversed_base, r.limit) ==
                    groups.parts(r.full, r.viewer, r.base, r.limit))
            << describe(r);
    }
}

TEST(SnapshotGroupsTest, ALeanTargetIgnoresTheRoundsBase) {
    Scene const& s = scene();
    SnapshotGroups groups(s.target);
    for (bool base_full : {false, true}) {
        SnapshotDeltaBase const plain{s.base, base_full, 2, nullptr};
        SnapshotDeltaBase const rounds{s.base, base_full, 2, &s.rounds};
        EXPECT_EQ(groups.parts(false, 2, plain, k_limits[0]),
                  groups.parts(false, 2, rounds, k_limits[0]));
        EXPECT_NE(groups.parts(true, 2, plain, k_limits[0]),
                  groups.parts(true, 2, rounds, k_limits[0]))
            << "setup: the rounds base matters to a full target";
    }
}

TEST(SnapshotGroupsTest, TheTargetItselfMayBeTheBaseAndTheRoundsBase) {
    Scene const& s = scene();
    SnapshotGroups groups(s.target);
    for (bool full : {false, true}) {
        for (bool base_full : {false, true}) {
            for (Viewer const base_viewer : {Viewer{}, Viewer{2}, Viewer{3}}) {
                for (SharedSnapshot const* rounds :
                     {static_cast<SharedSnapshot const*>(nullptr), &s.target}) {
                    for (std::size_t limit : k_limits) {
                        Request const r{full, 2,
                                        SnapshotDeltaBase{s.target, base_full, base_viewer, rounds},
                                        limit};
                        EXPECT_TRUE(groups.parts(r.full, r.viewer, r.base, r.limit) ==
                                    oracleParts(s.target, r.full, r.viewer, r.base, r.limit))
                            << describe(r);
                    }
                }
            }
        }
    }
}

TEST(SnapshotGroupsTest, EveryLimitCutsWhereTheViewersOwnEntrySizesSay) {
    Scene const& s = scene();
    SnapshotGroups groups(s.target);
    std::vector<std::optional<SnapshotDeltaBase>> const bases{
        std::nullopt, SnapshotDeltaBase{s.base, true, std::nullopt, nullptr}};
    for (std::optional<SnapshotDeltaBase> const& base : bases) {
        SnapshotRecords const from = baseRecords(true, base);
        std::size_t const whole =
            encodeRecordDelta(from, viewerRecords(s.target, true, 2), k_coding).size();
        ASSERT_GT(whole,
                  encodeRecordDelta(from, viewerRecords(s.target, true, {}), k_coding).size())
            << "setup: the own entry is longer than the public one";
        std::set<std::size_t> part_counts;
        bool differs_from_public = false;
        for (std::size_t limit = whole / 4; limit <= whole + 1; ++limit) {
            std::optional<Parts> const got = groups.parts(true, 2, base, limit);
            ASSERT_TRUE(got.has_value());
            EXPECT_TRUE(got == oracleParts(s.target, true, 2, base, limit)) << "limit " << limit;
            part_counts.insert(got->size());
            differs_from_public |= got->size() != groups.parts(true, {}, base, limit)->size();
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
        first.push_back(forward.parts(r.full, r.viewer, r.base, r.limit));
    }
    for (std::size_t i = requests.size(); i-- > 0;) {
        Request const& r = requests[i];
        EXPECT_TRUE(backward.parts(r.full, r.viewer, r.base, r.limit) == first[i]) << describe(r);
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
    SnapshotDeltaBase const base{s.base, false, 2, nullptr};
    ASSERT_FALSE(oracleParts(target, true, 2, base, 1).has_value());
    EXPECT_FALSE(groups.parts(true, 2, base, 1).has_value());
    std::optional<Parts> const lean = groups.parts(false, 2, base, 1);
    ASSERT_TRUE(lean.has_value());
    EXPECT_EQ(lean, oracleParts(target, false, 2, base, 1));
    std::optional<Parts> const roomy = groups.parts(true, 2, base, k_limits[0]);
    ASSERT_TRUE(roomy.has_value());
    EXPECT_EQ(roomy, oracleParts(target, true, 2, base, k_limits[0]));
}

TEST(SnapshotGroupsTest, ExactlyTheMostPartsStillComeOut) {
    // At limit 1 every entry that can move has a part of its own, after part 0.
    WorldState w;
    w.agents = {makeAgent(0.0, 3000.0, 1)};
    for (std::uint32_t n = 0; n < k_max_delta_parts - 2; ++n) w.projectiles.push_back(ball(n));
    SharedSnapshot const fits = makeSharedSnapshot(w, Ids{1});
    std::optional<Parts> const parts = SnapshotGroups(fits).parts(true, 1, std::nullopt, 1);
    ASSERT_TRUE(parts.has_value());
    EXPECT_EQ(parts->size(), k_max_delta_parts);
    w.projectiles.push_back(ball(1000));
    SharedSnapshot const over = makeSharedSnapshot(w, Ids{1});
    EXPECT_FALSE(SnapshotGroups(over).parts(true, 1, std::nullopt, 1).has_value());
}

// --- entriesEncoded ---

/// What one parts() call adds to entriesEncoded().
class EncodedCount {
   public:
    explicit EncodedCount(SharedSnapshot const& target) : m_groups(target) {}

    std::size_t of(bool full, Viewer viewer, std::optional<SnapshotDeltaBase> const& base,
                   std::size_t limit = k_limits[0]) {
        std::size_t const before = m_groups.entriesEncoded();
        EXPECT_TRUE(m_groups.parts(full, viewer, base, limit).has_value());
        return m_groups.entriesEncoded() - before;
    }
    [[nodiscard]] std::size_t total() const { return m_groups.entriesEncoded(); }

   private:
    SnapshotGroups m_groups;
};

/// The target's agents, deployables, flags and rubber patches.
std::size_t everySnapshotEntries(SharedSnapshot const& target) {
    return section(target.full, RecordSection::k_agents).size() +
           section(target.full, RecordSection::k_deployables).size() +
           section(target.full, RecordSection::k_flags).size() +
           section(target.full, RecordSection::k_rubber_patches).size();
}

/// The target's projectiles and explosions.
std::size_t roundEntries(SharedSnapshot const& target) {
    return section(target.full, RecordSection::k_projectiles).size() +
           section(target.full, RecordSection::k_explosions).size();
}

TEST(SnapshotGroupsCountTest, SharedEntriesAreEncodedOncePerBaseSnapshot) {
    Scene const& s = scene();
    EncodedCount count(s.target);
    EXPECT_EQ(count.total(), 0U);
    std::size_t const shared = everySnapshotEntries(s.target);
    EXPECT_EQ(count.of(false, {}, std::nullopt), shared);
    EXPECT_EQ(count.of(false, {}, std::nullopt), 0U);
    EXPECT_EQ(count.of(false, {}, SnapshotDeltaBase{s.base, false, {}, nullptr}), shared);
    EXPECT_EQ(count.of(false, {}, SnapshotDeltaBase{s.base, true, {}, nullptr}), 0U)
        << "the base's kind";
    EXPECT_EQ(count.of(false, {}, SnapshotDeltaBase{s.base, true, {}, &s.rounds}), 0U)
        << "a lean target has no rounds";
    EXPECT_EQ(count.of(false, {}, SnapshotDeltaBase{s.base, false, {}, nullptr}, 1), 0U)
        << "the limit";
    EXPECT_EQ(count.of(false, {}, SnapshotDeltaBase{s.rounds, false, {}, nullptr}), shared);
    EXPECT_EQ(count.total(), 3 * shared);
}

TEST(SnapshotGroupsCountTest, RoundsAreEncodedOncePerRoundsSource) {
    Scene const& s = scene();
    EncodedCount count(s.target);
    std::size_t const rounds = roundEntries(s.target);
    // No base, and a base sent lean without a rounds base: the source is none.
    EXPECT_EQ(count.of(true, {}, std::nullopt), everySnapshotEntries(s.target) + rounds);
    (void)count.of(false, {}, SnapshotDeltaBase{s.base, false, {}, nullptr});
    EXPECT_EQ(count.of(true, {}, SnapshotDeltaBase{s.base, false, {}, nullptr}), 0U);
    // The base snapshot when it was sent full, or when it is named itself.
    EXPECT_EQ(count.of(true, {}, SnapshotDeltaBase{s.base, true, {}, nullptr}), rounds);
    EXPECT_EQ(count.of(true, {}, SnapshotDeltaBase{s.base, false, {}, &s.base}), 0U);
    // Another rounds base, whatever kind the base was sent as.
    EXPECT_EQ(count.of(true, {}, SnapshotDeltaBase{s.base, false, {}, &s.rounds}), rounds);
    EXPECT_EQ(count.of(true, {}, SnapshotDeltaBase{s.base, true, {}, &s.rounds}), 0U);
    // From full to lean.
    EXPECT_EQ(count.of(false, {}, SnapshotDeltaBase{s.base, true, {}, &s.rounds}), 0U);
}

TEST(SnapshotGroupsCountTest, AViewerCostsItsOwnEntriesAtEveryCall) {
    Scene const& s = scene();
    EncodedCount count(s.target);
    auto based = [&](Viewer base_viewer) {
        return SnapshotDeltaBase{s.base, false, base_viewer, nullptr};
    };
    (void)count.of(false, {}, std::nullopt);
    (void)count.of(false, {}, based({}));
    EXPECT_EQ(count.of(false, 2, std::nullopt), 1U);
    EXPECT_EQ(count.of(false, k_nobody, std::nullopt), 0U);
    EXPECT_EQ(count.of(false, 1, std::nullopt), 0U) << "no owner record in the target";

    EXPECT_EQ(count.of(false, 2, based(2)), 1U) << "the same viewer counts once";
    EXPECT_EQ(count.of(false, 2, based(2)), 1U) << "a viewer's own entry is not shared";
    EXPECT_EQ(count.of(false, 2, based(2), 1), 1U);
    EXPECT_EQ(count.of(false, 2, based({})), 1U);
    EXPECT_EQ(count.of(false, 2, based(3)), 2U);
    EXPECT_EQ(count.of(false, 2, based(1)), 2U);
    EXPECT_EQ(count.of(false, {}, based(3)), 1U);
    EXPECT_EQ(count.of(false, 1, based(1)), 1U) << "owner record only in the base";
    EXPECT_EQ(count.of(false, 4, based(4)), 1U) << "owner record only in the target";
    EXPECT_EQ(count.of(false, 2, based(4)), 1U) << "the base has no owner record";
    EXPECT_EQ(count.of(false, 2, based(k_gone_agent)), 1U) << "not an agent of the target";
    EXPECT_EQ(count.of(false, k_new_agent, based({})), 1U);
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
    ASSERT_EQ(everySnapshotEntries(target), k_agents);
    EncodedCount count(target);
    for (std::uint64_t const id : ids) {
        (void)count.of(false, id, SnapshotDeltaBase{bases[id % k_bases], false, id, nullptr});
    }
    EXPECT_EQ(count.total(), k_bases * k_agents + k_agents);
}

}  // namespace
}  // namespace unbound
