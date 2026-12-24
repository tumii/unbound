/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/record_delta.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <unordered_map>

#include "src/unbound/sync/agent_entry.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/varint.hpp"

namespace unbound {

namespace {

using Bytes = std::vector<std::byte>;

constexpr std::uint8_t k_nibble_ext = 15;
constexpr std::size_t k_agent_section = static_cast<std::size_t>(RecordSection::k_agents);

/// \brief The byte of pad(base) at `i`: the base byte, or zero past its end.
std::byte padAt(std::span<std::byte const> base, std::size_t i) {
    return i < base.size() ? base[i] : std::byte{0};
}

/// \brief Appends a run's nibble extension (`run - 15`) when the run is 15 or longer.
void putRunExtension(Bytes& out, std::size_t run) {
    if (run >= k_nibble_ext) appendVarint(out, run - k_nibble_ext);
}

/// \brief Appends the canonical tokens encodeRecordDelta documents that rebuild `target` from
///   pad(`base`).
void putTokens(Bytes& out, std::span<std::byte const> base, std::span<std::byte const> target) {
    std::size_t i = 0;
    while (i < target.size()) {
        std::size_t const zero_start = i;
        while (i < target.size() && target[i] == padAt(base, i)) ++i;
        std::size_t const literal_start = i;
        while (i < target.size() && target[i] != padAt(base, i)) ++i;
        std::size_t const z = literal_start - zero_start;
        std::size_t const l = i - literal_start;
        auto const zn = static_cast<std::uint8_t>(std::min<std::size_t>(z, k_nibble_ext));
        auto const ln = static_cast<std::uint8_t>(std::min<std::size_t>(l, k_nibble_ext));
        out.push_back(static_cast<std::byte>((zn << 4) | ln));
        putRunExtension(out, z);
        putRunExtension(out, l);
        for (std::size_t k = literal_start; k < i; ++k) out.push_back(target[k] ^ padAt(base, k));
    }
}

/// \brief Appends `body(target)` against `base` in the canonical form encodeRecordDelta documents.
/// \detail `has_base` says whether a base record exists; only then is marker 0 written.
void putBody(Bytes& out, std::span<std::byte const> base, bool has_base,
             std::span<std::byte const> target) {
    if (has_base && std::ranges::equal(base, target)) {
        appendVarint(out, 0);
        return;
    }
    appendVarint(out, std::uint64_t{target.size()} + 1);
    putTokens(out, base, target);
}

/// \brief The index of the first record per key of one base section.
std::unordered_map<std::uint64_t, std::size_t> firstByKey(
    std::vector<SnapshotRecord> const& section) {
    std::unordered_map<std::uint64_t, std::size_t> first;
    first.reserve(section.size());
    for (std::size_t i = 0; i < section.size(); ++i) first.try_emplace(section[i].key, i);
    return first;
}

/// \brief The base's head in `heads`, or nullopt.
std::optional<SnapshotHead> baseHead(std::optional<RecordHeads> const& heads) {
    return heads.has_value() ? heads->base : std::nullopt;
}

/// \brief The target's head in `heads`, or nullopt.
std::optional<SnapshotHead> targetHead(std::optional<RecordHeads> const& heads) {
    return heads.has_value() ? std::optional(heads->target) : std::nullopt;
}

/// \brief Bounds-checked cursor over a delta that also counts the bytes it rebuilds.
class DeltaReader {
   public:
    /// \brief Reads from `delta`, which outlives the reader.
    explicit DeltaReader(std::vector<std::byte> const& delta) : m_delta(delta) {}

    /// \brief Bytes not yet read.
    [[nodiscard]] std::size_t remaining() const { return m_delta.size() - m_pos; }

    /// \brief Reads one byte.
    /// \throws std::runtime_error past the end.
    std::uint8_t u8() {
        if (m_pos >= m_delta.size()) throw std::runtime_error("record delta: truncated");
        return static_cast<std::uint8_t>(m_delta[m_pos++]);
    }

    /// \brief Reads one unsigned LEB128 varint through readVarint.
    /// \throws std::runtime_error as readVarint.
    std::uint64_t varint() { return readVarint(m_delta, m_pos); }

