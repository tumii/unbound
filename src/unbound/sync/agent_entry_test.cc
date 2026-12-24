/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/agent_entry.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/agent_fields.hpp"
#include "src/unbound/sync/agent_model.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rope.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;
using F = AgentField;
using Head = std::optional<SnapshotHead>;
using S = SnapshotSections;

constexpr S k_net = S::k_per_viewer | S::k_expiry_ticks;
/// The delay stream's agent records: loadouts, no form byte, countdowns as remaining times.
constexpr S k_stream = S::k_loadouts;
constexpr std::int64_t k_second = 1'000'000'000;
/// The most bytes a record that is stored whole takes beyond its own.
constexpr std::size_t k_stored_overhead = 6;

/// A record and the head of the snapshot it is in.
struct Side {
    Bytes record;
    Head head;
};

/// The body of `target` against `base` (null: no base record).
Bytes bodyOf(Side const* base, Side const& target, AgentModel const& model = shippedAgentModel()) {
    std::optional<std::span<std::byte const>> base_record;
    if (base != nullptr) base_record = base->record;
    Bytes body;
    appendAgentBody(body, base_record, target.record, base != nullptr ? base->head : std::nullopt,
                    target.head, model);
    return body;
}

/// `bytes` read as one body from `pos` on, with the arguments its encoder had.
Bytes readBody(std::span<std::byte const> bytes, std::size_t& pos, Side const* base,
               Head const& target_head, std::size_t max_bytes,
               AgentModel const& model = shippedAgentModel()) {
    std::optional<std::span<std::byte const>> base_record;
    if (base != nullptr) base_record = base->record;
    return readAgentBody(bytes, pos, base_record, max_bytes,
                         base != nullptr ? base->head : std::nullopt, target_head, model);
}

/// Reads the body of `target` against `base` back, whatever follows it, and returns its length.
std::size_t expectRoundTrip(Side const* base, Side const& target,
                            AgentModel const& model = shippedAgentModel()) {
    Bytes const body = bodyOf(base, target, model);
    for (std::byte const after : {std::byte{0}, std::byte{0xFF}}) {
        Bytes bytes = body;
        bytes.insert(bytes.end(), 8, after);
        std::size_t pos = 0;
        EXPECT_EQ(readBody(bytes, pos, base, target.head, target.record.size(), model),
                  target.record);
        EXPECT_EQ(pos, body.size());
    }
    return body.size();
}

Side side(S sections, std::int64_t tick_ns, AgentFields const& fields) {
    Side made{.record = {}, .head = SnapshotHead{.sections = sections, .tick_ns = tick_ns}};
    appendAgentRecord(made.record, sections, fields);
    return made;
}

/// \brief An agent whose every field has a value of its own.
/// \detail With `flags` every flag is set and both pivots are there, else no flag and no pivot.
AgentFields sampleFields(bool flags, bool owner) {
    AgentFields fields;
    for (std::size_t i = 0; i < k_agent_field_count; ++i) {
        AgentFieldRow const& row = k_agent_fields.at(i);
        fields[row.field] = row.flag ? (flags ? 1 : 0) : signExtended(37 * i * i + 11, row.width);
    }
    fields[F::k_form] = owner ? 1 : 0;
    fields[F::k_held] = 0b101'0101'0101;
    fields[F::k_pivot_count] = flags ? k_rope_max_pivots : 0;
    fields[F::k_current_slot] = 2;
    return fields;
}

/// The other values the field alone test gives `f`, whose value is `value`.
std::vector<std::int64_t> otherValues(AgentFieldRow const& row, std::int64_t value) {
    std::vector<std::int64_t> values;
    if (row.flag) {
        values = {1 - value};
    } else if (row.field == F::k_held) {
        for (unsigned bit = 0; bit < k_agent_held_bits; ++bit)
            values.push_back(value ^ (std::int64_t{1} << bit));
        values.push_back(0);
        values.push_back((1 << k_agent_held_bits) - 1);
    } else if (row.field == F::k_pivot_count) {
        for (int n = 0; n <= k_rope_max_pivots; ++n)
            if (n != value) values.push_back(n);
    } else {
        std::uint64_t const top = std::uint64_t{1} << (8 * row.width - 1);
        values = {value + 1, value - 1, signExtended(top, row.width),
                  signExtended(top - 1, row.width)};
    }
    return values;
}

