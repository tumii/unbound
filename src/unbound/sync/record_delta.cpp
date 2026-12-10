/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/record_delta.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <stdexcept>
#include <unordered_map>
#include <utility>

#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/varint.hpp"
#include "unbound/kinematics/tuning.hpp"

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
/// \detail `has_base` says whether a base record exists; only then is marker 0 written. A
///   changed record is marker L + `length_bias` (1 under k_bytes, 2 for a k_fields byte body)
///   followed by its tokens.
void putBody(Bytes& out, std::span<std::byte const> base, bool has_base,
             std::span<std::byte const> target, std::uint64_t length_bias = 1) {
    if (has_base && std::ranges::equal(base, target)) {
        appendVarint(out, 0);
        return;
    }
    appendVarint(out, std::uint64_t{target.size()} + length_bias);
    putTokens(out, base, target);
}

/// \brief The unsigned little-endian value of `field` in `bytes`.
/// \pre the field lies inside `bytes`.
std::uint64_t fieldValue(std::span<std::byte const> bytes, WireField field) {
    std::uint64_t v = 0;
    for (std::uint8_t i = 0; i < field.width; ++i)
        v |= std::uint64_t{std::to_integer<std::uint8_t>(bytes[field.offset + i])} << (8 * i);
    return v;
}

/// \brief Writes the low `field.width` bytes of `v` little-endian at `field` in `bytes`.
/// \pre the field lies inside `bytes`.
void setField(std::span<std::byte> bytes, WireField field, std::uint64_t v) {
    for (std::uint8_t i = 0; i < field.width; ++i)
        bytes[field.offset + i] = static_cast<std::byte>((v >> (8 * i)) & 0xFF);
}

/// \brief The mask of a `width`-byte value.
std::uint64_t widthMask(std::uint8_t width) {
    return width >= 8 ? ~std::uint64_t{0} : (std::uint64_t{1} << (8 * width)) - 1;
}

/// \brief The `width`-byte two's complement value `v` sign-extended to 64 bits.
/// \pre `v` is below 2^(8 * width).
std::int64_t signExtend(std::uint64_t v, std::uint8_t width) {
    if (width >= 8) return static_cast<std::int64_t>(v);
    std::uint64_t const sign = std::uint64_t{1} << (8 * width - 1);
    return static_cast<std::int64_t>((v ^ sign) - sign);
}

/// \brief The whole ticks k between the `base` and `target` heads over which k_fields
///   extrapolates the position; nullopt when encodeRecordDelta documents q = 0 for the pair.
std::optional<std::int64_t> extrapolatedTicks(SnapshotHead const& base,
                                              SnapshotHead const& target) {
    if (target.tick_ns <= base.tick_ns) return std::nullopt;
    std::uint64_t const diff =
        static_cast<std::uint64_t>(target.tick_ns) - static_cast<std::uint64_t>(base.tick_ns);
    auto const tick = static_cast<std::uint64_t>(k_physics_tick_ns);
    if (diff % tick != 0) return std::nullopt;
    std::uint64_t const k = diff / tick;
    if (k > static_cast<std::uint64_t>(k_max_extrapolated_ticks)) return std::nullopt;
    return static_cast<std::int64_t>(k);
}

/// \brief Whether `v` is within +-k_max_wire_speed_mm_s.
bool withinWireSpeed(std::int64_t v) {
    return v <= k_max_wire_speed_mm_s && v >= -k_max_wire_speed_mm_s;
}

/// \brief The travel q of one position axis from base velocity `vb` to target velocity `vt` over
///   `k` ticks, as encodeRecordDelta documents; 0 when `k` is nullopt or either velocity is
///   beyond k_max_wire_speed_mm_s.
std::int64_t positionTravel(std::optional<std::int64_t> k, std::int64_t vb, std::int64_t vt) {
    if (!k.has_value() || !withinWireSpeed(vb) || !withinWireSpeed(vt)) return 0;
    constexpr std::int64_t k_ticks_per_second = 1'000'000'000 / k_physics_tick_ns;
    return ((*k - 1) * vb + (*k + 1) * vt) / (2 * k_ticks_per_second);
}

/// \brief Whether field index `f` is one of the three position fields of `layout`.
bool isPositionField(AgentRecordLayout const& layout, std::size_t f) {
    return f >= layout.position && f < layout.position + 3;
}

