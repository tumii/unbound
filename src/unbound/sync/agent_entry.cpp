/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/agent_entry.hpp"

#include <algorithm>
#include <cstdint>
#include <stdexcept>

#include "src/unbound/sync/agent_fields.hpp"
#include "src/unbound/sync/agent_walk.hpp"
#include "src/unbound/sync/range_coder.hpp"
#include "src/unbound/sync/varint.hpp"

namespace unbound {

namespace {

/// \brief The walk's coder that writes through a RangeEncoder with a model's probabilities.
struct EncodingCoder {
    static constexpr bool k_decodes = false;
    RangeEncoder& encoder;
    AgentModel const& model;

    /// \brief Writes `value` and returns it.
    bool bit(std::size_t node, bool value) {
        encoder.bit(model.p0[node], value);
        return value;
    }
    /// \brief Writes the low `count` bits of `value` and returns it.
    std::uint64_t raw(unsigned count, std::uint64_t value) {
        encoder.raw(count, value);
        return value;
    }
};

/// \brief The walk's coder that reads through a RangeDecoder with a model's probabilities.
struct DecodingCoder {
    static constexpr bool k_decodes = true;
    RangeDecoder& decoder;
    AgentModel const& model;

    /// \brief The next decision; the value given is ignored.
    bool bit(std::size_t node, bool /*value*/) { return decoder.bit(model.p0[node]); }
    /// \brief The next `count` raw bits; the value given is ignored.
    std::uint64_t raw(unsigned count, std::uint64_t /*value*/) { return decoder.raw(count); }
};

/// \brief The fields of the base an entry is coded against: all 0 without a base record; nullopt
///   when there is one and its head is missing or readAgentFields does not cut it.
std::optional<AgentFields> baseFields(std::optional<std::span<std::byte const>> base,
                                      std::optional<SnapshotHead> const& base_head) {
    if (!base.has_value()) return AgentFields{};
    if (!base_head.has_value()) return std::nullopt;
    return readAgentFields(base_head->sections, *base);
}

/// \brief Throws when a record of `size` bytes is longer than `max_bytes`.
void checkRecordSize(std::uint64_t size, std::size_t max_bytes) {
    if (size > max_bytes) throw std::runtime_error("agent entry: record too long");
}

}  // namespace

void appendAgentBody(std::vector<std::byte>& out, std::optional<std::span<std::byte const>> base,
                     std::span<std::byte const> target,
                     std::optional<SnapshotHead> const& base_head,
                     std::optional<SnapshotHead> const& target_head, AgentModel const& model) {
    RangeEncoder encoder(out);
    EncodingCoder coder{.encoder = encoder, .model = model};
    if (base.has_value() &&
        coder.bit(agentNode(AgentContext::k_same), std::ranges::equal(*base, target))) {
        encoder.finish();
        return;
    }
    std::optional<AgentFields> const base_fields = baseFields(base, base_head);
    std::optional<AgentFields> target_fields;
    if (base_fields.has_value() && target_head.has_value())
        target_fields = readAgentFields(target_head->sections, target);
    if (coder.bit(agentNode(AgentContext::k_raw), !target_fields.has_value())) {
        encoder.finish();
        appendVarint(out, target.size());
        out.insert(out.end(), target.begin(), target.end());
        return;
    }
    walkAgent(coder, *base_fields, *target_fields,
              {.base = base.has_value() ? *base_head : *target_head, .target = *target_head});
    encoder.finish();
}

std::vector<std::byte> readAgentBody(std::span<std::byte const> bytes, std::size_t& pos,
                                     std::optional<std::span<std::byte const>> base,
                                     std::size_t max_bytes,
                                     std::optional<SnapshotHead> const& base_head,
                                     std::optional<SnapshotHead> const& target_head,
                                     AgentModel const& model) {
    RangeDecoder decoder(bytes.subspan(pos));
    DecodingCoder coder{.decoder = decoder, .model = model};
    if (base.has_value() && coder.bit(agentNode(AgentContext::k_same), false)) {
        pos += decoder.finish();
        checkRecordSize(base->size(), max_bytes);
        return {base->begin(), base->end()};
    }
    if (coder.bit(agentNode(AgentContext::k_raw), false)) {
        pos += decoder.finish();
        std::uint64_t const size = readVarint(bytes, pos);
        checkRecordSize(size, max_bytes);
        if (size > bytes.size() - pos) throw std::runtime_error("agent entry: truncated");
        std::span<std::byte const> const stored =
            bytes.subspan(pos, static_cast<std::size_t>(size));
        pos += stored.size();
        return {stored.begin(), stored.end()};
    }
    if (!target_head.has_value())
        throw std::runtime_error("agent entry: fields with an unreadable target head");
    std::optional<AgentFields> const base_fields = baseFields(base, base_head);
    if (!base_fields.has_value())
        throw std::runtime_error("agent entry: fields on a base that has none");
    AgentFields target;
    walkAgent(coder, *base_fields, target,
              {.base = base.has_value() ? *base_head : *target_head, .target = *target_head});
    pos += decoder.finish();
    checkRecordSize(agentRecordSize(target_head->sections, target), max_bytes);
    std::vector<std::byte> record;
    appendAgentRecord(record, target_head->sections, target);
    return record;
}

}  // namespace unbound