// ---- round trips ----

TEST(AgentEntryTest, EachFieldChangedAloneRoundTripsInFewerBytesThanTheRecord) {
    for (S const sections : {k_net, k_net | S::k_loadouts, k_stream}) {
        for (bool const flags : {false, true}) {
            for (bool const owner : {false, true}) {
                if (!owner && !hasSection(sections, S::k_per_viewer)) continue;
                AgentFields const base = sampleFields(flags, owner);
                Side const base_side = side(sections, k_second, base);
                for (AgentFieldRow const& row : k_agent_fields) {
                    if (!isAgentFieldPresent(row.presence, sections, base)) continue;
                    for (std::int64_t const value : otherValues(row, base[row.field])) {
                        if (value == base[row.field]) continue;
                        SCOPED_TRACE(row.name);
                        SCOPED_TRACE(value);
                        AgentFields target = base;
                        target[row.field] = value;
                        Side const target_side = side(sections, k_second + 150'000'000, target);
                        ASSERT_NE(target_side.record, base_side.record);
                        EXPECT_LT(expectRoundTrip(&base_side, target_side),
                                  target_side.record.size());
                    }
                }
            }
        }
    }
}

/// Agents 1 (firing) and 2 (moving) stepped on the flat map: the world after each tick.
std::vector<WorldState> steppedWorlds(int ticks) {
    GameMap const map = makeFlatMap();
    WorldState w;
    w.agents.push_back(makeAgent(0.0, 3000.0, 1));
    w.agents.push_back(makeAgent(4000.0, 3500.0, 2));
    std::vector<WorldState> worlds = {w};
    for (int t = 1; t <= ticks; ++t) {
        WorldInput in;
        in.agent_inputs.push_back(egoInput(t));
        in.agent_inputs.push_back(botInput(t));
        w = stepWorld(w, in, map);
        worlds.push_back(w);
    }
    return worlds;
}

/// The two agents of `w` as a snapshot with `sections` for `owner` holds them.
std::vector<Side> sidesOf(WorldState const& w, S sections, std::uint64_t owner) {
    SnapshotRecords const records = snapshotRecords(w, sections, nullptr, owner);
    std::vector<Side> sides;
    for (SnapshotRecord const& r :
         records.sections[static_cast<std::size_t>(RecordSection::k_agents)])
        sides.push_back({.record = r.bytes, .head = readSnapshotHead(records.head)});
    return sides;
}

TEST(AgentEntryTest, SteppedAgentsRoundTripOverEveryBaseAgeAndForm) {
    std::vector<WorldState> const worlds = steppedWorlds(230);
    for (std::size_t const target_tick : {205U, 212U, 219U, 225U}) {
        for (int const age : {0, 1, 5, 200, -5}) {
            for (std::int64_t const off_tick_ns : {std::int64_t{0}, std::int64_t{3'333'333}}) {
                SCOPED_TRACE(age);
                SCOPED_TRACE(off_tick_ns);
                WorldState target = worlds.at(target_tick);
                target.tick = tickFromNanos(toNanos(target.tick) + off_tick_ns);
                WorldState const& base =
                    worlds.at(static_cast<std::size_t>(static_cast<int>(target_tick) - age));
                for (S const sections : {k_net, k_stream}) {
                    for (std::uint64_t const base_owner : {1U, 2U}) {
                        for (std::uint64_t const target_owner : {1U, 2U}) {
                            std::vector<Side> const from = sidesOf(base, sections, base_owner);
                            std::vector<Side> const to = sidesOf(target, sections, target_owner);
                            for (std::size_t i = 0; i < to.size(); ++i)
                                EXPECT_LT(expectRoundTrip(&from.at(i), to.at(i)),
                                          to.at(i).record.size());
                        }
                    }
                }
            }
        }
    }
}

