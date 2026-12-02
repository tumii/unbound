/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/snapshot_records.hpp"

namespace unbound {

std::vector<std::byte> joinSnapshotRecords(SnapshotRecords const& records) {
    std::size_t total = records.head.size() + records.tail.size() + 4 * k_record_section_count;
    for (auto const& section : records.sections)
        for (SnapshotRecord const& r : section) total += r.bytes.size();
    std::vector<std::byte> out;
    out.reserve(total);
    out.insert(out.end(), records.head.begin(), records.head.end());
    for (auto const& section : records.sections) {
        auto const count = static_cast<std::uint32_t>(section.size());
        for (int i = 0; i < 4; ++i)
            out.push_back(static_cast<std::byte>((count >> (8 * i)) & 0xFF));
        for (SnapshotRecord const& r : section)
            out.insert(out.end(), r.bytes.begin(), r.bytes.end());
    }
    out.insert(out.end(), records.tail.begin(), records.tail.end());
    return out;
}

}  // namespace unbound
