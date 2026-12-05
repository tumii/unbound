/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using Owner = std::optional<std::uint64_t>;
using Bytes = std::vector<std::byte>;

constexpr SnapshotSections k_xt = SnapshotSections::k_expiry_ticks;
constexpr SnapshotSections k_pv = SnapshotSections::k_per_viewer;
constexpr SnapshotSections k_full = SnapshotSections::k_full;
constexpr SnapshotSections k_lean =
    SnapshotSections::k_agents_only | SnapshotSections::k_deployables;
constexpr std::int64_t k_t0 = 37 * k_test_tick_ns;
constexpr std::size_t k_agents = static_cast<std::size_t>(RecordSection::k_agents);
constexpr std::size_t k_deps = static_cast<std::size_t>(RecordSection::k_deployables);
constexpr std::size_t k_flags = static_cast<std::size_t>(RecordSection::k_flags);

/// \brief A mask of the acceptance criteria together with the owner it is serialized for.
struct MaskCase {
    SnapshotSections mask;
    Owner owner;
};

std::vector<MaskCase> maskCases() {
    return {{k_full, std::nullopt}, {k_lean, std::nullopt}, {k_full | k_pv, 1}, {k_lean | k_pv, 2}};
}

/// \brief The mask a decoded world is compared in: `m` without k_per_viewer and k_expiry_ticks.
SnapshotSections plainOf(SnapshotSections m) {
    return (m & SnapshotSections::k_full) | (m & SnapshotSections::k_loadouts);
}

/// \brief The other slot a world's agents use for half-rate countdowns.
std::uint8_t otherSlot(std::uint8_t current) {
    return static_cast<std::uint8_t>((current + 1) % k_inventory_slot_count);
}

/// \brief Two agents, a mine, a protector turret and a dropped flag at tick `tick_ns`, every
///   listed countdown 0, every agent's slots.current at `current`.
WorldState baseWorld(std::int64_t tick_ns, std::uint8_t current = 0) {
    WorldState w;
    w.tick = tickFromNanos(tick_ns);
    w.agents.push_back(makeAgent(0.0, 4000.0, 1));
    w.agents.push_back(makeAgent(3000.0, 4000.0, 2));
    for (PlayerState& a : w.agents) a.live.slots.current = current;
    DeployableState mine;
    mine.spawn.id = 10;
    mine.spawn.kind = DeployableKind::k_mine;
    DeployableState turret;
    turret.spawn.id = 11;
    turret.spawn.kind = DeployableKind::k_protector_turret;
    for (DeployableState* d : {&mine, &turret}) {
        d->spawn.half_extents = Vec3<ExactLength>{300 * mm, 300 * mm, 200 * mm};
    }
    w.deployables = {mine, turret};
    FlagState flag;
    flag.live.phase = FlagPhase::k_dropped;
    w.flags.push_back(flag);
    w.next_deployable_id = 12;
    return w;
}

/// \brief One listed countdown: its name, its rate k and how to set it in a baseWorld.
struct Countdown {
    char const* name;
    int k;
    std::function<void(WorldState&, NanosecondI64)> set;
};

