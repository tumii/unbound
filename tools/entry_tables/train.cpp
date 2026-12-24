/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/entry_tables/train.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <ranges>
#include <span>

#include "src/unbound/sync/agent_entry.hpp"
#include "src/unbound/sync/agent_walk.hpp"
#include "src/unbound/sync/varint.hpp"

namespace unbound::entry_tables {

namespace {

constexpr std::array<std::int64_t, 3> k_training_ages_ns = {100'000'000, 150'000'000, 200'000'000};
/// \brief How many counts a family's mean weighs in a node's probability.
constexpr std::uint64_t k_family_weight = 16;

/// \brief How often a node was 0 and 1.
using Counts = std::array<std::uint64_t, 2>;
using NodeCounts = std::array<Counts, k_agent_model_nodes>;

/// \brief The walk's coder that counts the decisions of an encoder.
struct CountingCoder {
    static constexpr bool k_decodes = false;
    NodeCounts& counts;

    /// \brief Counts `value` at `node` and returns it.
    bool bit(std::size_t node, bool value) {
        ++counts[node][value ? 1 : 0];
        return value;
    }
    /// \brief Returns `value`; raw bits have no node.
    std::uint64_t raw(unsigned /*count*/, std::uint64_t value) { return value; }
};

/// \brief Counts `pair` in one form.
void countPair(CountingCoder& coder, CorpusPair const& pair, bool owner) {
    std::vector<std::byte> const base = agentRecordBytes(*pair.base, k_network_sections, owner);
    std::vector<std::byte> const target = agentRecordBytes(*pair.target, k_network_sections, owner);
    if (coder.bit(agentNode(AgentContext::k_same), base == target)) return;
    std::optional<AgentFields> const base_fields = readAgentFields(k_network_sections, base);
    std::optional<AgentFields> target_fields = readAgentFields(k_network_sections, target);
    walkAgent(coder, base_fields.value(), target_fields.value(),
              {.base = {.sections = k_network_sections, .tick_ns = pair.base_tick_ns},
               .target = {.sections = k_network_sections, .tick_ns = pair.target_tick_ns}});
}

/// \brief The probability of 0 of a node with counts `n` whose family counts `f`, as
///   trainAgentModel documents, before clamping.
std::uint64_t probability(Counts const& n, Counts const& f, bool tree_node) {
    std::uint64_t const zeros = tree_node ? 1 : 63;
    std::uint64_t const q = 4096 * (f[0] + zeros) / (f[0] + f[1] + zeros + 1);
    return (4096 * n[0] + k_family_weight * q) / (n[0] + n[1] + k_family_weight);
}

/// \brief Sets the probabilities of `family`'s nodes in `model` from `counts`.
void trainFamily(AgentModel& model, NodeCounts const& counts, AgentContextFamily const& family) {
    bool const same = family.context == AgentContext::k_same;
    std::uint64_t const low = same ? k_agent_same_p0_min : k_agent_p0_min;
    std::uint64_t const high = same ? k_agent_same_p0_max : k_agent_p0_max;
    for (std::size_t node = 0; node < family.nodes; ++node) {
        Counts sum{};
        for (std::size_t c = 0; c < family.contexts; ++c) {
            Counts const& n = counts[family.first + c * family.nodes + node];
            sum[0] += n[0];
            sum[1] += n[1];
        }
        for (std::size_t c = 0; c < family.contexts; ++c) {
            std::size_t const i = family.first + c * family.nodes + node;
            model.p0[i] = static_cast<std::uint16_t>(
                std::clamp(probability(counts[i], sum, node > 0), low, high));
        }
    }
}

}  // namespace

std::vector<CorpusPair> corpusPairs(std::span<CorpusFrame const> corpus, std::int64_t base_age_ns) {
    std::vector<CorpusPair> pairs;
    for (std::size_t i = 0; i < corpus.size(); ++i) {
        CorpusFrame const& target = corpus[i];
        auto const earlier = corpus.first(i) | std::views::reverse;
        auto const base = std::ranges::find_if(earlier, [&](CorpusFrame const& frame) {
            return static_cast<std::uint64_t>(target.tick_ns) -
                       static_cast<std::uint64_t>(frame.tick_ns) ==
                   static_cast<std::uint64_t>(base_age_ns);
        });
        if (base == earlier.end()) continue;
        for (AgentFields const& agent : target.agents) {
            auto const before = std::ranges::find_if(base->agents, [&](AgentFields const& a) {
                return a[AgentField::k_agent_id] == agent[AgentField::k_agent_id];
            });
            if (before == base->agents.end()) continue;
            pairs.push_back({.base = &*before,
                             .target = &agent,
                             .base_tick_ns = base->tick_ns,
                             .target_tick_ns = target.tick_ns});
        }
    }
    return pairs;
}

std::vector<std::byte> agentRecordBytes(AgentFields agent, SnapshotSections sections, bool owner) {
    agent[AgentField::k_form] =
        owner || !hasSection(sections, SnapshotSections::k_per_viewer) ? 1 : 0;
    std::vector<std::byte> record;
    appendAgentRecord(record, sections, agent);
    return record;
}

AgentModel trainAgentModel(std::span<std::vector<CorpusFrame> const> corpora) {
    NodeCounts counts{};
    CountingCoder coder{.counts = counts};
    for (std::vector<CorpusFrame> const& corpus : corpora)
        for (std::int64_t const age : k_training_ages_ns)
            for (CorpusPair const& pair : corpusPairs(corpus, age))
                for (bool const owner : {false, true}) countPair(coder, pair, owner);
    AgentModel model;
    for (AgentContextFamily const& family : k_agent_contexts) trainFamily(model, counts, family);
    model.p0[agentNode(AgentContext::k_raw)] = k_agent_p0_max;
    return model;
}

std::string modelSource(AgentModel const& model) {
    constexpr std::size_t k_per_line = 16;
    std::string text =
        "// AgentModel::p0 in node order, written by `bazel run //tools/entry_tables -- train`.\n";
    for (std::size_t i = 0; i < model.p0.size(); ++i) {
        text += std::to_string(model.p0[i]);
        text += ',';
        text += (i + 1) % k_per_line == 0 || i + 1 == model.p0.size() ? '\n' : ' ';
    }
    return text;
}

double meanEntryBytes(std::span<CorpusFrame const> corpus, AgentModel const& model,
                      std::int64_t base_age_ns) {
    std::vector<CorpusPair> const pairs = corpusPairs(corpus, base_age_ns);
    if (pairs.empty()) return 0.0;
    std::vector<std::byte> out;
    std::size_t bytes = 0;
    for (CorpusPair const& pair : pairs) {
        std::vector<std::byte> const base = agentRecordBytes(*pair.base, k_network_sections, false);
        std::vector<std::byte> const target =
            agentRecordBytes(*pair.target, k_network_sections, false);
        out.clear();
        appendVarint(out, static_cast<std::uint64_t>((*pair.target)[AgentField::k_agent_id]));
        appendAgentBody(
            out, base, target,
            SnapshotHead{.sections = k_network_sections, .tick_ns = pair.base_tick_ns},
            SnapshotHead{.sections = k_network_sections, .tick_ns = pair.target_tick_ns}, model);
        bytes += out.size();
    }
    return static_cast<double>(bytes) / static_cast<double>(pairs.size());
}

}  // namespace unbound::entry_tables
