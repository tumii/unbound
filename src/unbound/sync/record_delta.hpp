/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"

namespace unbound {

/// \brief The longest record, head or tail a record delta carries.
inline constexpr std::size_t k_max_record_bytes = 65536;
/// \brief The most bytes one decoded record delta may rebuild: head, tail and every record's
///   bytes, plus k_record_object_charge for every section record.
inline constexpr std::size_t k_max_rebuilt_snapshot_bytes = std::size_t{1} << 20;
/// \brief The bytes every decoded section record charges against k_max_rebuilt_snapshot_bytes
///   for its SnapshotRecord object, the same on every platform; at least sizeof(SnapshotRecord),
///   so the charge bounds the allocation.
inline constexpr std::size_t k_record_object_charge = 32;
static_assert(sizeof(SnapshotRecord) <= k_record_object_charge);

/// \brief How encodeRecordDelta and decodeRecordDelta write the entries of the agent section
///   (RecordSection::k_agents). The head, the tail and every other section are written the same
///   way under both.
enum class AgentEntryCoding : std::uint8_t {
    /// Agent entries as every other section's: marker 0, or marker m >= 1 with L = m - 1 bytes
    /// by tokens.
    k_bytes,
    /// Agent entries: marker 0 as k_bytes; marker 1 a field body; marker m >= 2 L = m - 2 bytes
    /// by tokens (a byte body).
    k_fields,
};

/// \brief The most whole ticks between a base and a target head over which k_fields
///   extrapolates an agent's position.
inline constexpr std::int64_t k_max_extrapolated_ticks = 1024;

/// \brief Encodes `target` as edits against `base`, record by record, each record matched to the
///   base record with the same key in the same section.
/// \detail Format (all multi-byte integers are unsigned LEB128 varints: 7 bits per byte, least
///   significant group first, high bit set on every byte but the last, at most 10 bytes):
///   `delta := body(head) section*6 body(tail)`, sections in RecordSection order;
///   `section := varint count, then per target record in order: varint key, body`;
///   `body := varint marker`; marker 0: the record is byte for byte its base record; marker m >= 1:
///   the record has L = m - 1 bytes, written by tokens.
///   The base record of a section entry is the FIRST base record with that key in that section;
///   the base of head and tail is the base's head and tail; a missing base record is empty.
///   pad(base) is the base record followed by as many zero bytes as needed.
///   `token := u8 t [varint if t>>4 == 15] [varint if (t&15) == 15] literal bytes`: zero run
///   z = t>>4 (15 + the first varint when the nibble is 15), literal run l = t&15 (15 + the next
///   varint when the nibble is 15); the token writes z bytes of pad(base) then l bytes of
///   pad(base) XOR literal at the current position. Tokens follow until exactly L bytes exist.
///   Canonical form written here: marker 0 exactly when the record equals an existing base
///   record (head and tail always have one, possibly empty; a section entry has one only when
///   its key is in the base section); otherwise tokens alternate maximal runs, each zero run the
///   maximal run of bytes equal to pad(base), each literal run the maximal run of differing bytes
///   after it; only the last token may have l = 0, and no token has z = l = 0. So a record equal
///   to its base costs its key varint plus one byte, and `encodeRecordDelta(r, r)` is
///   `1 + sum over sections of (varint(count) + sum over records of (varint(key) + 1)) + 1`
///   bytes. Deterministic.
/// \pre head, tail and every record of `target` are at most k_max_record_bytes long, and the
///   bytes of head, tail and every record plus k_record_object_charge per section record total
///   at most k_max_rebuilt_snapshot_bytes (a larger target writes a delta decodeRecordDelta
///   rejects). The same precondition holds for both codings.
/// \detail The format above is the k_bytes format. With `agent_coding` == k_fields, each agent
///   entry with target record T is written as:
///   - when its key has a base record B (the first with that key in the base's agent section)
///     and T equals B: marker 0;
///   - else when the entry is eligible (below) and the field body's length (1 for marker 1 plus
///     its tokens) is at most the byte body's length (varint(L + 2) plus the tokens k_bytes
///     writes against B, L = |T|): marker 1 followed by the field body;
///   - else the byte body: varint(L + 2) followed by the tokens k_bytes writes (against B, or
///     against empty when the key has no base record).
///   Eligible: B exists, readSnapshotHead(base.head) and readSnapshotHead(target.head) both have
///   a value, and agentRecordLayout(base head's sections, B) and agentRecordLayout(target head's
///   sections, T) both have a value with equal `fields`.
///   Field body := tokens (the grammar and canonical form above) of the residual image R against
///   an empty base, until exactly |B| bytes exist. R has |B| bytes; for every field f of B's
///   layout (offset o, width w bytes): t = the unsigned little-endian value of T's bytes
///   [o, o + w), p = the prediction of f, d = (t - p) mod 2^(8w) read as a w-byte two's
///   complement value, and R's bytes [o, o + w) = zigzag(d) (varint.hpp; below 2^(8w))
///   little-endian. A field equal to its prediction is w zero bytes of R.
///   Prediction: B's value of the field, except for the three position fields
///   (layout.position + a, a = 0, 1, 2): p = (B.pos_a + q_a) mod 2^64 with
///   q_a = ((k - 1) * B.vel_a + (k + 1) * T.vel_a) / (2 * (1e9 / k_physics_tick_ns)), divided
///   truncating toward zero, where pos_a and vel_a are the signed i64 values of the position and
///   velocity fields (layout.velocity + a) and k = (target tick_ns - base tick_ns) /
///   k_physics_tick_ns from the two heads. q_a = 0 unless the target tick is after the base tick,
///   their difference is a whole multiple of k_physics_tick_ns, k <= k_max_extrapolated_ticks,
///   and |B.vel_a| and |T.vel_a| are both at most k_max_wire_speed_mm_s. (q is the travel of a
///   body whose velocity changes linearly from B's to T's over k velocity-then-position ticks.)
///   Consequences: an entry costs at most one byte more than under k_bytes, so
///   `encodeRecordDelta(b, t, k_fields).size() <= encodeRecordDelta(b, t, k_bytes).size()` plus
///   the number of agent entries of t; when a head does not read, every agent entry is marker 0
///   or a byte body. A record equal to its base costs its key varint plus one byte under both
///   codings, so the identical-records formula above holds for both. Deterministic.
[[nodiscard]] std::vector<std::byte> encodeRecordDelta(
    SnapshotRecords const& base, SnapshotRecords const& target,
    AgentEntryCoding agent_coding = AgentEntryCoding::k_bytes);

/// \brief The heads of a base and a target, read through readSnapshotHead.
struct RecordHeads {
    SnapshotHead base;
    SnapshotHead target;
};

/// \brief Both heads, or nullopt when either does not read (readSnapshotHead). Pure.
[[nodiscard]] std::optional<RecordHeads> readRecordHeads(std::span<std::byte const> base_head,
                                                         std::span<std::byte const> target_head);

/// \brief Appends `body(target)` against `base` as encodeRecordDelta writes a head or a tail:
///   one byte 0 when they are equal, else varint(L + 1) and the tokens.
/// \pre `target` is at most k_max_record_bytes long.
void appendRecordBody(std::vector<std::byte>& out, std::span<std::byte const> base,
                      std::span<std::byte const> target);

/// \brief Appends one section entry: varint(target.key), then the body encodeRecordDelta writes
///   for `target` in `section` when `base` is the base record with that key.
/// \detail `base` null: the base has no record with that key. `heads` matters only for
///   RecordSection::k_agents under k_fields; empty then means that a head did not read, so the
///   entry is marker 0 or a byte body. The bytes depend on the arguments alone, and an entry is
///   a whole number of bytes, so entries may be stored, shared and joined freely:
///   encodeRecordDelta(b, t, c) is body(head), then per section its count and these entries in
///   order, then body(tail). `base->key` is not read.
/// \pre `target.bytes` is at most k_max_record_bytes long.
void appendRecordEntry(std::vector<std::byte>& out, RecordSection section,
                       SnapshotRecord const* base, SnapshotRecord const& target,
                       AgentEntryCoding agent_coding, std::optional<RecordHeads> const& heads);

/// \brief Encoded section entries remembered across encodeRecordDelta calls, so that an entry
///   seen before is not encoded again. Not thread-safe.
class RecordDeltaMemo {
   public:
    /// \brief Forgets every remembered entry.
    void clear();