/// \brief The prediction of field `f` of an agent record laid out as `layout`: the base value,
///   plus q for a position field.
/// \detail For a position field, `target` must already hold the target's velocity fields.
std::uint64_t predictField(AgentRecordLayout const& layout, std::size_t f,
                           std::span<std::byte const> base, std::span<std::byte const> target,
                           std::optional<std::int64_t> k) {
    std::uint64_t const b = fieldValue(base, layout.fields[f]);
    if (!isPositionField(layout, f)) return b;
    WireField const vel = layout.fields[layout.velocity + (f - layout.position)];
    auto const vb = static_cast<std::int64_t>(fieldValue(base, vel));
    auto const vt = static_cast<std::int64_t>(fieldValue(target, vel));
    return b + static_cast<std::uint64_t>(positionTravel(k, vb, vt));
}

/// \brief The residual image R of agent record `target` against `base`, both laid out as
///   `layout`, as encodeRecordDelta documents.
Bytes residualImage(AgentRecordLayout const& layout, std::span<std::byte const> base,
                    std::span<std::byte const> target, std::optional<std::int64_t> k) {
    Bytes r(base.size(), std::byte{0});
    for (std::size_t f = 0; f < layout.fields.size(); ++f) {
        WireField const field = layout.fields[f];
        std::uint64_t const mask = widthMask(field.width);
        std::uint64_t const d =
            (fieldValue(target, field) - predictField(layout, f, base, target, k)) & mask;
        setField(r, field, zigzag(signExtend(d, field.width)) & mask);
    }
    return r;
}

/// \brief Rebuilds an agent record from its base `base`, the base's `layout` and the residual
///   image `r` (|base| bytes): every non-position field first, then the positions from the
///   velocity just rebuilt.
Bytes fromResidualImage(AgentRecordLayout const& layout, std::span<std::byte const> base,
                        std::span<std::byte const> r, std::optional<std::int64_t> k) {
    Bytes t(base.size(), std::byte{0});
    auto const rebuild = [&](std::size_t f) {
        WireField const field = layout.fields[f];
        auto const delta = static_cast<std::uint64_t>(unzigzag(fieldValue(r, field)));
        setField(t, field, predictField(layout, f, base, t, k) + delta);
    };
    for (std::size_t f = 0; f < layout.fields.size(); ++f)
        if (!isPositionField(layout, f)) rebuild(f);
    for (std::size_t a = 0; a < 3; ++a) rebuild(layout.position + a);
    return t;
}

/// \brief The index of the first record per key of one base section.
std::unordered_map<std::uint64_t, std::size_t> firstByKey(
    std::vector<SnapshotRecord> const& section) {
    std::unordered_map<std::uint64_t, std::size_t> first;
    first.reserve(section.size());
    for (std::size_t i = 0; i < section.size(); ++i) first.try_emplace(section[i].key, i);
    return first;
}

/// \brief The layouts of a base agent section, each computed at most once.
class BaseLayouts {
   public:
    /// \brief Lays out records of `section` with `sections`; `section` outlives this.
    BaseLayouts(std::vector<SnapshotRecord> const& section, SnapshotSections sections)
        : m_section(section), m_sections(sections), m_layouts(section.size()) {}

    /// \brief The layout of base record `i`, or nullopt when it has none.
    std::optional<AgentRecordLayout> const& at(std::size_t i) {
        if (!m_layouts[i].has_value())
            m_layouts[i] = agentRecordLayout(m_sections, m_section[i].bytes);
        return *m_layouts[i];
    }

   private:
    std::vector<SnapshotRecord> const& m_section;
    SnapshotSections m_sections;
    std::vector<std::optional<std::optional<AgentRecordLayout>>> m_layouts;
};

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
        return bodyAfter(varint(), 1, base, has_base);
    }

    /// \brief The rest of a body whose marker `marker` was read: marker 0 is the base record,
    ///   marker m >= `length_bias` a record of m - `length_bias` bytes by tokens.
    /// \pre marker == 0 or marker >= length_bias.
    /// \throws std::runtime_error as body.
    Bytes bodyAfter(std::uint64_t marker, std::uint64_t length_bias,
                    std::span<std::byte const> base, bool has_base) {
        if (marker == 0) {
            if (!has_base) throw std::runtime_error("record delta: marker 0 without base record");
            countRebuilt(base.size());
            return Bytes(base.begin(), base.end());
        }
        std::uint64_t const length = marker - length_bias;
        if (length > k_max_record_bytes) throw std::runtime_error("record delta: record too long");
        auto const len = static_cast<std::size_t>(length);
        countRebuilt(len);
        return tokens(base, len);
    }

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