TEST(AgentEntryTest, ARecordWithoutABaseRoundTripsByFields) {
    for (WorldState const& w : steppedWorlds(20)) {
        for (S const sections : {k_net, k_stream}) {
            for (Side const& target : sidesOf(w, sections, 1))
                EXPECT_LT(expectRoundTrip(nullptr, target), target.record.size());
        }
    }
}

TEST(AgentEntryTest, ABaseThatDoesNotCutOrAMissingHeadStoresTheRecord) {
    Side const base = side(k_net, k_second, sampleFields(true, false));
    AgentFields fields = sampleFields(true, false);
    fields[F::k_position_x] += 5;
    Side const target = side(k_net, k_second + 150'000'000, fields);
    std::size_t const most = target.record.size() + k_stored_overhead;

    Side uncut = base;
    uncut.record.pop_back();
    EXPECT_LE(expectRoundTrip(&uncut, target), most);

    Side const base_without_head{.record = base.record, .head = std::nullopt};
    Side const target_without_head{.record = target.record, .head = std::nullopt};
    EXPECT_LE(expectRoundTrip(&base_without_head, target), most);
    EXPECT_LE(expectRoundTrip(&base, target_without_head), most);
    EXPECT_LE(expectRoundTrip(&base_without_head, target_without_head), most);
    EXPECT_LE(expectRoundTrip(nullptr, target_without_head), most);
}

TEST(AgentEntryTest, ArbitraryBytesRoundTripInAtMostSixBytesMore) {
    std::mt19937_64 rng(1);
    Side const base = side(k_net, k_second, sampleFields(true, false));
    for (std::size_t const length : {0U, 1U, 65536U}) {
        SCOPED_TRACE(length);
        Side target{.record = {}, .head = base.head};
        for (std::size_t i = 0; i < length; ++i)
            target.record.push_back(static_cast<std::byte>(rng() & 0xFF));
        EXPECT_LE(expectRoundTrip(&base, target), length + k_stored_overhead);
        EXPECT_LE(expectRoundTrip(nullptr, target), length + k_stored_overhead);
    }
}

/// The wire value of a countdown with `left` ns left in a record of `sections` at `tick_ns`.
std::int64_t countdownWire(S sections, std::int64_t tick_ns, std::int64_t left, bool current) {
    if (left == 0 || !hasSection(sections, S::k_expiry_ticks)) return left;
    return tick_ns + (current ? 1 : 2) * left;
}

