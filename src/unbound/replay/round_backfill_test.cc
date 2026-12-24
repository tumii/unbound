/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/round_backfill.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "src/unbound/net/game_events.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/sync/byte_delta.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/launch_relative.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// round_backfill.hpp: backfillRounds over replays built record by record (one world record per
// world tick, fires and ends as k_game_events k_messages).
namespace unbound::replay {
namespace {

constexpr std::int64_t k_tick_ns = 10'000'000;
constexpr SnapshotSections k_world_sections =
    SnapshotSections::k_full | SnapshotSections::k_loadouts | SnapshotSections::k_presentation;
constexpr std::uint64_t k_owner = 1;
constexpr std::uint8_t k_owner_team = 2;
constexpr std::int64_t k_t0 = 100;

TickPoint tickAt(std::int64_t n) { return tickFromNanos(n * k_tick_ns); }

Vec3Point<ExactLength> pointMm(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3Point<ExactLength>{exactLengthFromMm(x), exactLengthFromMm(y), exactLengthFromMm(z)};
}

Vec3<ExactSpeed> speedMm(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3<ExactSpeed>{ExactSpeed{x * (mm / s)}, ExactSpeed{y * (mm / s)},
                            ExactSpeed{z * (mm / s)}};
}

void expectNear(Vec3Point<ExactLength> const& expected, Vec3Point<ExactLength> const& actual) {
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, exactLengthFromMm(1));
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, exactLengthFromMm(1));
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, exactLengthFromMm(1));
}

// The muzzle, and the round's travel per tick (so the chord velocity is 10 m/s x, -2 m/s z).
Vec3Point<ExactLength> const k_muzzle = pointMm(1000, 5000, -3000);
Vec3Point<ExactLength> pathAt(std::int64_t ticks_after_fire) {
    return pointMm(1000 + 100 * ticks_after_fire, 5000, -3000 - 20 * ticks_after_fire);
}