    /// \brief The number of remembered entries: one per distinct entry input (see the
    ///   memo overload of encodeRecordDelta) seen since construction or the last clear().
    [[nodiscard]] std::size_t size() const;

   private:
    friend std::vector<std::byte> encodeRecordDelta(SnapshotRecords const& base,
                                                    SnapshotRecords const& target,
                                                    AgentEntryCoding agent_coding,
                                                    RecordDeltaMemo& memo);
    friend std::vector<std::vector<std::byte>> encodeRecordDeltaParts(SnapshotRecords const& base,
                                                                      SnapshotRecords const& target,
                                                                      AgentEntryCoding agent_coding,
                                                                      RecordDeltaMemo& memo,
                                                                      std::size_t max_part_bytes);

    /// \brief The encoded entries (key varint and body) of every section of `target` against
    ///   `base`, indexed by RecordSection and in target order, reusing and remembering entries in
    ///   `memo` as the memo overload of encodeRecordDelta does.
    static std::vector<std::vector<std::vector<std::byte>>> encodeEntries(
        SnapshotRecords const& base, SnapshotRecords const& target, AgentEntryCoding agent_coding,
        RecordDeltaMemo& memo);

    /// \brief The hashed part of an entry input.
    struct Key {
        std::uint8_t section = 0;
        std::uint64_t key = 0;
        AgentEntryCoding coding = AgentEntryCoding::k_bytes;
        std::optional<SnapshotHead> base_head;
        std::optional<SnapshotHead> target_head;
        bool operator==(Key const&) const = default;
    };