    /// \brief Reads one `body` against `base` and returns the rebuilt record.
    /// \detail `has_base` says whether marker 0 is legal. Every rebuilt byte is counted against
    ///   k_max_rebuilt_snapshot_bytes before it is allocated.
    /// \throws std::runtime_error on every malformed body class decodeRecordDelta lists.
    Bytes body(std::span<std::byte const> base, bool has_base) {
        std::uint64_t const marker = varint();
        if (marker == 0) {
            if (!has_base) throw std::runtime_error("record delta: marker 0 without base record");
            countRebuilt(base.size());
            return Bytes(base.begin(), base.end());
        }
        std::uint64_t const length = marker - 1;
        if (length > k_max_record_bytes) throw std::runtime_error("record delta: record too long");
        auto const len = static_cast<std::size_t>(length);
        countRebuilt(len);
        return tokens(base, len);
    }

    /// \brief Reads one body appendAgentBody wrote against `base` (empty: none) and returns the
    ///   record.
    /// \detail `heads` as readRecordHeads gives them. The record is at most k_max_record_bytes
    ///   long and at most what is left of k_max_rebuilt_snapshot_bytes, which its bytes are then
    ///   counted against.
    /// \throws std::runtime_error as readAgentBody.
    Bytes agentBody(std::optional<std::span<std::byte const>> base,
                    std::optional<RecordHeads> const& heads) {
        std::size_t const max_bytes =
            std::min(k_max_record_bytes, k_max_rebuilt_snapshot_bytes - m_rebuilt);
        Bytes record =
            readAgentBody(m_delta, m_pos, base, max_bytes, baseHead(heads), targetHead(heads));
        countRebuilt(record.size());
        return record;
    }

    /// \brief Counts `n` rebuilt bytes (record bytes or record objects) against
    ///   k_max_rebuilt_snapshot_bytes.
    /// \throws std::runtime_error when the running total would exceed it.
    void countRebuilt(std::size_t n) {
        if (n > k_max_rebuilt_snapshot_bytes - m_rebuilt)
            throw std::runtime_error("record delta: rebuilt snapshot too large");
        m_rebuilt += n;
    }

   private:
    /// \brief Reads tokens against pad(`base`) until exactly `len` bytes exist.
    /// \pre `len` was counted against k_max_rebuilt_snapshot_bytes.
    /// \throws std::runtime_error on an empty token, a token past `len`, or a truncated delta.
    Bytes tokens(std::span<std::byte const> base, std::size_t len) {
        Bytes out;
        out.reserve(len);
        while (out.size() < len) {
            std::uint8_t const t = u8();
            std::size_t const left = len - out.size();
            std::uint64_t z = t >> 4;
            std::uint64_t l = t & 0x0F;
            if (z == k_nibble_ext) z = extendedRun(left);
            if (l == k_nibble_ext) l = extendedRun(left);
            if (z == 0 && l == 0) throw std::runtime_error("record delta: empty token");
            if (z + l > left) throw std::runtime_error("record delta: token past record end");
            if (l > remaining()) throw std::runtime_error("record delta: truncated");
            for (std::uint64_t k = 0; k < z; ++k) out.push_back(padAt(base, out.size()));
            for (std::uint64_t k = 0; k < l; ++k)
                out.push_back(padAt(base, out.size()) ^ m_delta[m_pos++]);
        }
        return out;
    }

    /// \brief Reads a nibble extension and returns 15 plus it.
    /// \throws std::runtime_error when the extension alone exceeds `left` (so the sum cannot
    ///   overflow), or on a malformed varint.
    std::uint64_t extendedRun(std::size_t left) {
        std::uint64_t const ext = varint();
        if (ext > left) throw std::runtime_error("record delta: token past record end");
        return k_nibble_ext + ext;
    }

