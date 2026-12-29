/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <algorithm>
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
#include "src/unbound/sync/agent_entry.hpp"
#include "src/unbound/sync/agent_fields.hpp"
#include "src/unbound/sync/agent_model.hpp"
#include "src/unbound/sync/agent_walk.hpp"
#include "src/unbound/sync/range_coder.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "unbound/state/rope.hpp"

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;
using Head = std::optional<SnapshotHead>;
using Rng = std::mt19937_64;
using S = SnapshotSections;

constexpr std::int64_t k_lowest = std::numeric_limits<std::int64_t>::min();
constexpr std::int64_t k_highest = std::numeric_limits<std::int64_t>::max();
constexpr std::size_t k_max_record = 65536;

/// The sections of the network's records, a Welcome's and the delay stream's.
S drawSections(Rng& rng) {
    constexpr std::array<S, 3> k_sections = {S::k_per_viewer | S::k_expiry_ticks,
                                             S::k_per_viewer | S::k_expiry_ticks | S::k_loadouts,
                                             S::k_loadouts};
    return k_sections.at(rng() % k_sections.size());
}

/// A tick of play, or one at either end of the 64 bits.
std::int64_t drawTick(Rng& rng) {
    constexpr std::array<std::int64_t, 5> k_ticks = {k_lowest, k_lowest + 1, 0, k_highest - 1,
                                                     k_highest};
    if (rng() % 3 == 0) return k_ticks.at(rng() % k_ticks.size());
    return static_cast<std::int64_t>(rng() % 100) * 10'000'000;
}

/// Fields as readAgentFields gives them: small, any or the outermost values of their width.
AgentFields drawFields(S sections, Rng& rng) {
    AgentFields fields;
    for (AgentFieldRow const& row : k_agent_fields) {
        std::int64_t& value = fields[row.field];
        std::uint64_t const top = std::uint64_t{1} << (8 * row.width - 1);
        std::array<std::uint64_t, 6> const values = {0, 1, top, top - 1, rng(), rng() >> 50};
        value = signExtended(values.at(rng() % values.size()), row.width);
        if (row.flag) value = static_cast<std::int64_t>(rng() % 2);
        if (row.field == AgentField::k_held) value = static_cast<std::int64_t>(rng() % (1U << 11));
        if (row.field == AgentField::k_pivot_count)
            value = static_cast<std::int64_t>(rng() % (k_rope_max_pivots + 1U));
        if (!isAgentFieldPresent(row.presence, sections, fields))
            value = row.field == AgentField::k_form ? 1 : 0;
    }
    return fields;
}

Bytes recordOf(S sections, AgentFields const& fields) {
    Bytes record;
    appendAgentRecord(record, sections, fields);
    return record;
}

/// `bytes` in an allocation of exactly their size, so that a sanitizer sees a read outside.
Bytes exact(std::span<std::byte const> bytes) { return {bytes.begin(), bytes.end()}; }

Bytes drawBytes(Rng& rng, std::size_t most) {
    Bytes bytes(rng() % (most + 1));
    for (std::byte& b : bytes) b = static_cast<std::byte>(rng() & 0xFF);
    return bytes;
}

/// What a body is coded against.
struct Context {
    std::optional<Bytes> base;
    Head base_head;
    Head target_head;
};

/// A base of extreme values and heads of extreme ticks; now and then one of them is missing or the
/// base does not cut.
Context drawContext(S sections, Rng& rng) {
    Context context{.base = recordOf(sections, drawFields(sections, rng)),
                    .base_head = SnapshotHead{.sections = sections, .tick_ns = drawTick(rng)},
                    .target_head = SnapshotHead{.sections = sections, .tick_ns = drawTick(rng)}};
    switch (rng() % 16) {
        case 0:
            context.base.reset();
            break;
        case 1:
            context.base_head.reset();
            break;
        case 2:
            context.target_head.reset();
            break;
        case 3:
            context.base = drawBytes(rng, 60);
            break;
        default:
            break;
    }
    return context;
}

/// \brief Reads one body and returns the record, or nullopt when it throws std::runtime_error.
/// \detail Any other exception fails the test; after a return `pos` and the record keep their
///   limits.
std::optional<Bytes> tryRead(Bytes const& bytes, Context const& context, std::size_t max_bytes) {
    std::optional<std::span<std::byte const>> base;
    if (context.base.has_value()) base = *context.base;
    std::size_t pos = 0;
    try {
        Bytes record =
            readAgentBody(bytes, pos, base, max_bytes, context.base_head, context.target_head);
        EXPECT_LE(pos, bytes.size());
        EXPECT_LE(record.size(), max_bytes);
        return record;
    } catch (std::runtime_error const&) {
        return std::nullopt;
    }
}

