/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/ring.hpp"

#include <cstddef>
#include <iterator>
#include <optional>
#include <utility>

namespace unbound::replay {

void Ring::push(std::vector<Record> records) {
    for (Record& record : records) m_records.push_back(std::move(record));
    if (m_records.empty()) return;
    NanosecondI64 const threshold = m_records.back().time - m_span;
    std::optional<std::size_t> cut;
    for (std::size_t i = 0; i < m_records.size() && m_records[i].time <= threshold; ++i) {
        if (m_records[i].kind == RecordKind::k_world_key) cut = i;
    }
    if (cut && *cut > 0) {
        m_records.erase(m_records.begin(),
                        std::next(m_records.begin(), static_cast<std::ptrdiff_t>(*cut)));
    }
}

}  // namespace unbound::replay
