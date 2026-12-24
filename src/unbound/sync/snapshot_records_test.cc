/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/snapshot_records.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/sync/record_keys.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

std::vector<std::byte> bytesOf(std::initializer_list<int> values) {
    std::vector<std::byte> out;
    for (int v : values) out.push_back(static_cast<std::byte>(v));
    return out;
}

std::vector<SnapshotRecord>& section(SnapshotRecords& r, RecordSection s) {
    return r.sections[static_cast<std::size_t>(s)];
}
std::vector<SnapshotRecord> const& section(SnapshotRecords const& r, RecordSection s) {
    return r.sections[static_cast<std::size_t>(s)];
}

// ---- joinSnapshotRecords ----

TEST(SnapshotRecordsTest, DefaultRecordsJoinToTwentyFourZeroBytes) {
    EXPECT_EQ(joinSnapshotRecords(SnapshotRecords{}), std::vector<std::byte>(24, std::byte{0}));
}

SnapshotRecords handMadeRecords(std::uint64_t key_offset) {
    SnapshotRecords r;
    r.head = bytesOf({1, 2});
    section(r, RecordSection::k_agents) = {{key_offset + 1, bytesOf({3})},
                                           {key_offset + 2, bytesOf({4, 5})}};
    section(r, RecordSection::k_rubber_patches) = {{key_offset + 3, bytesOf({6})}};
    r.tail = bytesOf({7});
    return r;
}

TEST(SnapshotRecordsTest, JoinWritesHeadCountsRecordsAndTailInSectionOrder) {
    std::vector<std::byte> const expected = bytesOf({1, 2,                 // head
                                                     2, 0, 0, 0, 3, 4, 5,  // agents
                                                     0, 0, 0, 0,           // projectiles
                                                     0, 0, 0, 0,           // explosions
                                                     0, 0, 0, 0,           // deployables
                                                     0, 0, 0, 0,           // flags
                                                     1, 0, 0, 0, 6,        // rubber patches
                                                     7});                  // tail
    EXPECT_EQ(joinSnapshotRecords(handMadeRecords(0)), expected);
}

TEST(SnapshotRecordsTest, KeysDoNotAppearInTheJoinedBytes) {
    SnapshotRecords const a = handMadeRecords(0);
    SnapshotRecords const b = handMadeRecords(1'000'000);
    ASSERT_NE(a, b);
    EXPECT_EQ(joinSnapshotRecords(a), joinSnapshotRecords(b));
}

TEST(SnapshotRecordsTest, JoinWritesTheCountLittleEndian) {
    SnapshotRecords r;
    for (std::uint64_t i = 0; i < 258; ++i) section(r, RecordSection::k_flags).push_back({i, {}});
    std::vector<std::byte> const joined = joinSnapshotRecords(r);
    // flags come after four empty sections (4 x 4 bytes).
    ASSERT_EQ(joined.size(), 24u);
    EXPECT_EQ(joined[16], std::byte{2});
    EXPECT_EQ(joined[17], std::byte{1});
    EXPECT_EQ(joined[18], std::byte{0});
    EXPECT_EQ(joined[19], std::byte{0});
}

// ---- snapshotRecords ----

PlayerState agent(std::uint64_t id, double x_mm) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.live.body.position = Vec3Point<ExactLength>{
        exactLengthFromMm(static_cast<std::int64_t>(x_mm)), 0 * mm, 1000 * mm};
    p.live.body.prev_position = p.live.body.position;
    return p;
}

ProjectileState projectile(std::uint64_t id, weapon::WeaponType w) {
    ProjectileState pr;
    pr.spawn.id = id;
    pr.spawn.owner = 7;
    pr.spawn.weapon = w;
    pr.live.position = Vec3Point<ExactLength>{100 * mm, 0 * mm, 200 * mm};
    pr.live.prev_position = pr.live.position;
    return pr;
}

DeployableState deployable(std::uint64_t id) {
    DeployableState d;
    d.spawn.id = id;
    d.spawn.owner = 7;
    d.live.center = Vec3Point<ExactLength>{1234 * mm, -567 * mm, 8901 * mm};
    d.spawn.half_extents = Vec3<ExactLength>{500 * mm, 600 * mm, 700 * mm};
    d.live.hitpoints = 80;
    d.spawn.hitpoints_max = 100;
    return d;
}

