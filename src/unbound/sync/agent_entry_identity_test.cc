/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/sync/agent_entry.hpp"
#include "src/unbound/sync/agent_fields.hpp"
#include "src/unbound/sync/agent_model.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "unbound/state/rope.hpp"

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;
using S = SnapshotSections;

/// Host and client must hold the same table and walk. This constant changes only together with a
/// raised k_snapshot_format_version, once per branch; a version raised for another reason leaves
/// it alone. When it fails without such a change, the coder, the walk or the table changed by
/// mistake, or a compiler or system computes them differently.
constexpr std::uint64_t k_agent_entry_identity = 0x80EFB80928492136ULL;

/// FNV-1a over 64 bits.
struct Fnv {
    std::uint64_t hash = 0xCBF29CE484222325ULL;
    void add(std::uint8_t byte) { hash = (hash ^ byte) * 0x100000001B3ULL; }
};

/// \brief A value isAgentFieldValue accepts for `row`: mostly small, else any bits of its width.
std::int64_t drawValue(AgentFieldRow const& row, std::mt19937_64& rng) {
    std::uint64_t const bits = rng();
    if (row.flag) return static_cast<std::int64_t>(bits % 2);
    if (row.field == AgentField::k_held) return static_cast<std::int64_t>(bits % (1U << 11));
    if (row.field == AgentField::k_pivot_count)
        return static_cast<std::int64_t>(bits % (k_rope_max_pivots + 1U));
    return signExtended(bits % 4 == 0 ? bits : bits >> 52, row.width);
}

/// \brief `base` with about one field in `rarity` drawn anew, as readAgentFields would give it.
AgentFields varied(AgentFields const& base, S sections, std::uint64_t rarity,
                   std::mt19937_64& rng) {
    AgentFields fields = base;
    for (AgentFieldRow const& row : k_agent_fields) {
        std::int64_t const value = drawValue(row, rng);
        if (rng() % rarity == 0) fields[row.field] = value;
        if (!isAgentFieldPresent(row.presence, sections, fields))
            fields[row.field] = row.field == AgentField::k_form ? 1 : 0;
    }
    return fields;
}

Bytes recordOf(S sections, AgentFields const& fields) {
    Bytes record;
    appendAgentRecord(record, sections, fields);
    return record;
}

TEST(AgentEntryIdentityTest, TheTableAndTheBodiesItMakesAreThePinnedOnes) {
    Fnv fnv;
    for (std::uint16_t const p0 : shippedAgentModel().p0) {
        fnv.add(static_cast<std::uint8_t>(p0 & 0xFF));
        fnv.add(static_cast<std::uint8_t>(p0 >> 8));
    }
    constexpr std::array<S, 3> k_sections = {S::k_per_viewer | S::k_expiry_ticks,
                                             S::k_per_viewer | S::k_expiry_ticks | S::k_loadouts,
                                             S::k_loadouts};
    std::mt19937_64 rng(1);
    for (std::size_t i = 0; i < 300; ++i) {
        S const sections = k_sections.at(i % k_sections.size());
        AgentFields const base = varied({}, sections, 1, rng);
        std::uint64_t const rarity = 1 + rng() % 30;
        AgentFields const target = varied(base, sections, rarity, rng);
        SnapshotHead const base_head{.sections = sections, .tick_ns = 1'000'000'000};
        SnapshotHead const target_head{
            .sections = sections,
            .tick_ns = 1'000'000'000 + static_cast<std::int64_t>(i % 21) * 10'000'000};
        Bytes const base_record = recordOf(sections, base);
        Bytes const target_record = recordOf(sections, target);
        Bytes bodies;
        appendAgentBody(bodies, base_record, target_record, base_head, target_head);
        appendAgentBody(bodies, std::nullopt, target_record, std::nullopt, target_head);
        for (std::byte const b : bodies) fnv.add(std::to_integer<std::uint8_t>(b));
    }
    EXPECT_EQ(fnv.hash, k_agent_entry_identity);
}

TEST(ShippedAgentModelTest, KeepsTheModelsInvariantAndFitsTheCache) {
    AgentModel const& model = shippedAgentModel();
    for (std::uint16_t const p0 : model.p0) {
        EXPECT_GE(p0, k_agent_p0_min);
        EXPECT_LE(p0, k_agent_p0_max);
    }
    std::uint16_t const same = model.p0.at(agentNode(AgentContext::k_same));
    EXPECT_GE(same, k_agent_same_p0_min);
    EXPECT_LE(same, k_agent_same_p0_max);
    EXPECT_LE(sizeof(AgentModel), k_agent_model_max_bytes);
}

}  // namespace
}  // namespace unbound