/// \brief Appends the k_fields entry of agent record `target` with base record `base` (null when
///   its key has none), as encodeRecordDelta documents.
/// \detail `heads` holds both heads when both read; `base_layout` is the base record's layout.
void putAgentEntry(Bytes& out, SnapshotRecord const* base, std::span<std::byte const> target,
                   std::optional<std::pair<SnapshotHead, SnapshotHead>> const& heads,
                   std::optional<AgentRecordLayout> const* base_layout) {
    if (base == nullptr) {
        putBody(out, {}, false, target, 2);
        return;
    }
    Bytes bytes_body;
    putBody(bytes_body, base->bytes, true, target, 2);
    if (bytes_body.size() == 1 && bytes_body[0] == std::byte{0}) {
        out.push_back(std::byte{0});
        return;
    }
    if (heads.has_value() && base_layout != nullptr && base_layout->has_value()) {
        std::optional<AgentRecordLayout> const target_layout =
            agentRecordLayout(heads->second.sections, target);
        if (target_layout.has_value() && target_layout->fields == (*base_layout)->fields) {
            Bytes const r = residualImage(**base_layout, base->bytes, target,
                                          extrapolatedTicks(heads->first, heads->second));
            Bytes field_body;
            appendVarint(field_body, 1);
            putTokens(field_body, {}, r);
            if (field_body.size() <= bytes_body.size()) {
                out.insert(out.end(), field_body.begin(), field_body.end());
                return;
            }
        }
    }
    out.insert(out.end(), bytes_body.begin(), bytes_body.end());
}

/// \brief Both heads when both read through readSnapshotHead.
std::optional<std::pair<SnapshotHead, SnapshotHead>> readHeads(Bytes const& base,
                                                               Bytes const& target) {
    std::optional<SnapshotHead> const b = readSnapshotHead(base);
    std::optional<SnapshotHead> const t = readSnapshotHead(target);
    if (!b.has_value() || !t.has_value()) return std::nullopt;
    return std::pair{*b, *t};
}

/// \brief The number of bytes appendVarint writes for `v`.
std::size_t varintSize(std::uint64_t v) {
    std::size_t n = 1;
    while (v >= 0x80) {
        v >>= 7;
        ++n;
    }
    return n;
}

}  // namespace

std::vector<std::byte> encodeRecordDelta(SnapshotRecords const& base, SnapshotRecords const& target,
                                         AgentEntryCoding agent_coding) {
    Bytes out;
    putBody(out, base.head, true, target.head);
    bool const fields = agent_coding == AgentEntryCoding::k_fields;
    auto const heads = fields ? readHeads(base.head, target.head) : std::nullopt;
    for (std::size_t s = 0; s < k_record_section_count; ++s) {
        auto const first = firstByKey(base.sections[s]);
        appendVarint(out, target.sections[s].size());
        bool const field_section = fields && s == k_agent_section;
        std::optional<BaseLayouts> layouts;
        if (field_section && heads.has_value())
            layouts.emplace(base.sections[s], heads->first.sections);
        for (SnapshotRecord const& r : target.sections[s]) {
            appendVarint(out, r.key);
            auto const it = first.find(r.key);
            if (field_section) {
                SnapshotRecord const* b =
                    it == first.end() ? nullptr : &base.sections[s][it->second];
                std::optional<AgentRecordLayout> const* layout = nullptr;
                if (b != nullptr && layouts.has_value() && b->bytes != r.bytes)
                    layout = &layouts->at(it->second);
                putAgentEntry(out, b, r.bytes, heads, layout);
            } else if (it == first.end()) {
                putBody(out, {}, false, r.bytes);
            } else {
                putBody(out, base.sections[s][it->second].bytes, true, r.bytes);
            }
        }
    }
    putBody(out, base.tail, true, target.tail);
    return out;
}

void RecordDeltaMemo::clear() {
    m_entries.clear();
    m_size = 0;
}

std::size_t RecordDeltaMemo::size() const { return m_size; }