ProjectileState round(std::uint64_t id, Vec3Point<ExactLength> at, std::int64_t spawn_tick,
                      weapon::WeaponType w = weapon::WeaponType::k_chaingun_m) {
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.owner = k_owner;
    p.spawn.owner_team = k_owner_team;
    p.spawn.spawn_timestamp = tickAt(spawn_tick);
    p.spawn.weapon = w;
    p.live.position = at;
    p.live.prev_position = at;
    // Deliberately not the chord velocity.
    p.live.velocity = speedMm(77'000, 0, 0);
    return p;
}

WorldState world(std::int64_t tick, std::vector<ProjectileState> projectiles = {},
                 bool with_owner = true) {
    WorldState w;
    w.tick = tickAt(tick);
    if (with_owner) {
        PlayerState owner = makeAgent(0.0, 0.0, k_owner);
        owner.spawn.team_id = k_owner_team;
        w.agents.push_back(owner);
    }
    w.projectiles = std::move(projectiles);
    return w;
}

NetGameEvent event(NetEventKind kind, std::int64_t tick, std::uint64_t id,
                   Vec3Point<ExactLength> at,
                   weapon::WeaponType w = weapon::WeaponType::k_chaingun_m) {
    NetGameEvent e;
    e.kind = kind;
    e.tick = tickAt(tick);
    e.owner = k_owner;
    e.projectile_id = id;
    e.weapon = w;
    e.position = at;
    if (kind == NetEventKind::k_fire) e.velocity = speedMm(10'000, 0, -2'000);
    return e;
}

// Records in file order. Record times never decrease; a world record's time is its tick (or the
// last time, when its tick runs backwards). Every `key_every`-th world record is a key.
struct Builder {
    std::vector<Record> records;
    std::optional<std::vector<std::byte>> previous;
    std::int64_t now_ns = 0;
    int worlds = 0;
    int key_every = 1000;

    NanosecondI64 stamp(std::int64_t t_ns) {
        now_ns = std::max(now_ns, t_ns);
        return NanosecondI64{now_ns * ns};
    }
    void add(WorldState const& w) {
        WorldPresentation const presentation;
        std::vector<std::byte> full = serializeWorldState(w, k_world_sections, &presentation);
        NanosecondI64 const t = stamp(toNanos(w.tick));
        if (!previous || worlds % key_every == 0) {
            records.push_back(Record{RecordKind::k_world_key, t, full});
        } else {
            records.push_back(
                Record{RecordKind::k_world_delta, t, encodeByteDelta(*previous, full)});
        }
        previous = std::move(full);
        ++worlds;
    }
    void message(std::int64_t tick, std::vector<std::byte> datagram) {
        records.push_back(
            Record{RecordKind::k_message, stamp(tick * k_tick_ns), std::move(datagram)});
    }
    void events(std::int64_t tick, std::vector<NetGameEvent> const& e) {
        message(tick, encodeGameEvents(e));
    }
    DecodedReplay replay() const {
        return DecodedReplay{Header{Role::k_client, Fidelity::k_high, "flat", 0}, records, false};
    }
};

// A round fired at k_t0 from k_muzzle whose first world record is `gap` ticks later; world
// records every tick over [k_t0 - 5, k_t0 + gap + 3].
Builder seenLate(std::int64_t gap) {
    Builder b;
    for (std::int64_t n = k_t0 - 5; n <= k_t0 + gap + 3; ++n) {
        if (n == k_t0) b.events(n, {event(NetEventKind::k_fire, k_t0, 42, k_muzzle)});
        std::vector<ProjectileState> rounds;
        if (n >= k_t0 + gap) rounds.push_back(round(42, pathAt(n - k_t0), k_t0));
        b.add(world(n, rounds));
    }
    return b;
}

// A round fired at k_t0 that no world record holds; no end event is added here.
Builder unseen(std::int64_t last_tick = k_t0 + 12) {
    Builder b;
    for (std::int64_t n = k_t0 - 2; n <= last_tick; ++n) {
        if (n == k_t0) b.events(n, {event(NetEventKind::k_fire, k_t0, 42, k_muzzle)});
        b.add(world(n));
    }
    return b;
}

std::vector<WorldState> worldsOf(DecodedReplay const& r) {
    std::vector<WorldState> out;
    ChainDecoder chains;
    for (Record const& rec : r.records) {
        std::optional<std::vector<std::byte>> full = chains.feed(rec);
        if (full &&
            (rec.kind == RecordKind::k_world_key || rec.kind == RecordKind::k_world_delta)) {
            out.push_back(deserializeWorldState(*full));
        }
    }
    return out;
}

ProjectileState const* projectileOf(WorldState const& w, std::uint64_t id) {
    for (ProjectileState const& p : w.projectiles) {
        if (p.spawn.id == id) return &p;
    }
    return nullptr;
}

std::size_t countOf(WorldState const& w, std::uint64_t id) {
    std::size_t c = 0;
    for (ProjectileState const& p : w.projectiles) c += p.spawn.id == id ? 1 : 0;
    return c;
}

std::int64_t tickOf(WorldState const& w) { return toNanos(w.tick) / k_tick_ns; }

void expectSameRecords(std::vector<Record> const& expected, std::vector<Record> const& actual) {
    ASSERT_EQ(expected.size(), actual.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(expected[i].kind, actual[i].kind);
        EXPECT_QUANTITY_EQ(expected[i].time, actual[i].time);
        EXPECT_EQ(expected[i].payload, actual[i].payload);
    }
}

void expectZeroStats(BackfillStats const& s) {
    EXPECT_EQ(s.seen_rounds, 0u);
    EXPECT_EQ(s.unseen_rounds, 0u);
    EXPECT_EQ(s.insertions, 0u);
    EXPECT_EQ(s.records_rewritten, 0u);
}

void expectUnchanged(DecodedReplay const& input) {
    BackfillResult const out = backfillRounds(input);
    expectSameRecords(input.records, out.replay.records);
    expectZeroStats(out.stats);
}

// --- Seen late -------------------------------------------------------------------------------

TEST(BackfillRoundsTest, ALateRoundFillsEveryRecordFromItsFireTickToItsFirstSighting) {
    for (std::int64_t const gap : {1, 7, 50}) {
        SCOPED_TRACE(gap);
        BackfillResult const out = backfillRounds(seenLate(gap).replay());
        for (WorldState const& w : worldsOf(out.replay)) {
            bool const expected = tickOf(w) >= k_t0;
            EXPECT_EQ(projectileOf(w, 42) != nullptr, expected) << "tick " << tickOf(w);
        }
        EXPECT_EQ(out.stats.seen_rounds, 1u);
        EXPECT_EQ(out.stats.unseen_rounds, 0u);
        EXPECT_EQ(out.stats.insertions, static_cast<std::size_t>(gap));
        EXPECT_EQ(out.stats.records_rewritten, static_cast<std::size_t>(gap));
    }
}

TEST(BackfillRoundsTest, AGapOneTickPastTheCapInsertsNothing) {
    expectUnchanged(seenLate(k_backfill_max_span_ticks + 1).replay());
}

TEST(BackfillRoundsTest, ARoundAlreadyInTheRecordAtItsFireTickInsertsNothing) {
    expectUnchanged(seenLate(0).replay());
}

TEST(BackfillRoundsTest, TheInsertedRoundStartsAtTheMuzzleAndLiesOnTheChord) {
    std::int64_t const gap = 50;
    std::vector<WorldState> const worlds = worldsOf(backfillRounds(seenLate(gap).replay()).replay);
    for (WorldState const& w : worlds) {
        std::int64_t const k = tickOf(w) - k_t0;
        if (k < 0 || k >= gap) continue;
        SCOPED_TRACE(k);
        ProjectileState const* p = projectileOf(w, 42);
        ASSERT_NE(p, nullptr);
        expectNear(pathAt(k), p->live.position);
        expectNear(pathAt(std::max<std::int64_t>(k - 1, 0)), p->live.prev_position);
        if (k == 0) expectNear(k_muzzle, p->live.position);
        if (k == gap / 2) expectNear(pathAt(gap / 2), p->live.position);
    }
}

TEST(BackfillRoundsTest, TheInsertedVelocityIsTheChordVelocity) {
    std::vector<WorldState> const worlds = worldsOf(backfillRounds(seenLate(7).replay()).replay);
    bool any = false;
    for (WorldState const& w : worlds) {
        if (tickOf(w) < k_t0 || tickOf(w) >= k_t0 + 7) continue;
        ProjectileState const* p = projectileOf(w, 42);
        ASSERT_NE(p, nullptr);
        any = true;
        ExactSpeed const tol{1 * (mm / s)};
        EXPECT_QUANTITY_NEAR(ExactSpeed{10'000 * (mm / s)}, p->live.velocity.x, tol);
        EXPECT_QUANTITY_NEAR(ExactSpeed{0 * (mm / s)}, p->live.velocity.y, tol);
        EXPECT_QUANTITY_NEAR(ExactSpeed{-2'000 * (mm / s)}, p->live.velocity.z, tol);
    }
    EXPECT_TRUE(any);
}

TEST(BackfillRoundsTest, TheInsertedRoundIsFreeEvenWhenFirstSeenStuckOrAttached) {
    for (ProjectileMotion const motion :
         {ProjectileMotion::k_stuck, ProjectileMotion::k_attached}) {
        SCOPED_TRACE(static_cast<int>(motion));
        Builder b;
        for (std::int64_t n = k_t0 - 1; n <= k_t0 + 6; ++n) {
            if (n == k_t0) b.events(n, {event(NetEventKind::k_fire, k_t0, 42, k_muzzle)});
            std::vector<ProjectileState> rounds;
            if (n >= k_t0 + 4) {
                ProjectileState r = round(42, pathAt(4), k_t0);
                r.live.velocity = speedMm(0, 0, 0);
                r.live.motion = motion;
                if (motion == ProjectileMotion::k_attached) {
                    r.live.attached_agent = k_owner;
                    r.live.attach_offset = Vec3<ExactLength>{
                        exactLengthFromMm(10), exactLengthFromMm(20), exactLengthFromMm(30)};
                }
                rounds.push_back(r);
            }
            b.add(world(n, rounds));
        }
        BackfillResult const out = backfillRounds(b.replay());
        EXPECT_EQ(out.stats.insertions, 4u);
        for (WorldState const& w : worldsOf(out.replay)) {
            if (tickOf(w) < k_t0 || tickOf(w) >= k_t0 + 4) continue;
            ProjectileState const* p = projectileOf(w, 42);
            ASSERT_NE(p, nullptr);
            EXPECT_EQ(p->live.motion, ProjectileMotion::k_free);
            EXPECT_EQ(p->live.attached_agent, 0u);
            EXPECT_QUANTITY_EQ(exactLengthFromMm(0), p->live.attach_offset.x);
            EXPECT_FALSE(p->live.should_despawn);
        }
    }
}

// --- Unseen ----------------------------------------------------------------------------------

void expectUnseenOnSegment(BackfillResult const& out, std::int64_t span,
                           Vec3Point<ExactLength> const& end) {
    EXPECT_EQ(out.stats.unseen_rounds, 1u);
    EXPECT_EQ(out.stats.seen_rounds, 0u);
    EXPECT_EQ(out.stats.insertions, static_cast<std::size_t>(span));
    for (WorldState const& w : worldsOf(out.replay)) {
        std::int64_t const k = tickOf(w) - k_t0;
        SCOPED_TRACE(k);
        ProjectileState const* p = projectileOf(w, 42);
        if (k < 0 || k >= span) {
            EXPECT_EQ(p, nullptr);
            continue;
        }
        ASSERT_NE(p, nullptr);
        double const f = static_cast<double>(k) / static_cast<double>(span);
        auto lerp = [f](ExactLength a, ExactLength b) {
            return exactLengthFromMm(static_cast<std::int64_t>(
                std::llround(static_cast<double>(toMillimeters(a)) +
                             f * static_cast<double>(toMillimeters(b) - toMillimeters(a)))));
        };
        expectNear(Vec3Point<ExactLength>{lerp(k_muzzle.x, end.x), lerp(k_muzzle.y, end.y),
                                          lerp(k_muzzle.z, end.z)},
                   p->live.position);
    }
}

TEST(BackfillRoundsTest, AnUnseenRoundFliesFromTheMuzzleToItsDespawn) {
    Builder b = unseen();
    Vec3Point<ExactLength> const end = pointMm(1800, 4000, -1400);
    b.events(k_t0 + 12, {event(NetEventKind::k_despawn, k_t0 + 8, 42, end)});
    expectUnseenOnSegment(backfillRounds(b.replay()), 8, end);
}

TEST(BackfillRoundsTest, AnUnseenRoundFliesFromTheMuzzleToItsExplosion) {
    Builder b = unseen();
    Vec3Point<ExactLength> const end = pointMm(-2000, 5000, 600);
    b.events(k_t0 + 12, {event(NetEventKind::k_explosion, k_t0 + 6, 42, end)});
    expectUnseenOnSegment(backfillRounds(b.replay()), 6, end);
}

TEST(BackfillRoundsTest, AnUnseenRoundWithoutAnEndEventInsertsNothing) {
    expectUnchanged(unseen().replay());
}

TEST(BackfillRoundsTest, AnEndEventBeforeTheFireTickIsIgnored) {
    Builder b = unseen();
    b.events(k_t0 + 12, {event(NetEventKind::k_despawn, k_t0 - 1, 42, pointMm(0, 0, 0))});
    expectUnchanged(b.replay());
}

TEST(BackfillRoundsTest, TheFirstEndEventInFileOrderAtOrAfterTheFireCounts) {
    Builder b = unseen();
    Vec3Point<ExactLength> const first = pointMm(1800, 4000, -1400);
    // An ignored early end, then the counting one, then one with an earlier tick but later in
    // file order.
    b.events(k_t0 + 12, {event(NetEventKind::k_despawn, k_t0 - 3, 42, pointMm(9, 9, 9)),
                         event(NetEventKind::k_despawn, k_t0 + 8, 42, first),
                         event(NetEventKind::k_explosion, k_t0 + 4, 42, pointMm(7, 7, 7))});
    expectUnseenOnSegment(backfillRounds(b.replay()), 8, first);
}

TEST(BackfillRoundsTest, AnEndRelativeToItsLaunchFillsLikeTheAbsoluteEnd) {
    Vec3Point<ExactLength> const at = pointMm(1800, 4000, -1400);
    NetGameEvent const fired = event(NetEventKind::k_fire, k_t0, 42, k_muzzle);
    NetGameEvent const ended = event(NetEventKind::k_despawn, k_t0 + 8, 42, at);
    Builder absolute = unseen();
    absolute.events(k_t0 + 12, {ended});
    Builder relative = unseen();
    relative.events(k_t0 + 12, {unbound::testing::relativeToLaunch(ended, fired)});

    BackfillResult const out = backfillRounds(relative.replay());
    expectUnseenOnSegment(out, 8, at);
    std::vector<WorldState> const got = worldsOf(out.replay);
    std::vector<WorldState> const want = worldsOf(backfillRounds(absolute.replay()).replay);
    ASSERT_EQ(got.size(), want.size());
    WorldPresentation const presentation;
    for (std::size_t i = 0; i < want.size(); ++i) {
        EXPECT_EQ(serializeWorldState(got[i], k_world_sections, &presentation),
                  serializeWorldState(want[i], k_world_sections, &presentation))
            << "world " << i;
    }
}

TEST(BackfillRoundsTest, AnEndWithoutAPlaceIsNoAnchorAndTheNextEndCounts) {
    NetGameEvent const lost = unbound::testing::withoutPlace(
        event(NetEventKind::k_despawn, k_t0 + 8, 42, pointMm(9, 9, 9)));
    Builder only_lost = unseen();
    only_lost.events(k_t0 + 12, {lost});
    expectUnchanged(only_lost.replay());

    Vec3Point<ExactLength> const at = pointMm(1800, 4000, -1400);
    Builder then_placed = unseen();
    then_placed.events(k_t0 + 12, {lost, event(NetEventKind::k_explosion, k_t0 + 6, 42, at)});
    expectUnseenOnSegment(backfillRounds(then_placed.replay()), 6, at);
}

TEST(BackfillRoundsTest, AnUnseenRoundTakesItsIdentityFromTheFireAndItsTeamFromTheRecord) {
    Builder b;
    for (std::int64_t n = k_t0 - 1; n <= k_t0 + 8; ++n) {
        if (n == k_t0) b.events(n, {event(NetEventKind::k_fire, k_t0, 42, k_muzzle)});
        // The owner leaves the world from k_t0 + 3 on.
        b.add(world(n, {}, n < k_t0 + 3));
    }
    b.events(k_t0 + 8, {event(NetEventKind::k_despawn, k_t0 + 6, 42, pathAt(6))});
    std::vector<WorldState> const worlds = worldsOf(backfillRounds(b.replay()).replay);
    int checked = 0;
    for (WorldState const& w : worlds) {
        std::int64_t const k = tickOf(w) - k_t0;
        if (k < 0 || k >= 6) continue;
        SCOPED_TRACE(k);
        ProjectileState const* p = projectileOf(w, 42);
        ASSERT_NE(p, nullptr);
        ++checked;
        EXPECT_EQ(p->spawn.owner, k_owner);
        EXPECT_EQ(p->spawn.weapon, weapon::WeaponType::k_chaingun_m);
        EXPECT_EQ(toNanos(p->spawn.spawn_timestamp), toNanos(tickAt(k_t0)));
        EXPECT_EQ(p->spawn.owner_team, k < 3 ? k_owner_team : 0);
        EXPECT_EQ(p->live.motion, ProjectileMotion::k_free);
    }
    EXPECT_EQ(checked, 6);
}

// --- Exclusions ------------------------------------------------------------------------------

TEST(BackfillRoundsTest, ABeamRoundIsNeverFilled) {
    Builder b;
    for (std::int64_t n = k_t0 - 1; n <= k_t0 + 6; ++n) {
        if (n == k_t0) {
            b.events(
                n,
                {event(NetEventKind::k_fire, k_t0, 42, k_muzzle, weapon::WeaponType::k_railgun),
                 event(NetEventKind::k_fire, k_t0, 43, k_muzzle, weapon::WeaponType::k_railgun)});
        }
        std::vector<ProjectileState> rounds;
        if (n >= k_t0 + 4)
            rounds.push_back(round(42, pathAt(4), k_t0, weapon::WeaponType::k_railgun));
        b.add(world(n, rounds));
    }
    // 43 is unseen with an end.
    b.events(k_t0 + 6, {event(NetEventKind::k_despawn, k_t0 + 3, 43, pathAt(3),
                              weapon::WeaponType::k_railgun)});
    expectUnchanged(b.replay());
}

TEST(BackfillRoundsTest, ARoundWhoseSpawnTimestampDiffersFromItsFireTickIsNotFilled) {
    Builder b;
    for (std::int64_t n = k_t0 - 1; n <= k_t0 + 6; ++n) {
        if (n == k_t0) b.events(n, {event(NetEventKind::k_fire, k_t0, 42, k_muzzle)});
        std::vector<ProjectileState> rounds;
        if (n >= k_t0 + 4) rounds.push_back(round(42, pathAt(4), k_t0 + 1));
        b.add(world(n, rounds));
    }
    expectUnchanged(b.replay());
}

TEST(BackfillRoundsTest, ARoundWithoutAFireIsNotFilled) {
    Builder b;
    for (std::int64_t n = k_t0 - 1; n <= k_t0 + 6; ++n) {
        std::vector<ProjectileState> rounds;
        if (n >= k_t0 + 4) rounds.push_back(round(42, pathAt(4), k_t0));
        b.add(world(n, rounds));
    }
    b.events(k_t0 + 6, {event(NetEventKind::k_despawn, k_t0 + 6, 43, pathAt(6))});
    expectUnchanged(b.replay());
}

TEST(BackfillRoundsTest, AnUndecodableGameEventsPayloadIsSkippedWithoutThrowing) {
    Builder b;
    for (std::int64_t n = k_t0 - 1; n <= k_t0 + 6; ++n) {
        if (n == k_t0) {
            // A k_game_events type byte with its header cut short.
            std::vector<std::byte> broken =
                encodeGameEvents({event(NetEventKind::k_fire, k_t0, 42, k_muzzle)});
            broken.resize(2);
            b.message(n, broken);
        }
        std::vector<ProjectileState> rounds;
        if (n >= k_t0 + 4) rounds.push_back(round(42, pathAt(4), k_t0));
        b.add(world(n, rounds));
    }
    DecodedReplay const input = b.replay();
    EXPECT_NO_THROW(expectUnchanged(input));
}

TEST(BackfillRoundsTest, AnOrphanDeltaBeforeTheFirstKeyKeepsItsPayload) {
    Builder b = seenLate(4);
    std::vector<std::byte> const orphan{std::byte{1}, std::byte{2}, std::byte{3}};
    b.records.insert(b.records.begin(),
                     Record{RecordKind::k_world_delta, NanosecondI64{0 * ns}, orphan});
    BackfillResult const out = backfillRounds(b.replay());
    ASSERT_FALSE(out.replay.records.empty());
    EXPECT_EQ(out.replay.records.front().kind, RecordKind::k_world_delta);
    EXPECT_EQ(out.replay.records.front().payload, orphan);
    EXPECT_EQ(out.stats.insertions, 4u);
}

// --- Duplicates, existing copies, ordering ----------------------------------------------------

TEST(BackfillRoundsTest, OfTwoFiresWithOneIdTheFirstCounts) {
    Builder b;
    for (std::int64_t n = k_t0 - 1; n <= k_t0 + 6; ++n) {
        if (n == k_t0) b.events(n, {event(NetEventKind::k_fire, k_t0, 42, k_muzzle)});
        if (n == k_t0 + 1) {
            b.events(n, {event(NetEventKind::k_fire, k_t0 + 1, 42, pointMm(-50'000, 0, 0))});
        }
        std::vector<ProjectileState> rounds;
        if (n >= k_t0 + 4) rounds.push_back(round(42, pathAt(4), k_t0));
        b.add(world(n, rounds));
    }
    BackfillResult const out = backfillRounds(b.replay());
    EXPECT_EQ(out.stats.insertions, 4u);
    for (WorldState const& w : worldsOf(out.replay)) {
        if (tickOf(w) == k_t0) {
            ProjectileState const* p = projectileOf(w, 42);
            ASSERT_NE(p, nullptr);
            expectNear(k_muzzle, p->live.position);
        }
    }
}

TEST(BackfillRoundsTest, ARecordThatAlreadyHoldsTheRoundGetsNoSecondCopy) {
    Builder b;
    // World ticks in file order: 99..105 (first sighting at 105), then 103 again holding it.
    for (std::int64_t n = k_t0 - 1; n <= k_t0 + 5; ++n) {
        if (n == k_t0) b.events(n, {event(NetEventKind::k_fire, k_t0, 42, k_muzzle)});
        std::vector<ProjectileState> rounds;
        if (n == k_t0 + 5) rounds.push_back(round(42, pathAt(5), k_t0));
        b.add(world(n, rounds));
    }
    b.add(world(k_t0 + 3, {round(42, pathAt(3), k_t0)}));
    BackfillResult const out = backfillRounds(b.replay());
    std::vector<WorldState> const worlds = worldsOf(out.replay);
    ASSERT_EQ(worlds.size(), 8u);
    for (WorldState const& w : worlds) {
        SCOPED_TRACE(tickOf(w));
        EXPECT_EQ(countOf(w, 42), tickOf(w) >= k_t0 ? 1u : 0u);
    }
    EXPECT_EQ(out.stats.insertions, 5u);
}

TEST(BackfillRoundsTest, RoundsInsertedIntoOneRecordFollowItsProjectilesInAscendingId) {
    Builder b;
    ProjectileState const resident = round(500, pointMm(0, 100, 0), 0);
    for (std::int64_t n = k_t0 - 1; n <= k_t0 + 6; ++n) {
        if (n == k_t0) {
            b.events(n, {event(NetEventKind::k_fire, k_t0, 30, k_muzzle),
                         event(NetEventKind::k_fire, k_t0, 20, k_muzzle)});
        }
        b.add(world(n, {resident}));
    }
    b.events(k_t0 + 6, {event(NetEventKind::k_despawn, k_t0 + 4, 30, pathAt(4)),
                        event(NetEventKind::k_despawn, k_t0 + 4, 20, pathAt(4))});
    BackfillResult const out = backfillRounds(b.replay());
    for (WorldState const& w : worldsOf(out.replay)) {
        if (tickOf(w) < k_t0 || tickOf(w) >= k_t0 + 4) continue;
        SCOPED_TRACE(tickOf(w));
        ASSERT_EQ(w.projectiles.size(), 3u);
        EXPECT_EQ(w.projectiles[0].spawn.id, 500u);
        EXPECT_EQ(w.projectiles[1].spawn.id, 20u);
        EXPECT_EQ(w.projectiles[2].spawn.id, 30u);
    }
}

// --- Chain, stats, idempotence, identity, error -----------------------------------------------

TEST(BackfillRoundsTest, TheChainStillDecodesAndKeepsItsKindsTimesAndUntouchedPayloads) {
    Builder b;
    b.key_every = 4;
    for (std::int64_t n = k_t0 - 6; n <= k_t0 + 10; ++n) {
        if (n == k_t0) b.events(n, {event(NetEventKind::k_fire, k_t0, 42, k_muzzle)});
        std::vector<ProjectileState> rounds;
        if (n >= k_t0 + 7) rounds.push_back(round(42, pathAt(n - k_t0), k_t0));
        b.add(world(n, rounds));
    }
    std::vector<std::byte> viewer(8, std::byte{0});
    viewer[0] = std::byte{k_owner};
    b.records.push_back(Record{RecordKind::k_viewer, NanosecondI64{b.now_ns * ns}, viewer});
    DecodedReplay const input = b.replay();
    BackfillResult const out = backfillRounds(input);

    ASSERT_EQ(out.replay.records.size(), input.records.size());
    EXPECT_EQ(out.replay.truncated, input.truncated);
    EXPECT_EQ(out.replay.header.map_stem, input.header.map_stem);
    EXPECT_EQ(out.replay.header.role, input.header.role);
    for (std::size_t i = 0; i < input.records.size(); ++i) {
        SCOPED_TRACE(i);
        Record const& in = input.records[i];
        Record const& o = out.replay.records[i];
        EXPECT_EQ(in.kind, o.kind);
        EXPECT_QUANTITY_EQ(in.time, o.time);
        bool const is_world =
            in.kind == RecordKind::k_world_key || in.kind == RecordKind::k_world_delta;
        // Everything before the fire tick is untouched, as is every non-world record.
        if (!is_world || in.time < NanosecondI64{k_t0 * k_tick_ns * ns}) {
            EXPECT_EQ(in.payload, o.payload);
        }
    }
    std::vector<WorldState> const worlds = worldsOf(out.replay);
    EXPECT_EQ(worlds.size(), worldsOf(input).size());
    EXPECT_EQ(out.stats.records_rewritten, 7u);

    // ReplayReader answers its non-world queries as it does for the input.
    ReplayReader a(input);
    ReplayReader c(out.replay);
    EXPECT_QUANTITY_EQ(a.start(), c.start());
    EXPECT_QUANTITY_EQ(a.end(), c.end());
    NanosecondI64 const late{(k_t0 + 10) * k_tick_ns * ns};
    EXPECT_EQ(a.viewerAt(late), c.viewerAt(late));
    EXPECT_EQ(a.convergentAt(late), c.convergentAt(late));
    std::vector<TimedMessage> const ma = a.oneShotsBetween(NanosecondI64{0 * ns}, late);
    std::vector<TimedMessage> const mc = c.oneShotsBetween(NanosecondI64{0 * ns}, late);
    ASSERT_EQ(ma.size(), mc.size());
    for (std::size_t i = 0; i < ma.size(); ++i) EXPECT_EQ(ma[i].datagram, mc[i].datagram);
}

TEST(BackfillRoundsTest, StatsCountSeenAndUnseenAnchorsInsertionsAndRecords) {
    Builder b;
    for (std::int64_t n = k_t0 - 2; n <= k_t0 + 8; ++n) {
        if (n == k_t0) b.events(n, {event(NetEventKind::k_fire, k_t0, 42, k_muzzle)});
        if (n == k_t0 + 1) b.events(n, {event(NetEventKind::k_fire, k_t0 + 1, 43, k_muzzle)});
        std::vector<ProjectileState> rounds;
        if (n >= k_t0 + 3) rounds.push_back(round(42, pathAt(n - k_t0), k_t0));
        b.add(world(n, rounds));
    }
    // 43 lives over [k_t0 + 1, k_t0 + 5): records k_t0 + 1 .. k_t0 + 4.
    b.events(k_t0 + 8, {event(NetEventKind::k_explosion, k_t0 + 5, 43, pathAt(5))});
    BackfillStats const s = backfillRounds(b.replay()).stats;
    EXPECT_EQ(s.seen_rounds, 1u);
    EXPECT_EQ(s.unseen_rounds, 1u);
    EXPECT_EQ(s.insertions, 3u + 4u);
    EXPECT_EQ(s.records_rewritten, 5u);
}

TEST(BackfillRoundsTest, ASecondPassInsertsNothing) {
    Builder b = seenLate(9);
    b.events(k_t0 + 12, {event(NetEventKind::k_fire, k_t0 + 2, 43, k_muzzle)});
    b.events(k_t0 + 12, {event(NetEventKind::k_despawn, k_t0 + 6, 43, pathAt(6))});
    BackfillResult const first = backfillRounds(b.replay());
    ASSERT_GT(first.stats.insertions, 0u);
    BackfillResult const second = backfillRounds(first.replay);
    expectZeroStats(second.stats);
    expectSameRecords(first.replay.records, second.replay.records);
}

TEST(BackfillRoundsTest, AReplayWithoutRoundsComesBackEqual) {
    Builder b;
    b.key_every = 3;
    for (std::int64_t n = 0; n < 10; ++n) {
        b.add(world(n));
        if (n == 4) b.events(n, {event(NetEventKind::k_despawn, 4, 9, pointMm(1, 2, 3))});
    }
    expectUnchanged(b.replay());
}

TEST(BackfillRoundsTest, ADeltaThatDoesNotDecodeThrows) {
    Builder b = seenLate(4);
    // A delta that announces a 5-byte target and then ends.
    std::vector<std::byte> const corrupt{std::byte{5}, std::byte{0}, std::byte{0}, std::byte{0}};
    b.records.push_back(Record{RecordKind::k_world_delta, NanosecondI64{b.now_ns * ns}, corrupt});
    EXPECT_THROW((void)backfillRounds(b.replay()), std::runtime_error);
}

// --- ProjectileSpawn::origin on the inserted copies ------------------------------------------

void expectSamePoint(Vec3Point<ExactLength> const& expected, Vec3Point<ExactLength> const& got) {
    EXPECT_QUANTITY_EQ(expected.x, got.x);
    EXPECT_QUANTITY_EQ(expected.y, got.y);
    EXPECT_QUANTITY_EQ(expected.z, got.z);
}

TEST(BackfillRoundsTest, AnUnseenRoundsCopiesHaveTheFirePositionAsOrigin) {
    Builder b = unseen();
    b.events(k_t0 + 12, {event(NetEventKind::k_despawn, k_t0 + 8, 42, pointMm(1800, 4000, -1400))});
    BackfillResult const out = backfillRounds(b.replay());
    ASSERT_GT(out.stats.insertions, 0u);
    std::size_t checked = 0;
    for (WorldState const& w : worldsOf(out.replay)) {
        ProjectileState const* p = projectileOf(w, 42);
        if (p == nullptr) continue;
        SCOPED_TRACE(tickOf(w));
        expectSamePoint(k_muzzle, p->spawn.origin);
        ++checked;
    }
    EXPECT_EQ(checked, out.stats.insertions);
}

// The seen anchor's copies are its first sighting's round, so they carry that round's origin.
TEST(BackfillRoundsTest, ASeenRoundsCopiesCarryTheRecordedRoundsOrigin) {
    constexpr std::int64_t k_gap = 5;
    Vec3Point<ExactLength> const recorded_origin = pointMm(1003, 4998, -3001);
    Builder b;
    for (std::int64_t n = k_t0 - 5; n <= k_t0 + k_gap + 3; ++n) {
        if (n == k_t0) b.events(n, {event(NetEventKind::k_fire, k_t0, 42, k_muzzle)});
        std::vector<ProjectileState> rounds;
        if (n >= k_t0 + k_gap) {
            rounds.push_back(round(42, pathAt(n - k_t0), k_t0));
            rounds.back().spawn.origin = recorded_origin;
        }
        b.add(world(n, rounds));
    }
    BackfillResult const out = backfillRounds(b.replay());
    ASSERT_GT(out.stats.insertions, 0u);
    std::size_t inserted = 0;
    for (WorldState const& w : worldsOf(out.replay)) {
        ProjectileState const* p = projectileOf(w, 42);
        if (p == nullptr) continue;
        SCOPED_TRACE(tickOf(w));
        expectSamePoint(recorded_origin, p->spawn.origin);
        if (tickOf(w) < k_t0 + k_gap) ++inserted;
    }
    EXPECT_EQ(inserted, out.stats.insertions);
}

}  // namespace
}  // namespace unbound::replay
