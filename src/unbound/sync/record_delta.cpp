#include "src/unbound/sync/record_delta.hpp"

#include <algorithm>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <unordered_map>

namespace unbound {

namespace {

using Bytes = std::vector<std::byte>;

constexpr std::uint8_t k_nibble_ext = 15;

/// \brief Appends `v` as an unsigned LEB128 varint.
void putVarint(Bytes& out, std::uint64_t v) {
    while (v >= 0x80) {
        out.push_back(static_cast<std::byte>((v & 0x7F) | 0x80));
        v >>= 7;
    }
    out.push_back(static_cast<std::byte>(v));
}

/// \brief The byte of pad(base) at `i`: the base byte, or zero past its end.
std::byte padAt(std::span<std::byte const> base, std::size_t i) {
    return i < base.size() ? base[i] : std::byte{0};
}

/// \brief Appends a run's nibble extension (`run - 15`) when the run is 15 or longer.
void putRunExtension(Bytes& out, std::size_t run) {
    if (run >= k_nibble_ext) putVarint(out, run - k_nibble_ext);
}

/// \brief Appends `body(target)` against `base` in the canonical form encodeRecordDelta documents.
/// \detail `has_base` says whether a base record exists; only then is marker 0 written.
void putBody(Bytes& out, std::span<std::byte const> base, bool has_base,
             std::span<std::byte const> target) {
    if (has_base && std::ranges::equal(base, target)) {
        putVarint(out, 0);
        return;
    }
    putVarint(out, std::uint64_t{target.size()} + 1);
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

/// \brief The index of the first record per key of one base section.
std::unordered_map<std::uint64_t, std::size_t> firstByKey(
    std::vector<SnapshotRecord> const& section) {
    std::unordered_map<std::uint64_t, std::size_t> first;
    first.reserve(section.size());
    for (std::size_t i = 0; i < section.size(); ++i) first.try_emplace(section[i].key, i);
    return first;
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

    /// \brief Reads one unsigned LEB128 varint.
    /// \throws std::runtime_error past the end, on more than 10 bytes, or on a value above
    ///   UINT64_MAX (a tenth byte carrying more than its lowest bit).
    std::uint64_t varint() {
        std::uint64_t v = 0;
        for (int i = 0; i < 10; ++i) {
            std::uint8_t const b = u8();
            if (i == 9 && (b & 0x7F) > 1) throw std::runtime_error("record delta: varint overflow");
            v |= std::uint64_t{b & 0x7Fu} << (7 * i);
            if ((b & 0x80) == 0) return v;
        }
        throw std::runtime_error("record delta: varint longer than 10 bytes");
    }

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

    /// \brief Counts `n` rebuilt bytes (record bytes or record objects) against
    ///   k_max_rebuilt_snapshot_bytes.
    /// \throws std::runtime_error when the running total would exceed it.
    void countRebuilt(std::size_t n) {
        if (n > k_max_rebuilt_snapshot_bytes - m_rebuilt)
            throw std::runtime_error("record delta: rebuilt snapshot too large");
        m_rebuilt += n;
    }

   private:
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

std::vector<std::byte> encodeRecordDelta(SnapshotRecords const& base,
                                         SnapshotRecords const& target) {
    Bytes out;
    putBody(out, base.head, true, target.head);
    for (std::size_t s = 0; s < k_record_section_count; ++s) {
        auto const first = firstByKey(base.sections[s]);
        putVarint(out, target.sections[s].size());
        for (SnapshotRecord const& r : target.sections[s]) {
            putVarint(out, r.key);
            auto const it = first.find(r.key);
            if (it == first.end())
                putBody(out, {}, false, r.bytes);
            else
                putBody(out, base.sections[s][it->second].bytes, true, r.bytes);
        }
    }
    putBody(out, base.tail, true, target.tail);
    return out;
}

SnapshotRecords decodeRecordDelta(SnapshotRecords const& base,
                                  std::vector<std::byte> const& delta) {
    DeltaReader r(delta);
    SnapshotRecords out;
    out.head = r.body(base.head, true);
    for (std::size_t s = 0; s < k_record_section_count; ++s) {
        auto const first = firstByKey(base.sections[s]);
        std::uint64_t const count = r.varint();
        if (count > r.remaining() / 2) throw std::runtime_error("record delta: section count");
        auto& section = out.sections[s];
        r.countRebuilt(static_cast<std::size_t>(count) * k_record_object_charge);
        section.reserve(static_cast<std::size_t>(count));
        for (std::uint64_t i = 0; i < count; ++i) {
            SnapshotRecord& rec = section.emplace_back();
            rec.key = r.varint();
            auto const it = first.find(rec.key);
            if (it == first.end())
                rec.bytes = r.body({}, false);
            else
                rec.bytes = r.body(base.sections[s][it->second].bytes, true);
        }
    }
    out.tail = r.body(base.tail, true);
    if (r.remaining() != 0) throw std::runtime_error("record delta: bytes after tail");
    return out;
}

}  // namespace unbound
