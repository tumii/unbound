#pragma once

#include <cstddef>
#include <vector>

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
///   rejects).
[[nodiscard]] std::vector<std::byte> encodeRecordDelta(SnapshotRecords const& base,
                                                       SnapshotRecords const& target);

/// \brief Rebuilds the target of encodeRecordDelta(base, target) from `base` and the delta:
///   `decodeRecordDelta(b, encodeRecordDelta(b, t)) == t` for every b and t within the encoder's
///   precondition.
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
///   after the tail.
[[nodiscard]] SnapshotRecords decodeRecordDelta(SnapshotRecords const& base,
                                                std::vector<std::byte> const& delta);

}  // namespace unbound