/// \brief Every countdown serializeWorldState lists, on agent 1 (agent fields) or the
///   deployables and the flag; the slot fields once for `current` and once for otherSlot.
std::vector<Countdown> countdowns() {
    auto agent = [](WorldState& w) -> AgentLive& { return w.agents[0].live; };
    return {
        {"jump_cooldown", 1,
         [=](WorldState& w, NanosecondI64 v) { agent(w).body.jump_cooldown_remaining = v; }},
        {"spawn_hold", 1,
         [=](WorldState& w, NanosecondI64 v) { agent(w).vitals.spawn_hold_remaining_ns = v; }},
        {"overcharge", 1,
         [=](WorldState& w, NanosecondI64 v) { agent(w).vitals.overcharge_remaining_ns = v; }},
        {"current_slot_cooldown", 1,
         [=](WorldState& w, NanosecondI64 v) {
             AgentSlots& s = agent(w).slots;
             s.cooldown_remaining[s.current] = v;
         }},
        {"other_slot_cooldown", 2,
         [=](WorldState& w, NanosecondI64 v) {
             AgentSlots& s = agent(w).slots;
             s.cooldown_remaining[otherSlot(s.current)] = v;
         }},
        {"current_slot_reload", 1,
         [=](WorldState& w, NanosecondI64 v) {
             AgentSlots& s = agent(w).slots;
             s.magazine_reload_remaining[s.current] = v;
         }},
        {"other_slot_reload", 2,
         [=](WorldState& w, NanosecondI64 v) {
             AgentSlots& s = agent(w).slots;
             s.magazine_reload_remaining[otherSlot(s.current)] = v;
         }},
        {"arm_cooldown", 1,
         [=](WorldState& w, NanosecondI64 v) { agent(w).arm.cooldown_remaining = v; }},
        {"arm_refill", 1,
         [=](WorldState& w, NanosecondI64 v) { agent(w).arm.refill_remaining_ns = v; }},
        {"grapple", 1, [=](WorldState& w, NanosecondI64 v) { agent(w).grapple.remaining_ns = v; }},
        {"melee_swing", 1,
         [=](WorldState& w, NanosecondI64 v) { agent(w).melee.swing_remaining_ns = v; }},
        {"melee_cooldown", 1,
         [=](WorldState& w, NanosecondI64 v) { agent(w).melee.cooldown_remaining = v; }},
        {"mine_arm", 1,
         [](WorldState& w, NanosecondI64 v) { w.deployables[0].live.mine_arm_remaining_ns = v; }},
        {"turret_fire", 1,
         [](WorldState& w, NanosecondI64 v) {
             w.deployables[1].live.fire_cooldown_remaining_ns = v;
         }},
        {"flag_return", 1,
         [](WorldState& w, NanosecondI64 v) { w.flags[0].live.return_remaining_ns = v; }},
    };
}

/// \brief Every listed countdown of every agent, deployable and flag of `w`: `full` for k = 1,
///   `half` for the half-rate slots (every slot other than current).
void setEvery(WorldState& w, NanosecondI64 full, NanosecondI64 half) {
    for (PlayerState& a : w.agents) {
        AgentLive& l = a.live;
        l.body.jump_cooldown_remaining = full;
        l.vitals.spawn_hold_remaining_ns = full;
        l.vitals.overcharge_remaining_ns = full;
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            NanosecondI64 const v = i == l.slots.current ? full : half;
            l.slots.cooldown_remaining[i] = v;
            l.slots.magazine_reload_remaining[i] = v;
        }
        l.arm.cooldown_remaining = full;
        l.arm.refill_remaining_ns = full;
        l.grapple.remaining_ns = full;
        l.melee.swing_remaining_ns = full;
        l.melee.cooldown_remaining = full;
    }
    for (DeployableState& d : w.deployables) {
        d.live.mine_arm_remaining_ns = full;
        d.live.fire_cooldown_remaining_ns = full;
    }
    for (FlagState& f : w.flags) f.live.return_remaining_ns = full;
}

/// \brief Expects `s` written with `m | k_expiry_ticks` for `owner` to decode to `s` (viewedBy
///   `owner` with k_per_viewer), compared serialized without either bit.
void expectRoundTrip(WorldState const& s, SnapshotSections m, Owner owner) {
    SnapshotSections got_sections = SnapshotSections::k_agents_only;
    WorldState const got =
        deserializeWorldState(serializeWorldState(s, m | k_xt, nullptr, owner), &got_sections);
    WorldState const want = hasSection(m, k_pv) ? viewedBy(s, owner) : s;
    EXPECT_EQ(serializeWorldState(got, plainOf(m)), serializeWorldState(want, plainOf(m)));
    EXPECT_EQ(got_sections, m | k_xt);
}

/// \brief The little-endian i64 `v`.
Bytes le64(std::int64_t v) {
    Bytes out(8);
    for (std::size_t i = 0; i < 8; ++i) {
        out[i] = static_cast<std::byte>((static_cast<std::uint64_t>(v) >> (8 * i)) & 0xffU);
    }
    return out;
}

/// \brief How often the little-endian i64 `v` occurs in `bytes`.
std::size_t countI64(Bytes const& bytes, std::int64_t v) {
    Bytes const pat = le64(v);
    std::size_t n = 0;
    for (std::size_t i = 0; i + 8 <= bytes.size(); ++i) {
        if (std::memcmp(bytes.data() + i, pat.data(), 8) == 0) ++n;
    }
    return n;
}

