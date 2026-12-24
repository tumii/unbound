/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/sync/snapshot_records.hpp"

namespace unbound {

/// \brief The most parts one snapshot may have: the part header counts them in one byte.
inline constexpr std::size_t k_max_delta_parts = 255;

/// \brief The encoded entries of one section, back to back in target order.
struct EncodedSection {
    std::vector<std::byte> bytes;
    /// The offset in `bytes` after each entry: never decreasing, the last equal to bytes.size().
    /// Two equal offsets in a row, or a first offset of 0, are an empty entry; it counts as an
    /// entry like any other.
    std::vector<std::size_t> ends;
};

/// \brief The bytes of entry `index`.
/// \pre index < section.ends.size().
[[nodiscard]] std::span<std::byte const> entryBytes(EncodedSection const& section,
                                                    std::size_t index);

/// \brief The bytes one viewer gets in place of the shared entry `index`.
struct EntryReplacement {
    std::size_t index = 0;
    std::vector<std::byte> bytes;
};

/// \brief One section as one viewer gets it: the shared entries, some of them replaced.
struct SectionEntries {
    /// Null: the section has no entries.
    EncodedSection const* shared = nullptr;
    /// Ascending, distinct indices below shared->ends.size().
    std::vector<EntryReplacement> replacements;
};

/// \brief Cuts one viewer's encoded sections into parts of at most `max_part_bytes` bytes where
///   possible; nullopt when that takes more than k_max_delta_parts parts.
/// \detail A part is `head_body`, then for each section in RecordSection order varint(count) and
///   its entries, then `tail_body`. Part 0 holds every deployable, flag and rubber patch entry.
///   Then agent, projectile and explosion entries, in that order and in index order, go into the
///   open part when its size with the entry is at most `max_part_bytes`, else into a new part,
///   which becomes the open one. Sizes are those of the replaced bytes where an entry is
///   replaced. So the entries of all parts, in part order, are the viewer's entries in order; every
///   part but part 0 holds at least one entry; a part exceeds the limit only when it holds a
///   single entry, or when it is part 0 and head, frame entries, counts and tail alone exceed the
///   limit (it then holds no agent, projectile or explosion entry). There is always a part 0,
///   possibly without entries. Pure.
/// \pre every `shared` pointer that is set stays valid during the call; `replacements` as
///   documented there, and empty where `shared` is null.
[[nodiscard]] std::optional<std::vector<std::vector<std::byte>>> packDeltaParts(
    std::span<std::byte const> head_body,
    std::array<SectionEntries, k_record_section_count> const& sections,
    std::span<std::byte const> tail_body, std::size_t max_part_bytes);

}  // namespace unbound
