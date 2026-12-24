/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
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
    /// Agent entries: varint key, then the body appendAgentBody (sync/agent_entry.hpp) writes.
    k_fields,
};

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
/// \detail The format above is the k_bytes format. With `agent_coding` == k_fields each agent entry
///   is varint(key) followed by appendAgentBody(first base record with the key, or none; the
///   target record; both heads as readSnapshotHead reads them). An agent equal to its base costs
///   its key varint plus one byte under both codings, so the identical-records formula above holds
///   for both. Every other section, the head and the tail are written alike under both.
///   Deterministic.
[[nodiscard]] std::vector<std::byte> encodeRecordDelta(
    SnapshotRecords const& base, SnapshotRecords const& target,
    AgentEntryCoding agent_coding = AgentEntryCoding::k_bytes);

/// \brief The heads of a base and a target, read through readSnapshotHead.
struct RecordHeads {
    /// Empty when there is no base snapshot or its head does not read.
    std::optional<SnapshotHead> base;
    SnapshotHead target;
};

/// \brief The heads, or nullopt when the target's does not read (readSnapshotHead). Pure.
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
///   RecordSection::k_agents under k_fields; empty then means that the target's head did not read,
///   and a record that differs from its base is stored whole. The bytes depend on the arguments
///   alone, and an entry is a whole number of bytes, so entries may be stored, shared and joined
///   freely: encodeRecordDelta(b, t, c) is body(head), then per section its count and these entries
///   in order, then body(tail). `base->key` is not read.
/// \pre `target.bytes` is at most k_max_record_bytes long.
void appendRecordEntry(std::vector<std::byte>& out, RecordSection section,
                       SnapshotRecord const* base, SnapshotRecord const& target,
                       AgentEntryCoding agent_coding, std::optional<RecordHeads> const& heads);

/// \brief The records of several decoded parts of one snapshot: head and tail of `parts[0]`, each
///   section the concatenation of that section of every part in the given order. Empty `parts`
///   gives SnapshotRecords{}. Pure.
[[nodiscard]] SnapshotRecords joinRecordParts(std::span<SnapshotRecords const> parts);

/// \brief Rebuilds the target of encodeRecordDelta(base, target, agent_coding) from `base` and
///   the delta: `decodeRecordDelta(b, encodeRecordDelta(b, t, c), c) == t` for both codings and
///   every b and t within the encoder's precondition.
/// \detail Hostile input is expected: every length and count is checked before anything is
///   allocated or copied. Decoding against another base than the encoder's is memory-safe and
///   either throws or returns some records. Every byte rebuilt from a byte body is a byte of
///   pad(base record) or pad(base record) XOR a literal, so the result equals the encoder's target
///   exactly when, for every body the delta holds: with marker m >= 1 (length L = m - 1), pad of
///   the base record this decode uses equals pad of the one the encoder used over the first L
///   bytes; with marker 0 on a section entry, the base record this decode uses (the first with that
///   key) exists and equals the encoder's in full; with marker 0 on head or tail, the base's head
///   or tail equals the encoder's in full; and, for agent entries under k_fields, as readAgentBody
///   says.
/// \throws std::runtime_error on a read past the end of `delta`; a varint longer than 10 bytes or
///   above UINT64_MAX; marker 0 for a section entry whose key has no record in that section of
///   `base`; a record length L above k_max_record_bytes; a token with z = l = 0; a token that runs
///   past L; a section count above the remaining byte count / 2; a rebuilt total above
///   k_max_rebuilt_snapshot_bytes, counting the bytes of head, tail and every record plus
///   k_record_object_charge per section record, each checked against the limit before it is
///   allocated; bytes left after the tail. With k_fields also whatever readAgentBody throws on an
///   agent entry; a record it returns counts against k_max_rebuilt_snapshot_bytes like any other.
/// \detail With k_fields an agent entry is its key and the body readAgentBody reads, given the
///   first base record with the key (or none), the base's head and the already decoded target head
///   as readRecordHeads reads them, and as its longest record the smaller of k_max_record_bytes and
///   what is left of k_max_rebuilt_snapshot_bytes. A delta decoded with the other coding than it
///   was encoded with is memory-safe: it throws or returns some records.
[[nodiscard]] SnapshotRecords decodeRecordDelta(
    SnapshotRecords const& base, std::vector<std::byte> const& delta,
    AgentEntryCoding agent_coding = AgentEntryCoding::k_bytes);

}  // namespace unbound
