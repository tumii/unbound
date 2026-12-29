/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string_view>
#include <vector>

#include "src/unbound/sync/agent_fields.hpp"

// The training files of the agent entry coding: agent records of a recording as named numbers, so
// that they stay readable when the record changes.
namespace unbound::entry_tables {

/// \brief The committed training files, relative to the workspace and to a runfiles directory.
inline constexpr std::array<std::string_view, 2> k_corpus_files = {
    "tools/entry_tables/corpus/ubd_drop.agents.ubd",
    "tools/entry_tables/corpus/arx_novena_ta.agents.ubd",
};

/// \brief The agents of one moment; k_form is 1, countdowns are expiry ticks of `tick_ns`.
struct CorpusFrame {
    std::int64_t tick_ns = 0;
    std::vector<AgentFields> agents;
    bool operator==(CorpusFrame const&) const = default;
};

/// \brief A training file as frames, and back.
/// \detail Format: the line "unbound agent corpus 1", a line with the field names separated by
///   single spaces, then per frame: varint tick_ns, varint agent count, per agent varint agent_id,
///   then until all named fields are passed: varint number of fields equal to the agent's previous
///   record in the file (zeros at first), then, if any field is left, the zigzag varint of the next
///   one's difference. A table field without a name in the file reads 0; unknown names are skipped.
///   writeCorpus names every table field, in table order, and takes each agent's id from its
///   k_agent_id; `readCorpus(writeCorpus(f)) == f` when every value is one isAgentFieldValue
///   accepts.
/// \throws std::runtime_error on anything else: another first line, an empty or repeated name, a
///   file that ends inside a line or a frame, a run past the last named field, or a value of a
///   table field that isAgentFieldValue rejects.
[[nodiscard]] std::vector<CorpusFrame> readCorpus(std::span<std::byte const> bytes);
[[nodiscard]] std::vector<std::byte> writeCorpus(std::span<CorpusFrame const> frames);

/// \brief The bytes of the file at `path`.
/// \throws std::runtime_error when it cannot be read.
[[nodiscard]] std::vector<std::byte> readFileBytes(std::filesystem::path const& path);

}  // namespace unbound::entry_tables