/// A limit above, near or far below a record's length.
std::size_t drawLimit(Rng& rng) {
    constexpr std::array<std::size_t, 5> k_limits = {0, 40, 300, k_max_agent_record_bytes,
                                                     k_max_record};
    return k_limits.at(rng() % k_limits.size());
}

TEST(AgentEntryFuzzTest, RandomBytesReturnARecordInTheLimitsOrThrow) {
    Rng rng(1);
    int returned = 0;
    for (int i = 0; i < 80'000; ++i) {
        Context const context = drawContext(drawSections(rng), rng);
        Bytes const bytes = exact(drawBytes(rng, 200));
        if (tryRead(bytes, context, drawLimit(rng)).has_value()) ++returned;
    }
    EXPECT_GT(returned, 0);
}

TEST(AgentEntryFuzzTest, AlteredBodiesReturnARecordInTheLimitsOrThrow) {
    Rng rng(2);
    int returned = 0;
    for (int i = 0; i < 80'000; ++i) {
        S const sections = drawSections(rng);
        Context context = drawContext(sections, rng);
        Bytes const target =
            rng() % 8 == 0 ? drawBytes(rng, 100) : recordOf(sections, drawFields(sections, rng));
        std::optional<std::span<std::byte const>> base;
        if (context.base.has_value()) base = *context.base;
        Bytes body;
        appendAgentBody(body, base, target, context.base_head, context.target_head);
        ASSERT_EQ(tryRead(exact(body), context, k_max_record), target) << i;

        switch (rng() % 4) {
            case 0:
                for (std::uint64_t flips = 1 + rng() % 8; flips > 0; --flips)
                    body.at(rng() % body.size()) ^= std::byte{1} << (rng() % 8);
                break;
            case 1:
                body.resize(rng() % body.size());
                break;
            case 2:
                context.base = recordOf(sections, drawFields(sections, rng));
                break;
            default: {
                Context const other = drawContext(drawSections(rng), rng);
                context.base_head = other.base_head;
                context.target_head = other.target_head;
                break;
            }
        }
        if (tryRead(exact(body), context, drawLimit(rng)).has_value()) ++returned;
    }
    EXPECT_GT(returned, 0);
}

/// Decodes a string with the shipped table.
struct StringCoder {
    static constexpr bool k_decodes = true;
    RangeDecoder decoder;
    bool bit(std::size_t node, bool /*value*/) {
        return decoder.bit(shippedAgentModel().p0.at(node));
    }
    std::uint64_t raw(unsigned count, std::uint64_t /*value*/) { return decoder.raw(count); }
};

/// Returns even coin tosses, so that rare paths are as likely as usual ones.
struct CoinCoder {
    static constexpr bool k_decodes = true;
    Rng& rng;
    bool bit(std::size_t node, bool /*value*/) {
        EXPECT_LT(node, k_agent_model_nodes);
        return rng() % 2 != 0;
    }
    std::uint64_t raw(unsigned count, std::uint64_t /*value*/) {
        return count == 0 ? 0 : rng() >> (64 - count);
    }
};

/// Walks with a decoding `coder`; true when it returned fields, which must survive their record.
template <class Coder>
bool walkReturnsRecordFields(Coder coder, Rng& rng) {
    S const base_sections = drawSections(rng);
    S const sections = drawSections(rng);
    AgentHeads const heads{.base = {.sections = base_sections, .tick_ns = drawTick(rng)},
                           .target = {.sections = sections, .tick_ns = drawTick(rng)}};
    AgentFields const base = rng() % 8 == 0 ? AgentFields{} : drawFields(base_sections, rng);
    AgentFields target;
    try {
        walkAgent(coder, base, target, heads);
    } catch (std::runtime_error const&) {
        return false;
    }
    EXPECT_EQ(readAgentFields(sections, recordOf(sections, target)), target);
    return true;
}

TEST(WalkAgentFuzzTest, WhateverADecoderReadsMakesTheFieldsOfARecordOrThrows) {
    Rng rng(3);
    int from_strings = 0;
    int from_coins = 0;
    for (int i = 0; i < 40'000; ++i) {
        Bytes const bytes = exact(drawBytes(rng, 200));
        if (walkReturnsRecordFields(StringCoder{.decoder = RangeDecoder(bytes)}, rng))
            ++from_strings;
        if (walkReturnsRecordFields(CoinCoder{.rng = rng}, rng)) ++from_coins;
    }
    EXPECT_GT(from_strings, 0);
    EXPECT_GT(from_coins, 0);
}

}  // namespace
}  // namespace unbound