std::size_t RecordDeltaMemo::KeyHash::operator()(Key const& k) const {
    std::size_t h = std::hash<std::uint64_t>{}(k.key);
    auto const mix = [&h](std::uint64_t v) {
        h ^= std::hash<std::uint64_t>{}(v) + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
    };
    mix(k.section);
    mix(static_cast<std::uint64_t>(k.coding));
    for (std::optional<SnapshotHead> const& head : {k.base_head, k.target_head}) {
        mix(head.has_value() ? 1 : 0);
        if (!head.has_value()) continue;
        mix(static_cast<std::uint64_t>(head->sections));
        mix(static_cast<std::uint64_t>(head->tick_ns));
    }
    return h;
}

std::vector<std::vector<std::vector<std::byte>>> RecordDeltaMemo::encodeEntries(
    SnapshotRecords const& base, SnapshotRecords const& target, AgentEntryCoding agent_coding,
    RecordDeltaMemo& memo) {
    std::vector<std::vector<Bytes>> entries(k_record_section_count);
    bool const fields = agent_coding == AgentEntryCoding::k_fields;
    std::optional<SnapshotHead> const base_head = readSnapshotHead(base.head);
    std::optional<SnapshotHead> const target_head = readSnapshotHead(target.head);
    std::optional<std::pair<SnapshotHead, SnapshotHead>> heads;
    if (fields && base_head.has_value() && target_head.has_value())
        heads = std::pair{*base_head, *target_head};
    // An agent entry depends on the heads only through their ticks and the bits agentRecordLayout
    // reads, so entries are keyed on those alone and shared across full and lean targets.
    auto const key_head = [](std::optional<SnapshotHead> head) {
        if (head.has_value()) head->sections = agentLayoutSections(head->sections);
        return head;
    };
    std::optional<SnapshotHead> const base_key_head = key_head(base_head);
    std::optional<SnapshotHead> const target_key_head = key_head(target_head);
    for (std::size_t s = 0; s < k_record_section_count; ++s) {
        auto const first = firstByKey(base.sections[s]);
        bool const agent_section = s == k_agent_section;
        bool const field_section = fields && agent_section;
        std::optional<BaseLayouts> layouts;
        if (field_section && heads.has_value())
            layouts.emplace(base.sections[s], heads->first.sections);
        entries[s].reserve(target.sections[s].size());
        for (SnapshotRecord const& r : target.sections[s]) {
            auto const it = first.find(r.key);
            SnapshotRecord const* b = it == first.end() ? nullptr : &base.sections[s][it->second];
            Key const key{
                .section = static_cast<std::uint8_t>(s),
                .key = r.key,
                .coding = agent_coding,
                .base_head = agent_section ? base_key_head : std::nullopt,
                .target_head = agent_section ? target_key_head : std::nullopt,
            };
            std::vector<Entry>& bucket = memo.m_entries[key];
            auto const hit = std::ranges::find_if(bucket, [&](Entry const& e) {
                return e.has_base == (b != nullptr) &&
                       (b == nullptr || std::ranges::equal(e.base, b->bytes)) &&
                       std::ranges::equal(e.target, r.bytes);
            });
            if (hit != bucket.end()) {
                entries[s].push_back(hit->encoded);
                continue;
            }
            Bytes entry;
            appendVarint(entry, r.key);
            if (field_section) {
                std::optional<AgentRecordLayout> const* layout = nullptr;
                if (b != nullptr && layouts.has_value() && b->bytes != r.bytes)
                    layout = &layouts->at(it->second);
                putAgentEntry(entry, b, r.bytes, heads, layout);
            } else if (b == nullptr) {
                putBody(entry, {}, false, r.bytes);
            } else {
                putBody(entry, b->bytes, true, r.bytes);
            }
            entries[s].push_back(entry);
            bucket.push_back(Entry{
                .has_base = b != nullptr,
                .base = b == nullptr ? Bytes{} : b->bytes,
                .target = r.bytes,
                .encoded = std::move(entry),
            });
            ++memo.m_size;
        }
    }
    return entries;
}

std::vector<std::byte> encodeRecordDelta(SnapshotRecords const& base, SnapshotRecords const& target,
                                         AgentEntryCoding agent_coding, RecordDeltaMemo& memo) {
    std::vector<std::vector<Bytes>> const entries =
        RecordDeltaMemo::encodeEntries(base, target, agent_coding, memo);
    Bytes out;
    putBody(out, base.head, true, target.head);
    for (std::vector<Bytes> const& section : entries) {
        appendVarint(out, section.size());
        for (Bytes const& e : section) out.insert(out.end(), e.begin(), e.end());
    }
    putBody(out, base.tail, true, target.tail);
    return out;
}