TEST(AgentEntryTest, CountdownsRoundTripWhateverTheyDidBetweenBaseAndTarget) {
    // None, a whole half tick, the rest of the chaingun's cooldown, another rest, and both sides of
    // the longest time coded in half ticks.
    constexpr std::array<std::int64_t, 8> k_left = {
        0,           10'000'000,      66'666'667,      56'666'667,
        500'000'003, 163'834'999'999, 163'835'000'000, 170'000'000'000};
    for (S const sections : {k_net, k_stream}) {
        for (std::int64_t const elapsed : {std::int64_t{0}, std::int64_t{10'000'000},
                                           std::int64_t{150'000'000}, std::int64_t{3'333'333}}) {
            for (std::int64_t const base_slot : {1, 2}) {
                for (std::int64_t const target_slot : {1, 2}) {
                    for (std::int64_t const base_left : k_left) {
                        for (std::int64_t const target_left : k_left) {
                            auto const with = [&](std::int64_t tick, std::int64_t slot,
                                                  std::int64_t left) {
                                AgentFields fields = sampleFields(true, true);
                                fields[F::k_current_slot] = slot;
                                fields[F::k_jump_cooldown] =
                                    countdownWire(sections, tick, left, true);
                                fields[F::k_arm_refill] = countdownWire(sections, tick, left, true);
                                fields[F::k_cooldown_1] =
                                    countdownWire(sections, tick, left, slot == 1);
                                fields[F::k_reload_1] =
                                    countdownWire(sections, tick, left, slot == 1);
                                return side(sections, tick, fields);
                            };
                            Side const base = with(k_second, base_slot, base_left);
                            Side const target = with(k_second + elapsed, target_slot, target_left);
                            expectRoundTrip(&base, target);
                        }
                    }
                }
            }
        }
    }
}

TEST(AgentEntryTest, CountdownWireValuesNoSimWritesRoundTrip) {
    constexpr std::int64_t k_target_tick = k_second + 150'000'000;
    constexpr std::array<std::int64_t, 8> k_wire = {0,
                                                    -1,
                                                    1,
                                                    k_target_tick - 5,
                                                    k_target_tick + 1,
                                                    k_target_tick + 30'000'001,
                                                    std::numeric_limits<std::int64_t>::min(),
                                                    std::numeric_limits<std::int64_t>::max()};
    constexpr std::array k_countdowns = {F::k_jump_cooldown, F::k_cooldown_1, F::k_cooldown_2,
                                         F::k_reload_1,      F::k_reload_2,   F::k_melee_swing};
    for (S const sections : {k_net, k_stream}) {
        for (F const f : k_countdowns) {
            for (std::int64_t const base_wire : k_wire) {
                for (std::int64_t const target_wire : k_wire) {
                    AgentFields fields = sampleFields(true, true);
                    fields[f] = base_wire;
                    Side const base = side(sections, k_second, fields);
                    fields[f] = target_wire;
                    expectRoundTrip(&base, side(sections, k_target_tick, fields));
                }
            }
        }
    }
}

TEST(AgentEntryTest, UnitVectorsRoundTrip) {
    // Flat ground, z changing its sign, no z, x and y beyond the unit length, no vector.
    constexpr std::array<std::array<std::int64_t, 3>, 10> k_vectors = {{{0, 0, 10'000},
                                                                        {0, 0, -10'000},
                                                                        {6000, 0, 8000},
                                                                        {6000, 0, -8000},
                                                                        {10'000, 0, 0},
                                                                        {9999, 141, 0},
                                                                        {8000, 8000, 0},
                                                                        {-8000, 8000, -5},
                                                                        {32'767, -32'768, 32'767},
                                                                        {0, 0, 0}}};
    auto const with = [](std::int64_t tick, std::array<std::int64_t, 3> const& v, bool on) {
        AgentFields fields = sampleFields(true, false);
        for (F const flag : {F::k_grounded, F::k_jetting, F::k_skiing}) fields[flag] = on ? 1 : 0;
        for (F const x : {F::k_ski_normal_x, F::k_jet_dir_x, F::k_ski_heading_x})
            for (std::size_t axis = 0; axis < 3; ++axis)
                fields[agentFieldAfter(x, axis)] = v.at(axis);
        return side(k_net, tick, fields);
    };
    for (auto const& from : k_vectors) {
        for (auto const& to : k_vectors) {
            for (bool const base_on : {false, true}) {
                for (bool const target_on : {false, true}) {
                    Side const base = with(k_second, from, base_on);
                    expectRoundTrip(&base, with(k_second + 150'000'000, to, target_on));
                }
            }
        }
    }
}

// ---- sizes ----

TEST(AgentEntryTest, ATargetEqualToItsBaseTakesOneByteUnderEveryModel) {
    std::vector<AgentModel> models = {shippedAgentModel()};
    for (std::uint16_t const same : {k_agent_same_p0_min, k_agent_same_p0_max}) {
        AgentModel model;
        model.p0.fill(2048);
        model.p0.at(agentNode(AgentContext::k_same)) = same;
        models.push_back(model);
    }
    Head const head = SnapshotHead{.sections = k_net, .tick_ns = k_second};
    std::vector<Side> const sides = {side(k_net, k_second, sampleFields(true, true)),
                                     side(k_net, k_second, sampleFields(false, false)),
                                     {.record = Bytes(40, std::byte{0xAB}), .head = head},
                                     {.record = {}, .head = head},
                                     {.record = Bytes(40, std::byte{0xAB}), .head = std::nullopt}};
    for (AgentModel const& model : models)
        for (Side const& same : sides) EXPECT_EQ(expectRoundTrip(&same, same, model), 1U);
}

// ---- reading ----

TEST(AgentEntryTest, BodiesBackToBackAreReadInTurn) {
    Side const base = side(k_net, k_second, sampleFields(true, false));
    AgentFields fields = sampleFields(true, false);
    fields[F::k_velocity_x] += 1234;
    Side const moved = side(k_net, k_second + 150'000'000, fields);
    Side const stored{.record = Bytes(40, std::byte{0xAB}), .head = moved.head};

    std::vector<Side const*> const targets = {&moved, &stored, &moved};
    Bytes bytes;
    for (Side const* target : targets) {
        std::size_t const before = bytes.size();
        appendAgentBody(bytes, base.record, target->record, base.head, target->head);
        EXPECT_EQ(Bytes(bytes.begin() + static_cast<std::ptrdiff_t>(before), bytes.end()),
                  bodyOf(&base, *target));
    }
    std::size_t pos = 0;
    for (Side const* target : targets)
        EXPECT_EQ(readBody(bytes, pos, &base, target->head, 65536), target->record);
    EXPECT_EQ(pos, bytes.size());
}

TEST(AgentEntryTest, ARecordLongerThanTheLimitThrows) {
    Side const base = side(k_net, k_second, sampleFields(false, false));
    Side const by_fields = side(k_net, k_second + 150'000'000, sampleFields(true, false));
    Side const stored{.record = Bytes(400, std::byte{0xAB}), .head = by_fields.head};
    for (Side const* target : {&by_fields, &stored, &base}) {
        Bytes const body = bodyOf(&base, *target);
        std::size_t const length = target->record.size();
        std::size_t pos = 0;
        EXPECT_EQ(readBody(body, pos, &base, target->head, length), target->record);
        pos = 0;
        EXPECT_THROW(static_cast<void>(readBody(body, pos, &base, target->head, length - 1)),
                     std::runtime_error);
    }
}

TEST(AgentEntryTest, ABodyByFieldsNeedsTheHeadsAndABaseThatCuts) {
    Side const base = side(k_net, k_second, sampleFields(true, false));
    AgentFields fields = sampleFields(true, false);
    ++fields[F::k_armor];
    Side const target = side(k_net, k_second + 150'000'000, fields);
    Bytes const body = bodyOf(&base, target);
    ASSERT_LT(body.size(), target.record.size());
    auto const read = [&](Side const* with_base, Head const& target_head) {
        std::size_t pos = 0;
        return readBody(body, pos, with_base, target_head, 65536);
    };
    ASSERT_EQ(read(&base, target.head), target.record);

    EXPECT_THROW(static_cast<void>(read(&base, std::nullopt)), std::runtime_error);
    Side const headless{.record = base.record, .head = std::nullopt};
    EXPECT_THROW(static_cast<void>(read(&headless, target.head)), std::runtime_error);
    Side uncut = base;
    uncut.record.pop_back();
    EXPECT_THROW(static_cast<void>(read(&uncut, target.head)), std::runtime_error);
}

TEST(AgentEntryTest, ABodyPastTheEndThrows) {
    Side const base = side(k_net, k_second, sampleFields(true, false));
    std::size_t pos = 0;
    EXPECT_THROW(static_cast<void>(readBody({}, pos, &base, base.head, 65536)), std::runtime_error);
    Side const stored{.record = Bytes(40, std::byte{0xAB}), .head = base.head};
    Bytes const body = bodyOf(&base, stored);
    pos = 0;
    EXPECT_THROW(static_cast<void>(readBody(std::span(body).first(body.size() - 1), pos, &base,
                                            stored.head, 65536)),
                 std::runtime_error);
}

}  // namespace
}  // namespace unbound
