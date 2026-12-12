/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <limits>
#include <span>

#include "unbound/state/controls.hpp"

// The host's exactly-once rule for authored actions arriving on more than one path.
namespace unbound {

/// \brief The host's duplicate rule for one run of authored actions arriving on any path.
/// \detail Returns true, and raises `taken_seq` to the run's highest seq, when `run` is
///   non-empty and its lowest seq is above `taken_seq`; returns false and leaves `taken_seq`
///   unchanged otherwise (an empty run, or one whose lowest seq is at/below `taken_seq`: a copy
///   of a run already taken, or of one that can no longer be accepted). The seqs need not be
///   sorted. Pure apart from `taken_seq`.
[[nodiscard]] bool takeIfFresh(std::span<AgentAction const> run, std::uint64_t& taken_seq);

/// \brief The seq floor a Welcome names for a joiner whose action watermark is `taken_seq`:
///   `taken_seq + 1`, or 2^64 - 1 when `taken_seq` is 2^64 - 1 (no wrap). Pure.
[[nodiscard]] constexpr std::uint64_t actionSeqFloor(std::uint64_t taken_seq) {
    return taken_seq == std::numeric_limits<std::uint64_t>::max() ? taken_seq : taken_seq + 1;
}

}  // namespace unbound