    /// \brief Hashes every member of a Key.
    struct KeyHash {
        /// \brief The hash of `k`.
        std::size_t operator()(Key const& k) const;
    };

    /// \brief The compared part of an entry input and its encoded bytes.
    struct Entry {
        bool has_base = false;
        std::vector<std::byte> base;
        std::vector<std::byte> target;
        std::vector<std::byte> encoded;
    };

    std::unordered_map<Key, std::vector<Entry>, KeyHash> m_entries;
    std::size_t m_size = 0;
};

/// \brief encodeRecordDelta(base, target, agent_coding), reusing the entries `memo` remembers
///   and remembering the ones it encodes.
/// \detail The result equals `encodeRecordDelta(base, target, agent_coding)` byte for byte for
///   every content of `memo`, including entries remembered from calls with other bases, targets,
///   heads or codings. A section entry's input is: its section, its record key, `agent_coding`,
///   the bytes of the first base record with that key in that section (or that there is none),
///   the target record's bytes, and, in the agent section only, whether readSnapshotHead(base.head)
///   and readSnapshotHead(target.head) read and, for each that does, its tick and
///   agentLayoutSections of its sections (the other section bits do not change an agent entry).
///   An entry whose input equals a remembered one reuses its bytes;
///   any other is encoded and remembered, adding 1 to `memo.size()`. Head and tail bodies and
///   section counts are not remembered. The memo keeps copies of the record bytes it was given and
///   grows until clear().
/// \pre as encodeRecordDelta(base, target, agent_coding).
[[nodiscard]] std::vector<std::byte> encodeRecordDelta(SnapshotRecords const& base,
                                                       SnapshotRecords const& target,
                                                       AgentEntryCoding agent_coding,
                                                       RecordDeltaMemo& memo);

/// \brief `target` as record-delta parts against `base`, each decodable alone, packed to at most
///   `max_part_bytes` bytes where possible; encoded through `memo` as the memo overload of
///   encodeRecordDelta does.
/// \detail Every part P[i] is `encodeRecordDelta(base, S[i], agent_coding, memo)` of a sub-target
///   S[i] whose head is `target.head`, whose tail is `target.tail` for i == 0 and empty otherwise,
///   and whose sections hold a run of target entries: S[0] holds every deployable, flag and rubber
///   patch entry of `target`; then agent entries in target order, then projectile entries, then
///   explosion entries are placed greedily: each goes into the open part when that part's encoded
///   size with it is at most `max_part_bytes`, else into a new part, which becomes the open one.
///   So `joinRecordParts` of the decoded parts in index order equals `target`, and for every i,
///   `decodeRecordDelta(base, P[i], agent_coding)` is S[i]. Every part with i >= 1 holds at least
///   one entry. `|P[i]| <= max_part_bytes` for every part, except P[0] when the head, the frame
///   entries (deployables, flags, rubber patches) and the tail alone exceed it (P[0] then holds no
///   agent, projectile or explosion entry), and a part holding exactly one entry that alone
///   exceeds it. Returns at least one part (P[0], possibly with no entries). Deterministic for a
///   given memo content (the bytes do not depend on it, as for the memo overload).
/// \pre as encodeRecordDelta(base, target, agent_coding); the result has at most 255 parts
///   (std::length_error otherwise).
[[nodiscard]] std::vector<std::vector<std::byte>> encodeRecordDeltaParts(
    SnapshotRecords const& base, SnapshotRecords const& target, AgentEntryCoding agent_coding,
    RecordDeltaMemo& memo, std::size_t max_part_bytes);

/// \brief The records of several decoded parts of one snapshot: head and tail of `parts[0]`, each
///   section the concatenation of that section of every part in the given order. Empty `parts`
///   gives SnapshotRecords{}. Pure.
[[nodiscard]] SnapshotRecords joinRecordParts(std::span<SnapshotRecords const> parts);

/// \brief Rebuilds the target of encodeRecordDelta(base, target, agent_coding) from `base` and
///   the delta: `decodeRecordDelta(b, encodeRecordDelta(b, t, c), c) == t` for both codings and
///   every b and t within the encoder's precondition.
/// \detail Hostile input is expected: every length and count is checked before anything is
///   allocated or copied. Decoding against another base than the encoder's is memory-safe and
///   either throws or returns some records. Every rebuilt byte is a byte of pad(base record) or
///   pad(base record) XOR a literal, so the result equals the encoder's target exactly when, for
///   every body the delta holds: with marker m >= 1 (length L = m - 1), pad of the base record
///   this decode uses equals pad of the one the encoder used over the first L bytes; with marker
///   0 on a section entry, the base record this decode uses (the first with that key) exists and
///   equals the encoder's in full; with marker 0 on head or tail, the base's head or tail equals
///   the encoder's in full.
/// \throws std::runtime_error on a read past the end of `delta`; a varint longer than 10 bytes or
///   above UINT64_MAX; marker 0 for a section entry whose key has no record in that section of
///   `base`; a record length L above k_max_record_bytes; a token with z = l = 0; a token that runs
///   past L; a section count above the remaining byte count / 2; a rebuilt total above
///   k_max_rebuilt_snapshot_bytes, counting the bytes of head, tail and every record plus
///   k_record_object_charge per section record, each charged before it is allocated; bytes left
///   after the tail. With k_fields also on an agent entry's marker 1 when its key has no base
///   record, either head does not read, or the base record has no layout.
/// \detail The paragraphs above describe k_bytes. With k_fields, an agent entry's marker 1 needs
///   the base record B (first with the key), readSnapshotHead of base.head and of the already
///   decoded target head, and agentRecordLayout(base head's sections, B); R is rebuilt by tokens
///   against an empty base until |B| bytes exist (|B| charged against
///   k_max_rebuilt_snapshot_bytes before it is allocated); every field but the positions is
///   t = (p + unzigzag(z)) mod 2^(8w), with z the w-byte unsigned value of R at the field; the
///   positions come last, with T's velocity the one just rebuilt. Marker m >= 2 is a byte body
///   of L = m - 2. A delta decoded with the other coding than it was encoded with is memory-safe;
///   when at least one of its agent entries has a marker other than 0, it throws or returns
///   records unequal to the encoder's target.
[[nodiscard]] SnapshotRecords decodeRecordDelta(
    SnapshotRecords const& base, std::vector<std::byte> const& delta,
    AgentEntryCoding agent_coding = AgentEntryCoding::k_bytes);

}  // namespace unbound
