/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <deque>
#include <vector>

#include "src/unbound/replay/replay_format.hpp"

namespace unbound::replay {

/// \brief The most recent span of a record stream, cut only at world keys, so the kept records
///   always start with a keyframe group once the span is exceeded.
class Ring {
   public:
    /// \brief An empty ring keeping `span` of recording time (see push).
    /// \pre `span > 0`.
    explicit Ring(NanosecondI64 span) : m_span(span) {}

    /// \brief Appends `records` (non-decreasing times, continuing the ones already held), then
    ///   finds the last k_world_key whose time is <= newest time - span and drops every record
    ///   before it in order. Nothing is dropped while no such key exists. An empty `records` only
    ///   re-applies the cut (which then changes nothing).
    void push(std::vector<Record> records);

    /// \brief Drops every held record.
    void clear() { m_records.clear(); }

    /// \brief The held records, oldest first.
    [[nodiscard]] std::deque<Record> const& records() const { return m_records; }

   private:
    NanosecondI64 m_span;
    std::deque<Record> m_records;
};

}  // namespace unbound::replay
