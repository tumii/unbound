/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/agent_fields.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <utility>

namespace unbound {

namespace {

/// \brief Whether row i of k_agent_fields holds the enumerator of value i.
constexpr bool rowsInOrder() {
    for (std::size_t i = 0; i < k_agent_field_count; ++i)
        if (static_cast<std::size_t>(k_agent_fields[i].field) != i) return false;
    return true;
}
static_assert(rowsInOrder());

/// \brief Reads the `Width`-byte little-endian integer at `bytes`, sign-extended.
/// \pre `Width` bytes may be read.
template <std::uint8_t Width>
std::int64_t loadField(std::byte const* bytes) {
    std::uint64_t v = 0;
    for (std::uint8_t i = 0; i < Width; ++i)
        v |= std::uint64_t{std::to_integer<std::uint8_t>(bytes[i])} << (8 * i);
    return signExtended(v, Width);
}

/// \brief Writes the low `Width` bytes of `value` little-endian at `bytes`.
/// \pre `Width` bytes may be written.
template <std::uint8_t Width>
void storeField(std::byte* bytes, std::int64_t value) {
    auto const v = static_cast<std::uint64_t>(value);
    for (std::uint8_t i = 0; i < Width; ++i)
        bytes[i] = static_cast<std::byte>((v >> (8 * i)) & 0xFF);
}

/// \brief Reads the field of row `I` at `pos` and moves `pos` past it, when the fields read so far
///   say it is present; false when it does not fit the table.
template <std::size_t I>
bool readRow(SnapshotSections sections, std::span<std::byte const> record, std::size_t& pos,
             AgentFields& fields) {
    constexpr AgentFieldRow k_row = k_agent_fields[I];
    if (!isAgentFieldPresent(k_row.presence, sections, fields)) return true;
    if (record.size() - pos < k_row.width) return false;
    std::int64_t const value = loadField<k_row.width>(record.data() + pos);
    pos += k_row.width;
    fields.values[I] = value;
    return isAgentFieldValue(k_row.field, value);
}

/// \brief Writes the field of row `I` at `bytes` + `pos` and moves `pos` past it, when present.
template <std::size_t I>
void writeRow(SnapshotSections sections, AgentFields const& fields, std::byte* bytes,
              std::size_t& pos) {
    constexpr AgentFieldRow k_row = k_agent_fields[I];
    if (!isAgentFieldPresent(k_row.presence, sections, fields)) return;
    storeField<k_row.width>(bytes + pos, fields.values[I]);
    pos += k_row.width;
}

}  // namespace

std::optional<AgentFields> readAgentFields(SnapshotSections sections,
                                           std::span<std::byte const> record) {
    std::optional<AgentFields> fields(std::in_place);
    if (!hasSection(sections, SnapshotSections::k_per_viewer)) (*fields)[AgentField::k_form] = 1;
    std::size_t pos = 0;
    bool const fits = [&]<std::size_t... I>(std::index_sequence<I...>) {
        return (readRow<I>(sections, record, pos, *fields) && ...);
    }(std::make_index_sequence<k_agent_field_count>{});
    if (!fits || pos != record.size()) fields.reset();
    return fields;
}

std::size_t agentRecordSize(SnapshotSections sections, AgentFields const& fields) {
    std::size_t bytes = 0;
    for (AgentFieldRow const& row : k_agent_fields)
        if (isAgentFieldPresent(row.presence, sections, fields)) bytes += row.width;
    return bytes;
}

void appendAgentRecord(std::vector<std::byte>& out, SnapshotSections sections,
                       AgentFields const& fields) {
    std::size_t const start = out.size();
    out.resize(start + agentRecordSize(sections, fields));
    std::size_t pos = 0;
    [&]<std::size_t... I>(std::index_sequence<I...>) {
        (writeRow<I>(sections, fields, out.data() + start, pos), ...);
    }(std::make_index_sequence<k_agent_field_count>{});
}

}  // namespace unbound