/// \brief Replaces the one little-endian i64 `from` in `bytes` with `to`.
void patchI64(Bytes& bytes, std::int64_t from, std::int64_t to) {
    ASSERT_EQ(countI64(bytes, from), 1U) << "the field to patch is not unique";
    Bytes const pat = le64(from);
    Bytes const rep = le64(to);
    for (std::size_t i = 0; i + 8 <= bytes.size(); ++i) {
        if (std::memcmp(bytes.data() + i, pat.data(), 8) == 0) {
            std::memcpy(bytes.data() + i, rep.data(), 8);
            return;
        }
    }
}

/// \brief The record section a Countdown lives in, and the index of its element.
std::pair<std::size_t, std::size_t> recordOf(Countdown const& c) {
    std::string const name = c.name;
    if (name == "mine_arm") return {k_deps, 0};
    if (name == "turret_fire") return {k_deps, 1};
    if (name == "flag_return") return {k_flags, 0};
    return {k_agents, 0};
}

// --- Round trips ---

TEST(ExpiryTicksTest, EveryCountdownZeroRoundTripsAndWritesTheSameRecords) {
    WorldState const s = baseWorld(k_t0);
    for (MaskCase const& c : maskCases()) {
        expectRoundTrip(s, c.mask, c.owner);
        SnapshotRecords const with = snapshotRecords(s, c.mask | k_xt, nullptr, c.owner);
        SnapshotRecords const without = snapshotRecords(s, c.mask, nullptr, c.owner);
        EXPECT_EQ(with.sections, without.sections) << static_cast<int>(c.mask);
    }
}

TEST(ExpiryTicksTest, EachCountdownAloneRoundTrips) {
    for (std::uint8_t const current : {std::uint8_t{0}, std::uint8_t{5}}) {
        for (Countdown const& cd : countdowns()) {
            WorldState s = baseWorld(k_t0, current);
            cd.set(s, 123'457 * ns);
            for (MaskCase const& c : maskCases()) {
                SCOPED_TRACE(::testing::Message() << cd.name << " current " << int{current}
                                                  << " mask " << static_cast<int>(c.mask));
                expectRoundTrip(s, c.mask, c.owner);
            }
        }
    }
}

TEST(ExpiryTicksTest, EveryCountdownRunningRoundTripsAtBothCurrentSlots) {
    for (std::uint8_t const current : {std::uint8_t{0}, std::uint8_t{5}}) {
        WorldState s = baseWorld(k_t0, current);
        setEvery(s, 250'000'003 * ns, 170'000'001 * ns);
        for (MaskCase const& c : maskCases()) {
            SCOPED_TRACE(::testing::Message()
                         << "current " << int{current} << " mask " << static_cast<int>(c.mask));
            expectRoundTrip(s, c.mask, c.owner);
        }
    }
}

TEST(ExpiryTicksTest, RunningCountdownsRoundTripAtTickZero) {
    WorldState s = baseWorld(0);
    setEvery(s, 90'000'000 * ns, 40'000'007 * ns);
    for (MaskCase const& c : maskCases()) expectRoundTrip(s, c.mask, c.owner);
}

TEST(ExpiryTicksTest, OneNanosecondIsWrittenAsTPlusKAndRoundTrips) {
    for (Countdown const& cd : countdowns()) {
        SCOPED_TRACE(cd.name);
        WorldState s = baseWorld(k_t0);
        cd.set(s, 1 * ns);
        for (MaskCase const& c : maskCases()) expectRoundTrip(s, c.mask, c.owner);
        auto const [sec, idx] = recordOf(cd);
        SnapshotRecords const r = snapshotRecords(s, k_full | k_xt);
        EXPECT_EQ(countI64(r.sections[sec][idx].bytes, k_t0 + cd.k), 1U);
    }
}

TEST(ExpiryTicksTest, ChangingCurrentChangesTheAgentRecordAndBothRoundTrip) {
    WorldState s0 = baseWorld(k_t0, 0);
    WorldState s5 = baseWorld(k_t0, 5);
    setEvery(s0, 0 * ns, 0 * ns);
    setEvery(s5, 0 * ns, 0 * ns);
    for (WorldState* w : {&s0, &s5}) {
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            w->agents[0].live.slots.cooldown_remaining[i] = 60'000'000 * ns;
        }
    }
    EXPECT_NE(snapshotRecords(s0, k_full | k_xt).sections[k_agents][0],
              snapshotRecords(s5, k_full | k_xt).sections[k_agents][0]);
    expectRoundTrip(s0, k_full, std::nullopt);
    expectRoundTrip(s5, k_full, std::nullopt);
}

