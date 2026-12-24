/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/sync/agent_fields.hpp"
#include "src/unbound/sync/agent_model.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "tools/entry_tables/corpus.hpp"

// Trains the probability table of the agent entry coding and measures the entries it makes.
namespace unbound::entry_tables {

/// \brief The sections of the network's agent records.
inline constexpr SnapshotSections k_network_sections =
    SnapshotSections::k_per_viewer | SnapshotSections::k_expiry_ticks;

/// \brief One agent in two frames of a corpus; `base` and `target` point into it.
struct CorpusPair {
    AgentFields const* base = nullptr;
    AgentFields const* target = nullptr;
    std::int64_t base_tick_ns = 0;
    std::int64_t target_tick_ns = 0;
};

/// \brief Every agent of every frame, in order, that is also in a frame before it whose tick is
///   exactly `base_age_ns` earlier (the nearest such frame). Pure.
/// \pre base_age_ns >= 0.
[[nodiscard]] std::vector<CorpusPair> corpusPairs(std::span<CorpusFrame const> corpus,
                                                  std::int64_t base_age_ns);

/// \brief The record of `agent` with `sections`: in public form (k_form 0) unless `owner` or
///   without k_per_viewer.
/// \detail The countdowns stay the numbers `agent` holds, whether or not `sections` has
///   k_expiry_ticks.
/// \pre `agent` keeps the preconditions of appendAgentRecord but for k_form.
[[nodiscard]] std::vector<std::byte> agentRecordBytes(AgentFields agent, SnapshotSections sections,
                                                      bool owner);

/// \brief The model trained on `corpora`. Pure; the order of the corpora does not matter.
/// \detail Counts the k_same node over the corpusPairs of base ages 100, 150 and 200 ms, each once
///   in public and once in owner form with k_network_sections, and every node walkAgent passes
///   for those whose two records differ. From the counts n0, n1 of a node, and F0, F1 of the same
///   node over all contexts of its family, in integers: q = 4096 (F0 + a0) / (F0 + F1 + a0 + a1)
///   with (a0, a1) = (1, 1) for a tree node and (63, 1) for any other;
///   p0 = (4096 n0 + 16 q) / (n0 + n1 + 16), clamped to the bounds of AgentModel. The k_raw node
///   is k_agent_p0_max.
[[nodiscard]] AgentModel trainAgentModel(std::span<std::vector<CorpusFrame> const> corpora);

/// \brief The text of agent_model_data.inc for `model`: one whole line that is a `//` comment, then
///   every p0 in node order, each followed by a comma.
[[nodiscard]] std::string modelSource(AgentModel const& model);

/// \brief The mean bytes of a public network entry, key varint included, with every base
///   `base_age_ns` old. Unchanged entries count; agents missing from the older frame do not.
///   0 when `corpus` has no such pair.
[[nodiscard]] double meanEntryBytes(std::span<CorpusFrame const> corpus, AgentModel const& model,
                                    std::int64_t base_age_ns);

}  // namespace unbound::entry_tables