std::vector<std::vector<std::byte>> encodeRecordDeltaParts(SnapshotRecords const& base,
                                                           SnapshotRecords const& target,
                                                           AgentEntryCoding agent_coding,
                                                           RecordDeltaMemo& memo,
                                                           std::size_t max_part_bytes) {
    std::vector<std::vector<Bytes>> const entries =
        RecordDeltaMemo::encodeEntries(base, target, agent_coding, memo);
    Bytes head_body;
    putBody(head_body, base.head, true, target.head);
    Bytes first_tail_body;
    putBody(first_tail_body, base.tail, true, target.tail);
    Bytes other_tail_body;
    putBody(other_tail_body, base.tail, true, Bytes{});
    struct Part {
        std::array<std::vector<Bytes const*>, k_record_section_count> sections;
        std::size_t entry_bytes = 0;
    };
    std::vector<Part> parts(1);
    auto const size_with = [&](std::size_t index, Part const& part, std::size_t extra_section,
                               std::size_t extra_bytes) {
        std::size_t n = head_body.size() + part.entry_bytes + extra_bytes +
                        (index == 0 ? first_tail_body : other_tail_body).size();
        for (std::size_t s = 0; s < k_record_section_count; ++s)
            n += varintSize(part.sections[s].size() + (s == extra_section ? 1 : 0));
        return n;
    };
    auto const add = [](Part& part, std::size_t s, Bytes const& e) {
        part.sections[s].push_back(&e);
        part.entry_bytes += e.size();
    };
    for (RecordSection const frame :
         {RecordSection::k_deployables, RecordSection::k_flags, RecordSection::k_rubber_patches}) {
        auto const s = static_cast<std::size_t>(frame);
        for (Bytes const& e : entries[s]) add(parts[0], s, e);
    }
    for (RecordSection const movable :
         {RecordSection::k_agents, RecordSection::k_projectiles, RecordSection::k_explosions}) {
        auto const s = static_cast<std::size_t>(movable);
        for (Bytes const& e : entries[s]) {
            if (size_with(parts.size() - 1, parts.back(), s, e.size()) > max_part_bytes)
                parts.emplace_back();
            add(parts.back(), s, e);
        }
    }
    if (parts.size() > 255) throw std::length_error("encodeRecordDeltaParts: more than 255 parts");
    std::vector<Bytes> out;
    out.reserve(parts.size());
    for (std::size_t i = 0; i < parts.size(); ++i) {
        Bytes bytes = head_body;
        for (std::vector<Bytes const*> const& section : parts[i].sections) {
            appendVarint(bytes, section.size());
            for (Bytes const* e : section) bytes.insert(bytes.end(), e->begin(), e->end());
        }
        Bytes const& tail = i == 0 ? first_tail_body : other_tail_body;
        bytes.insert(bytes.end(), tail.begin(), tail.end());
        out.push_back(std::move(bytes));
    }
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
        auto const heads = field_section ? readHeads(base.head, out.head) : std::nullopt;
        std::optional<BaseLayouts> layouts;
        if (heads.has_value()) layouts.emplace(base.sections[s], heads->first.sections);
        for (std::uint64_t i = 0; i < count; ++i) {
            SnapshotRecord& rec = section.emplace_back();
            rec.key = r.varint();
            auto const it = first.find(rec.key);
            bool const has_base = it != first.end();
            std::span<std::byte const> const b =
                has_base ? std::span<std::byte const>(base.sections[s][it->second].bytes)
                         : std::span<std::byte const>();
            if (!field_section) {
                rec.bytes = r.body(b, has_base);
                continue;
            }
            std::uint64_t const marker = r.varint();
            if (marker != 1) {
                rec.bytes = r.bodyAfter(marker, 2, b, has_base);
                continue;
            }
            if (!has_base) throw std::runtime_error("record delta: field body without base record");
            if (!heads.has_value())
                throw std::runtime_error("record delta: field body with an unreadable head");
            std::optional<AgentRecordLayout> const& layout = layouts->at(it->second);
            if (!layout.has_value())
                throw std::runtime_error("record delta: field body on a base without layout");
            r.countRebuilt(b.size());
            Bytes const residual = r.tokens({}, b.size());
            rec.bytes = fromResidualImage(*layout, b, residual,
                                          extrapolatedTicks(heads->first, heads->second));
        }
    }
    out.tail = r.body(base.tail, true);
    if (r.remaining() != 0) throw std::runtime_error("record delta: bytes after tail");
    return out;
}

}  // namespace unbound