TEST(ExpiryTicksTest, CountUpTimersAndProjectilesAreWrittenAsWithoutTheBit) {
    WorldState s = baseWorld(k_t0);
    for (PlayerState& a : s.agents) {
        a.live.arm.charge_ns = 120'000'000 * ns;
        a.live.slots.spin_ns = 80'000'000 * ns;
        a.live.look.laser_warmup_ns = 30'000'000 * ns;
    }
    ProjectileState shot;
    shot.spawn.id = (1ULL << 32) | 5;
    shot.spawn.owner = 1;
    shot.live.position = Vec3Point<ExactLength>{2000 * mm, 10 * mm, 3000 * mm};
    shot.live.prev_position = Vec3Point<ExactLength>{1990 * mm, 10 * mm, 3050 * mm};
    s.projectiles.push_back(shot);
    for (MaskCase const& c : maskCases()) {
        SnapshotRecords const with = snapshotRecords(s, c.mask | k_xt, nullptr, c.owner);
        SnapshotRecords const without = snapshotRecords(s, c.mask, nullptr, c.owner);
        EXPECT_EQ(with.sections, without.sections) << static_cast<int>(c.mask);
        expectRoundTrip(s, c.mask, c.owner);
    }
}

TEST(ExpiryTicksTest, OwnerAgentRecordCarriesExpiryTicks) {
    WorldState s = baseWorld(k_t0);
    setEvery(s, 200'000'000 * ns, 100'000'000 * ns);
    for (std::uint64_t const id : {1U, 2U}) {
        std::optional<SnapshotRecord> const rec = ownerAgentRecord(s, k_full | k_xt, id);
        ASSERT_TRUE(rec.has_value());
        SnapshotRecords const r = snapshotRecords(s, k_full | k_pv | k_xt, nullptr, id);
        EXPECT_EQ(rec->bytes, r.sections[k_agents][id - 1].bytes);
    }
}

// --- Constant while running ---

/// \brief S at tick t with every listed countdown at least 10 ticks, and S' at t + n dt with
///   each k = 1 countdown n dt lower and each half-rate one n dt / 2 lower.
struct RunningPair {
    WorldState s;
    WorldState s_later;
};

RunningPair runningPair(int n, std::uint8_t current, bool idle) {
    NanosecondI64 const full = idle ? std::int64_t{0} * ns : (25 * k_test_tick_ns + 3) * ns;
    NanosecondI64 const half = idle ? std::int64_t{0} * ns : (12 * k_test_tick_ns + 1) * ns;
    NanosecondI64 const step = (n * k_test_tick_ns) * ns;
    NanosecondI64 const half_step = (n * k_test_tick_ns / 2) * ns;
    RunningPair p{baseWorld(k_t0, current), baseWorld(k_t0 + n * k_test_tick_ns, current)};
    setEvery(p.s, full, half);
    setEvery(p.s_later, idle ? full : full - step, idle ? half : half - half_step);
    return p;
}

void expectSameRecords(SnapshotRecords const& a, SnapshotRecords const& b) {
    for (std::size_t const sec : {k_agents, k_deps, k_flags}) {
        EXPECT_EQ(a.sections[sec], b.sections[sec]) << "section " << sec;
    }
}

TEST(ExpiryTicksConstantTest, RunningCountdownsKeepEveryRecordConstant) {
    for (int const n : {1, 7}) {
        for (std::uint8_t const current : {std::uint8_t{0}, std::uint8_t{5}}) {
            RunningPair const p = runningPair(n, current, false);
            for (MaskCase const& c : maskCases()) {
                SCOPED_TRACE(::testing::Message() << "n " << n << " current " << int{current}
                                                  << " mask " << static_cast<int>(c.mask));
                expectSameRecords(snapshotRecords(p.s, c.mask | k_xt, nullptr, c.owner),
                                  snapshotRecords(p.s_later, c.mask | k_xt, nullptr, c.owner));
                if (c.owner) {
                    EXPECT_EQ(ownerAgentRecord(p.s, plainOf(c.mask) | k_xt, *c.owner),
                              ownerAgentRecord(p.s_later, plainOf(c.mask) | k_xt, *c.owner));
                }
            }
        }
    }
}

