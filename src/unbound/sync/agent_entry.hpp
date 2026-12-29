/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/sync/agent_model.hpp"
#include "src/unbound/sync/serialization.hpp"

// The body of one agent entry as a range-coded string:
//   body   := stream, then, when `raw` is 1, varint L and the L record bytes as they are
//   stream := [same] [raw] [the walk of agent_walk.hpp]
// `same` (the record equals its base record) is there only with a base record, `raw` (the record is
// stored whole) only when `same` is absent or 0, the walk only when `raw` is 0. The stream marks
// its own end, so the body holds no length, no kind and no key.
namespace unbound {

/// \brief Appends the body of one agent entry: `target` against `base`.
/// \detail `base` empty: the base has no record with this key. The body is a whole number of
///   bytes, depends on the arguments alone, and is read back by readAgentBody whatever follows it.
///   A target equal to its base takes exactly one byte. Every `target` round-trips. It is coded by
///   fields when `target_head` is set, readAgentFields cuts `target`, and, with a base, `base_head`
///   is set and readAgentFields cuts `base`; else it is stored whole and takes at most
///   |target| + 6 bytes. A body coded by fields has no such bound: a target the model finds
///   unlikely can take more bytes than its record. No heap use but the growth of `out`.
/// \pre target.size() <= 65536; `model` keeps AgentModel's invariant.
void appendAgentBody(std::vector<std::byte>& out, std::optional<std::span<std::byte const>> base,
                     std::span<std::byte const> target,
                     std::optional<SnapshotHead> const& base_head,
                     std::optional<SnapshotHead> const& target_head,
                     AgentModel const& model = shippedAgentModel());

/// \brief Reads one body at bytes[pos], moves `pos` past it and returns the record.
/// \detail With the arguments the encoder had it returns the encoder's target. With another base,
///   other heads or altered bytes it returns some record or throws; it never reads outside
///   `bytes`, and its work is bounded by a constant plus the record's length.
/// \pre pos <= bytes.size(); `model` keeps AgentModel's invariant.
/// \throws std::runtime_error when the body runs past the end of `bytes`; the record would be
///   longer than `max_bytes` (checked before it is allocated); it is coded by fields but
///   `target_head` is empty, or there is a base and `base_head` is empty or readAgentFields does
///   not cut the base; the walk or the coder throws. `pos` is then unspecified.
[[nodiscard]] std::vector<std::byte> readAgentBody(std::span<std::byte const> bytes,
                                                   std::size_t& pos,
                                                   std::optional<std::span<std::byte const>> base,
                                                   std::size_t max_bytes,
                                                   std::optional<SnapshotHead> const& base_head,
                                                   std::optional<SnapshotHead> const& target_head,
                                                   AgentModel const& model = shippedAgentModel());

}  // namespace unbound