struct WorldCase {
    std::string name;
    WorldState world;
};

std::vector<WorldCase> worldClasses() {
    std::vector<WorldCase> out;
    out.push_back({"empty", WorldState{}});

    WorldState agents;
    agents.tick = tickFromNanos(1'230'000'000);
    agents.agents = {agent(7, 0.0), agent(3, 500.0), agent(42, -800.0)};
    out.push_back({"agents", agents});

    WorldState roped = agents;
    roped.agents[1].live.grapple.pivot_count = 2;
    roped.agents[2].live.grapple.pivot_count = 1;
    out.push_back({"rope", roped});

    WorldState shots = agents;
    shots.projectiles = {projectile((7ULL << 32) | 41, weapon::WeaponType::k_chaingun_s),
                         projectile((7ULL << 32) | 9, weapon::WeaponType::k_boom_blaster)};
    shots.projectiles[1].live.shockwave_hits.agent_count = 1;
    shots.projectiles[1].live.shockwave_hits.agents[0] = 3;
    out.push_back({"projectiles", shots});

    WorldState booms = agents;
    Explosion e;
    e.position = Vec3Point<ExactLength>{10 * mm, 20 * mm, 30 * mm};
    e.source_weapon = weapon::WeaponType::k_boom_blaster;
    booms.explosions = {e, e, e};
    booms.explosions[1].position.x = 99 * mm;
    out.push_back({"explosions", booms});

    WorldState deps = agents;
    deps.deployables = {deployable(1002), deployable(1001)};
    out.push_back({"deployables", deps});

    WorldState flagged = agents;
    FlagState f;
    f.spawn.team_id = 1;
    f.spawn.stand = Vec3Point<ExactLength>{-5000 * mm, 1234 * mm, 100 * mm};
    f.live.position = f.spawn.stand;
    flagged.flags = {f, f};
    flagged.flags[1].spawn.team_id = 2;
    out.push_back({"flags", flagged});

    WorldState patched = agents;
    RubberPatch rp;
    rp.center = Vec3Point<ExactLength>{1 * mm, 2 * mm, 3 * mm};
    patched.rubber_patches = {rp, rp};
    patched.rubber_patches[0].center.z = 77 * mm;
    out.push_back({"rubber_patches", patched});

    WorldState everything = roped;
    everything.projectiles = shots.projectiles;
    everything.explosions = booms.explosions;
    everything.deployables = deps.deployables;
    everything.flags = flagged.flags;
    everything.rubber_patches = patched.rubber_patches;
    out.push_back({"everything", everything});
    return out;
}

WorldPresentation presentationFor(WorldState const& w) {
    WorldPresentation p;
    for (PlayerState const& a : w.agents) p.agents[a.spawn.agent_id].ski_preparing = true;
    p.flags.resize(w.flags.size());
    return p;
}

std::vector<SnapshotSections> const& acceptanceMasks() {
    static std::vector<SnapshotSections> const k_masks = {
        SnapshotSections::k_full,
        SnapshotSections::k_agents_only | SnapshotSections::k_deployables,
        SnapshotSections::k_full | SnapshotSections::k_loadouts,
        SnapshotSections::k_full | SnapshotSections::k_presentation,
    };
    return k_masks;
}

TEST(SnapshotRecordsTest, JoinedRecordsEqualSerializeWorldStateForEveryClassAndMask) {
    for (WorldCase const& c : worldClasses()) {
        WorldPresentation const pres = presentationFor(c.world);
        for (SnapshotSections mask : acceptanceMasks()) {
            WorldPresentation const* p =
                hasSection(mask, SnapshotSections::k_presentation) ? &pres : nullptr;
            EXPECT_EQ(joinSnapshotRecords(snapshotRecords(c.world, mask, p)),
                      serializeWorldState(c.world, mask, p))
                << c.name << " mask " << static_cast<int>(mask);
        }
    }
}

TEST(SnapshotRecordsTest, DefaultArgumentsMatchSerializeWorldStateDefaults) {
    WorldState const w = worldClasses().back().world;
    EXPECT_EQ(joinSnapshotRecords(snapshotRecords(w)), serializeWorldState(w));
}

TEST(SnapshotRecordsTest, AgentRecordsWithARopeDifferInLength) {
    WorldState const w = worldClasses()[2].world;
    SnapshotRecords const r = snapshotRecords(w);
    auto const& agents = section(r, RecordSection::k_agents);
    ASSERT_EQ(agents.size(), 3u);
    EXPECT_LT(agents[0].bytes.size(), agents[2].bytes.size());
    EXPECT_LT(agents[2].bytes.size(), agents[1].bytes.size());
}

TEST(SnapshotRecordsTest, ElementKeysAreIdsOrIndicesInStateOrder) {
    WorldState const w = worldClasses().back().world;
    SnapshotRecords const r = snapshotRecords(w, SnapshotSections::k_full);

    auto keys = [&](RecordSection s) {
        std::vector<std::uint64_t> k;
        for (SnapshotRecord const& rec : section(r, s)) k.push_back(rec.key);
        return k;
    };
    EXPECT_EQ(keys(RecordSection::k_agents), (std::vector<std::uint64_t>{7, 3, 42}));
    EXPECT_EQ(keys(RecordSection::k_projectiles),
              (std::vector<std::uint64_t>{(7ULL << 32) | 41, (7ULL << 32) | 9}));
    std::vector<std::int64_t> explosion_ns;
    for (Explosion const& e : w.explosions) explosion_ns.push_back(toNanos(e.spawn_timestamp));
    EXPECT_EQ(keys(RecordSection::k_explosions), spawnRecordKeys(explosion_ns));
    EXPECT_EQ(keys(RecordSection::k_deployables), (std::vector<std::uint64_t>{1002, 1001}));
    EXPECT_EQ(keys(RecordSection::k_flags), (std::vector<std::uint64_t>{0, 1}));
    std::vector<std::int64_t> patch_ns;
    for (RubberPatch const& p : w.rubber_patches) patch_ns.push_back(toNanos(p.spawn_tick));
    EXPECT_EQ(keys(RecordSection::k_rubber_patches), spawnRecordKeys(patch_ns));
    for (std::size_t s = 0; s < k_record_section_count; ++s) {
        for (SnapshotRecord const& rec : r.sections[s]) EXPECT_FALSE(rec.bytes.empty());
    }
}

TEST(SnapshotRecordsTest, HeadIsTheSerializedPrefixBeforeTheAgentCount) {
    WorldState const w = worldClasses().back().world;
    SnapshotRecords const r = snapshotRecords(w);
    std::vector<std::byte> const bytes = serializeWorldState(w);
    ASSERT_FALSE(r.head.empty());
    ASSERT_GE(bytes.size(), r.head.size() + 4);
    EXPECT_TRUE(std::equal(r.head.begin(), r.head.end(), bytes.begin()));
    EXPECT_EQ(bytes[r.head.size()], std::byte{3});  // agent count, u32 little-endian
    EXPECT_EQ(bytes[r.head.size() + 1], std::byte{0});
}

TEST(SnapshotRecordsTest, ADifferentTickChangesOnlyTheHead) {
    WorldState a = worldClasses().back().world;
    WorldState b = a;
    b.tick = tickFromNanos(9'990'000'000);
    SnapshotRecords const ra = snapshotRecords(a);
    SnapshotRecords const rb = snapshotRecords(b);
    EXPECT_NE(ra.head, rb.head);
    EXPECT_EQ(ra.sections, rb.sections);
    EXPECT_EQ(ra.tail, rb.tail);
}

TEST(SnapshotRecordsTest, MaskedOutSectionsHaveNoRecordsWhateverTheStateHolds) {
    WorldState const w = worldClasses().back().world;
    struct Case {
        SnapshotSections mask;
        RecordSection empty;
    };
    for (Case c : {Case{SnapshotSections::k_explosions | SnapshotSections::k_deployables,
                        RecordSection::k_projectiles},
                   Case{SnapshotSections::k_projectiles | SnapshotSections::k_deployables,
                        RecordSection::k_explosions},
                   Case{SnapshotSections::k_projectiles | SnapshotSections::k_explosions,
                        RecordSection::k_deployables}}) {
        SnapshotRecords const r = snapshotRecords(w, c.mask);
        EXPECT_TRUE(section(r, c.empty).empty()) << static_cast<int>(c.empty);
        for (std::size_t s = 0; s < k_record_section_count; ++s) {
            if (s != static_cast<std::size_t>(c.empty)) EXPECT_FALSE(r.sections[s].empty()) << s;
        }
        EXPECT_EQ(joinSnapshotRecords(r), serializeWorldState(w, c.mask));
    }
    SnapshotRecords const lean = snapshotRecords(w, SnapshotSections::k_agents_only);
    EXPECT_TRUE(section(lean, RecordSection::k_projectiles).empty());
    EXPECT_TRUE(section(lean, RecordSection::k_explosions).empty());
    EXPECT_TRUE(section(lean, RecordSection::k_deployables).empty());
    EXPECT_EQ(section(lean, RecordSection::k_agents).size(), w.agents.size());
    EXPECT_EQ(section(lean, RecordSection::k_flags).size(), w.flags.size());
    EXPECT_EQ(section(lean, RecordSection::k_rubber_patches).size(), w.rubber_patches.size());
}

TEST(SnapshotRecordsTest, TailIsEmptyWithoutPresentationAndNonEmptyWithIt) {
    WorldState const w = worldClasses().back().world;
    WorldPresentation const pres = presentationFor(w);
    EXPECT_TRUE(snapshotRecords(w, SnapshotSections::k_full).tail.empty());
    EXPECT_TRUE(
        snapshotRecords(w, SnapshotSections::k_full | SnapshotSections::k_loadouts).tail.empty());
    EXPECT_FALSE(
        snapshotRecords(w, SnapshotSections::k_full | SnapshotSections::k_presentation, &pres)
            .tail.empty());
    EXPECT_FALSE(
        snapshotRecords(WorldState{}, SnapshotSections::k_presentation, &pres).tail.empty());
}

// narrowedRecords of a wider cut equals the narrower cut serialized directly, for every world
// class: network records without their projectiles or explosions, and records without their
// presentation.
TEST(SnapshotRecordsTest, NarrowedRecordsEqualTheNarrowerCut) {
    using S = SnapshotSections;
    struct Narrowing {
        S wider;
        S narrower;
        std::optional<std::uint64_t> owner;
    };
    S const net = S::k_per_viewer | S::k_expiry_ticks;
    std::vector<Narrowing> const narrowings = {
        {S::k_full | net, S::k_deployables | net, std::nullopt},
        {S::k_full | net, S::k_deployables | net, std::uint64_t{3}},
        {S::k_full | net, S::k_projectiles | net, std::uint64_t{7}},
        {S::k_full | S::k_loadouts | S::k_presentation, S::k_full | S::k_loadouts, std::nullopt},
        {S::k_full | S::k_presentation, S::k_explosions | S::k_presentation, std::nullopt},
        {S::k_full, S::k_full, std::nullopt},
    };
    for (WorldCase const& c : worldClasses()) {
        WorldPresentation const pres = presentationFor(c.world);
        for (Narrowing const& n : narrowings) {
            WorldPresentation const* p = hasSection(n.wider, S::k_presentation) ? &pres : nullptr;
            EXPECT_EQ(narrowedRecords(snapshotRecords(c.world, n.wider, p, n.owner), n.narrower),
                      snapshotRecords(c.world, n.narrower, p, n.owner))
                << c.name << " wider " << static_cast<int>(n.wider) << " narrower "
                << static_cast<int>(n.narrower);
        }
    }
}

// ---- spawn-identified keys ----

/// The agents class with explosions and patches at distinct and shared spawn ticks; the first
/// explosion and the first patch each have a spawn tick no other element of their vector has, as
/// an expired element in play does.
WorldState spawnKeyedWorld() {
    WorldState w = worldClasses()[1].world;
    Explosion e;
    e.position = Vec3Point<ExactLength>{10 * mm, 20 * mm, 30 * mm};
    e.source_weapon = weapon::WeaponType::k_boom_blaster;
    for (std::int64_t ns : {std::int64_t{990'000'000}, std::int64_t{1'000'000'000},
                            std::int64_t{1'000'000'000}, std::int64_t{1'230'000'000}}) {
        e.spawn_timestamp = tickFromNanos(ns);
        e.position.x += 1 * mm;
        w.explosions.push_back(e);
    }
    RubberPatch rp;
    rp.center = Vec3Point<ExactLength>{1 * mm, 2 * mm, 3 * mm};
    for (std::int64_t ns :
         {std::int64_t{1'000'000'000}, std::int64_t{1'100'000'000}, std::int64_t{1'100'000'000}}) {
        rp.spawn_tick = tickFromNanos(ns);
        rp.center.z += 1 * mm;
        w.rubber_patches.push_back(rp);
    }
    return w;
}

std::vector<std::uint64_t> sectionKeys(SnapshotRecords const& r, RecordSection s) {
    std::vector<std::uint64_t> k;
    for (SnapshotRecord const& rec : section(r, s)) k.push_back(rec.key);
    return k;
}

std::vector<std::uint64_t> explosionSpawnKeys(WorldState const& w) {
    std::vector<std::int64_t> ns;
    for (Explosion const& e : w.explosions) ns.push_back(toNanos(e.spawn_timestamp));
    return spawnRecordKeys(ns);
}

std::vector<std::uint64_t> patchSpawnKeys(WorldState const& w) {
    std::vector<std::int64_t> ns;
    for (RubberPatch const& p : w.rubber_patches) ns.push_back(toNanos(p.spawn_tick));
    return spawnRecordKeys(ns);
}

TEST(SnapshotRecordsTest, ExplosionAndPatchKeysAreSpawnRecordKeysUnderEveryNetworkMask) {
    using S = SnapshotSections;
    WorldState const w = spawnKeyedWorld();
    for (S mask : {S::k_full, S::k_full | S::k_per_viewer, S::k_full | S::k_expiry_ticks,
                   S::k_full | S::k_per_viewer | S::k_expiry_ticks}) {
        for (std::optional<std::uint64_t> owner :
             {std::optional<std::uint64_t>{}, std::optional{std::uint64_t{3}}}) {
            SnapshotRecords const r = snapshotRecords(w, mask, nullptr, owner);
            EXPECT_EQ(sectionKeys(r, RecordSection::k_explosions), explosionSpawnKeys(w))
                << static_cast<int>(mask);
            EXPECT_EQ(sectionKeys(r, RecordSection::k_rubber_patches), patchSpawnKeys(w))
                << static_cast<int>(mask);
        }
    }
}

TEST(SnapshotRecordsTest, NarrowedRecordsKeepSpawnRecordKeys) {
    using S = SnapshotSections;
    WorldState const w = spawnKeyedWorld();
    S const net = S::k_per_viewer | S::k_expiry_ticks;
    SnapshotRecords const full = snapshotRecords(w, S::k_full | net);
    SnapshotRecords const narrowed = narrowedRecords(full, S::k_explosions | net);
    EXPECT_EQ(sectionKeys(narrowed, RecordSection::k_explosions), explosionSpawnKeys(w));
    EXPECT_EQ(sectionKeys(narrowed, RecordSection::k_rubber_patches), patchSpawnKeys(w));
}

TEST(SnapshotRecordsTest, RemovingTheFirstExplosionOrPatchLeavesEveryOtherRecordAsItWas) {
    using S = SnapshotSections;
    S const mask = S::k_full | S::k_per_viewer | S::k_expiry_ticks;
    WorldState const before = spawnKeyedWorld();
    SnapshotRecords const rb = snapshotRecords(before, mask);
    for (RecordSection removed : {RecordSection::k_explosions, RecordSection::k_rubber_patches}) {
        WorldState after = before;
        if (removed == RecordSection::k_explosions) {
            after.explosions.erase(after.explosions.begin());
        } else {
            after.rubber_patches.erase(after.rubber_patches.begin());
        }
        SnapshotRecords const ra = snapshotRecords(after, mask);
        for (RecordSection s : {RecordSection::k_explosions, RecordSection::k_rubber_patches}) {
            std::vector<SnapshotRecord> const& b = section(rb, s);
            std::vector<SnapshotRecord> expected(b.begin() + (s == removed ? 1 : 0), b.end());
            EXPECT_EQ(section(ra, s), expected)
                << "removed " << static_cast<int>(removed) << " section " << static_cast<int>(s);
        }
    }
}

}  // namespace
}  // namespace unbound