TEST(ExpiryTicksConstantTest, WithoutTheBitRunningCountdownsChangeEveryRecord) {
    for (int const n : {1, 7}) {
        RunningPair const p = runningPair(n, 0, false);
        for (MaskCase const& c : maskCases()) {
            SnapshotRecords const a = snapshotRecords(p.s, c.mask, nullptr, c.owner);
            SnapshotRecords const b = snapshotRecords(p.s_later, c.mask, nullptr, c.owner);
            for (std::size_t const sec : {k_agents, k_deps, k_flags}) {
                ASSERT_EQ(a.sections[sec].size(), b.sections[sec].size());
                for (std::size_t i = 0; i < a.sections[sec].size(); ++i) {
                    EXPECT_NE(a.sections[sec][i], b.sections[sec][i])
                        << "n " << n << " mask " << static_cast<int>(c.mask) << " section " << sec
                        << " record " << i;
                }
            }
        }
    }
}

TEST(ExpiryTicksConstantTest, IdleCountdownsKeepEveryRecordConstant) {
    for (int const n : {1, 7}) {
        RunningPair const p = runningPair(n, 0, true);
        for (MaskCase const& c : maskCases()) {
            expectSameRecords(snapshotRecords(p.s, c.mask | k_xt, nullptr, c.owner),
                              snapshotRecords(p.s_later, c.mask | k_xt, nullptr, c.owner));
        }
    }
}

// --- Malformed ---

TEST(ExpiryTicksMalformedTest, ValidEncodingsDecode) {
    WorldState s = baseWorld(k_t0);
    setEvery(s, 50'000'000 * ns, 20'000'000 * ns);
    EXPECT_NO_THROW((void)deserializeWorldState(serializeWorldState(s, k_full | k_xt)));
}

TEST(ExpiryTicksMalformedTest, NegativeTickWithTheBitThrows) {
    SnapshotRecords r = snapshotRecords(baseWorld(k_t0), k_full | k_xt);
    patchI64(r.head, k_t0, -1);
    EXPECT_THROW((void)deserializeWorldState(joinSnapshotRecords(r)), std::runtime_error);
}

/// \brief For each listed countdown at `v`, its written value patched to `to(written)` throws.
void expectPatchedCountdownThrows(std::int64_t v, std::function<std::int64_t(std::int64_t)> to) {
    for (Countdown const& cd : countdowns()) {
        SCOPED_TRACE(cd.name);
        WorldState s = baseWorld(k_t0);
        cd.set(s, v * ns);
        SnapshotRecords r = snapshotRecords(s, k_full | k_xt);
        auto const [sec, idx] = recordOf(cd);
        std::int64_t const written = k_t0 + cd.k * v;
        patchI64(r.sections[sec][idx].bytes, written, to(written));
        EXPECT_THROW((void)deserializeWorldState(joinSnapshotRecords(r)), std::runtime_error);
    }
}

TEST(ExpiryTicksMalformedTest, ACountdownWrittenAsTThrows) {
    expectPatchedCountdownThrows(123'457, [](std::int64_t) { return k_t0; });
}

TEST(ExpiryTicksMalformedTest, ACountdownWrittenAsOneThrows) {
    static_assert(k_t0 > 1);
    expectPatchedCountdownThrows(123'457, [](std::int64_t) { return std::int64_t{1}; });
}

TEST(ExpiryTicksMalformedTest, AHalfRateCountdownAnOddDistanceFromTThrows) {
    for (char const* field : {"other_slot_cooldown", "other_slot_reload"}) {
        for (Countdown const& cd : countdowns()) {
            if (std::string(cd.name) != field) continue;
            WorldState s = baseWorld(k_t0);
            cd.set(s, 123'457 * ns);
            SnapshotRecords r = snapshotRecords(s, k_full | k_xt);
            patchI64(r.sections[k_agents][0].bytes, k_t0 + 2 * 123'457, k_t0 + 3);
            EXPECT_THROW((void)deserializeWorldState(joinSnapshotRecords(r)), std::runtime_error)
                << field;
        }
    }
}

}  // namespace
}  // namespace unbound