    std::vector<std::byte> const& m_delta;
    std::size_t m_pos = 0;
    std::size_t m_rebuilt = 0;
};

}  // namespace

std::optional<RecordHeads> readRecordHeads(std::span<std::byte const> base_head,
                                           std::span<std::byte const> target_head) {
    std::optional<SnapshotHead> const target = readSnapshotHead(target_head);
    if (!target.has_value()) return std::nullopt;
    return RecordHeads{.base = readSnapshotHead(base_head), .target = *target};
}

void appendRecordBody(std::vector<std::byte>& out, std::span<std::byte const> base,
                      std::span<std::byte const> target) {
    putBody(out, base, true, target);
}

void appendRecordEntry(std::vector<std::byte>& out, RecordSection section,
                       SnapshotRecord const* base, SnapshotRecord const& target,
                       AgentEntryCoding agent_coding, std::optional<RecordHeads> const& heads) {
    appendVarint(out, target.key);
    if (section == RecordSection::k_agents && agent_coding == AgentEntryCoding::k_fields) {
        std::optional<std::span<std::byte const>> base_bytes;
        if (base != nullptr) base_bytes = base->bytes;
        appendAgentBody(out, base_bytes, target.bytes, baseHead(heads), targetHead(heads));
    } else if (base == nullptr) {
        putBody(out, {}, false, target.bytes);
    } else {
        putBody(out, base->bytes, true, target.bytes);
    }
}

std::vector<std::byte> encodeRecordDelta(SnapshotRecords const& base, SnapshotRecords const& target,
                                         AgentEntryCoding agent_coding) {
    Bytes out;
    appendRecordBody(out, base.head, target.head);
    std::optional<RecordHeads> const heads = readRecordHeads(base.head, target.head);
    for (std::size_t s = 0; s < k_record_section_count; ++s) {
        auto const first = firstByKey(base.sections[s]);
        appendVarint(out, target.sections[s].size());
        for (SnapshotRecord const& r : target.sections[s]) {
            auto const it = first.find(r.key);
            SnapshotRecord const* b = it == first.end() ? nullptr : &base.sections[s][it->second];
            appendRecordEntry(out, static_cast<RecordSection>(s), b, r, agent_coding, heads);
        }
    }
    appendRecordBody(out, base.tail, target.tail);
    return out;
}

SnapshotRecords joinRecordParts(std::span<SnapshotRecords const> parts) {
    if (parts.empty()) return SnapshotRecords{};
    SnapshotRecords joined;
    joined.head = parts.front().head;
    joined.tail = parts.front().tail;
    for (SnapshotRecords const& part : parts)
        for (std::size_t s = 0; s < k_record_section_count; ++s)
            joined.sections[s].insert(joined.sections[s].end(), part.sections[s].begin(),
                                      part.sections[s].end());
    return joined;
}

SnapshotRecords decodeRecordDelta(SnapshotRecords const& base, std::vector<std::byte> const& delta,
                                  AgentEntryCoding agent_coding) {
    DeltaReader r(delta);
    SnapshotRecords out;
    out.head = r.body(base.head, true);
    bool const fields = agent_coding == AgentEntryCoding::k_fields;
    for (std::size_t s = 0; s < k_record_section_count; ++s) {
        auto const first = firstByKey(base.sections[s]);
        std::uint64_t const count = r.varint();
        if (count > r.remaining() / 2) throw std::runtime_error("record delta: section count");
        auto& section = out.sections[s];
        r.countRebuilt(static_cast<std::size_t>(count) * k_record_object_charge);
        section.reserve(static_cast<std::size_t>(count));
        bool const field_section = fields && s == k_agent_section;
        auto const heads = field_section ? readRecordHeads(base.head, out.head) : std::nullopt;
        for (std::uint64_t i = 0; i < count; ++i) {
            SnapshotRecord& rec = section.emplace_back();
            rec.key = r.varint();
            std::optional<std::span<std::byte const>> b;
            if (auto const it = first.find(rec.key); it != first.end())
                b = base.sections[s][it->second].bytes;
            rec.bytes = field_section
                            ? r.agentBody(b, heads)
                            : r.body(b.value_or(std::span<std::byte const>()), b.has_value());
        }
    }
    out.tail = r.body(base.tail, true);
    if (r.remaining() != 0) throw std::runtime_error("record delta: bytes after tail");
    return out;
}

}  // namespace unbound
