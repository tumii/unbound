/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/entry_tables/corpus.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>

#include "src/unbound/sync/varint.hpp"

namespace unbound::entry_tables {

namespace {

constexpr std::string_view k_first_line = "unbound agent corpus 1";

/// \brief The line at `bytes[pos]` without its newline; moves `pos` past the newline.
/// \throws std::runtime_error when no newline follows.
std::string readLine(std::span<std::byte const> bytes, std::size_t& pos) {
    std::string line;
    for (; pos < bytes.size(); ++pos) {
        char const c = std::to_integer<char>(bytes[pos]);
        if (c == '\n') {
            ++pos;
            return line;
        }
        line.push_back(c);
    }
    throw std::runtime_error("agent corpus: cut inside a line");
}

/// \brief The table field of every name in `line`, nullopt for a name the table does not know.
/// \throws std::runtime_error on an empty or repeated name.
std::vector<std::optional<AgentField>> readNames(std::string const& line) {
    std::vector<std::string> names;
    std::vector<std::optional<AgentField>> columns;
    for (auto const part : std::views::split(line, ' ')) {
        std::string const name(part.begin(), part.end());
        if (name.empty() || std::ranges::find(names, name) != names.end())
            throw std::runtime_error("agent corpus: bad field name '" + name + "'");
        auto const* const row = std::ranges::find(k_agent_fields, name, &AgentFieldRow::name);
        columns.push_back(row == k_agent_fields.end() ? std::nullopt : std::optional(row->field));
        names.push_back(name);
    }
    if (columns.empty()) throw std::runtime_error("agent corpus: no field names");
    return columns;
}

/// \brief Changes `columns` by the differences at `bytes[pos]` and moves `pos` past them.
/// \throws std::runtime_error on a run past the last column, or as readVarint.
void readDifferences(std::span<std::byte const> bytes, std::size_t& pos,
                     std::vector<std::int64_t>& columns) {
    std::size_t at = 0;
    while (at < columns.size()) {
        std::uint64_t const equal = readVarint(bytes, pos);
        if (equal > columns.size() - at) throw std::runtime_error("agent corpus: run too long");
        at += static_cast<std::size_t>(equal);
        if (at == columns.size()) return;
        columns[at] =
            static_cast<std::int64_t>(static_cast<std::uint64_t>(columns[at]) +
                                      static_cast<std::uint64_t>(readZigzagVarint(bytes, pos)));
        ++at;
    }
}

/// \brief The agent whose named fields hold `columns`.
/// \throws std::runtime_error on a value isAgentFieldValue rejects.
AgentFields toFields(std::vector<std::optional<AgentField>> const& names,
                     std::vector<std::int64_t> const& columns) {
    AgentFields fields;
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (!names[i].has_value()) continue;
        if (!isAgentFieldValue(*names[i], columns[i]))
            throw std::runtime_error("agent corpus: value out of range");
        fields[*names[i]] = columns[i];
    }
    return fields;
}

/// \brief Appends `text` and a newline.
void appendLine(std::vector<std::byte>& out, std::string_view text) {
    for (char const c : text) out.push_back(static_cast<std::byte>(c));
    out.push_back(std::byte{'\n'});
}

/// \brief Appends the runs and differences that turn `last` into `now`.
void appendDifferences(std::vector<std::byte>& out, AgentFields const& last,
                       AgentFields const& now) {
    std::size_t at = 0;
    while (at < k_agent_field_count) {
        std::size_t const start = at;
        while (at < k_agent_field_count && now.values[at] == last.values[at]) ++at;
        appendVarint(out, at - start);
        if (at == k_agent_field_count) return;
        appendZigzagVarint(out,
                           static_cast<std::int64_t>(static_cast<std::uint64_t>(now.values[at]) -
                                                     static_cast<std::uint64_t>(last.values[at])));
        ++at;
    }
}

}  // namespace

std::vector<CorpusFrame> readCorpus(std::span<std::byte const> bytes) {
    std::size_t pos = 0;
    if (readLine(bytes, pos) != k_first_line)
        throw std::runtime_error("agent corpus: not an agent corpus");
    std::vector<std::optional<AgentField>> const names = readNames(readLine(bytes, pos));
    std::vector<CorpusFrame> frames;
    std::map<std::uint64_t, std::vector<std::int64_t>> last;
    while (pos < bytes.size()) {
        CorpusFrame& frame = frames.emplace_back();
        frame.tick_ns = static_cast<std::int64_t>(readVarint(bytes, pos));
        std::uint64_t const count = readVarint(bytes, pos);
        for (std::uint64_t i = 0; i < count; ++i) {
            std::uint64_t const id = readVarint(bytes, pos);
            std::vector<std::int64_t>& columns = last[id];
            columns.resize(names.size());
            readDifferences(bytes, pos, columns);
            frame.agents.push_back(toFields(names, columns));
        }
    }
    return frames;
}

std::vector<std::byte> writeCorpus(std::span<CorpusFrame const> frames) {
    std::string names;
    for (AgentFieldRow const& row : k_agent_fields) {
        if (!names.empty()) names += ' ';
        names += row.name;
    }
    std::vector<std::byte> out;
    appendLine(out, k_first_line);
    appendLine(out, names);
    std::map<std::int64_t, AgentFields> last;
    for (CorpusFrame const& frame : frames) {
        appendVarint(out, static_cast<std::uint64_t>(frame.tick_ns));
        appendVarint(out, frame.agents.size());
        for (AgentFields const& agent : frame.agents) {
            appendVarint(out, static_cast<std::uint64_t>(agent[AgentField::k_agent_id]));
            AgentFields& previous = last[agent[AgentField::k_agent_id]];
            appendDifferences(out, previous, agent);
            previous = agent;
        }
    }
    return out;
}

std::vector<std::byte> readFileBytes(std::filesystem::path const& path) {
    std::ifstream in{path, std::ios::binary};
    if (!in) throw std::runtime_error("cannot read " + path.string());
    std::string const text{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
    std::span<std::byte const> const bytes = std::as_bytes(std::span(text));
    return {bytes.begin(), bytes.end()};
}

}  // namespace unbound::entry_tables
