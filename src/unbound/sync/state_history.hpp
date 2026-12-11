/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <deque>
#include <utility>

#include "unbound/common/units.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// One recorded tick: the WorldState *after* the tick, plus the WorldInput
/// that produced it. Replaying `input` from a prior entry's `state` through
/// stepWorld reproduces this entry's `state` exactly (see state_history_test)
/// when the tick judged no late action; a tick with one also read the earlier
/// entries as stepWorld's `late_frames` (GameServer::tick).
struct HistoryEntry {
    WorldState state;
    WorldInput input;
};

/// A bounded ring of recent HistoryEntry (oldest dropped once capacity is
/// exceeded) -- the substrate for rollback/rewind/fast-forward/spectating and
/// for replaying forward from a server snapshot correction. Unlike
/// SnapshotBuffer (single-slot, latest-wins), this keeps a window of history.
/// Not thread-safe on its own -- owned by whichever thread runs the sim.
/// @pre Ticks recorded via record() are monotonically increasing within one
/// continuous simulation; a clock reset (e.g. respawn) must clear() first, as
/// two entries sharing a tick are ambiguous to at().
class StateHistory {
   public:
    /// Capacity is clamped to at least 1 if `capacity` is 0.
    explicit StateHistory(std::size_t capacity) : m_capacity(capacity == 0 ? 1 : capacity) {}

    /// Appends an entry, evicting the oldest if that would exceed capacity.
    void record(WorldState state, WorldInput input) {
        m_entries.push_back(HistoryEntry{std::move(state), std::move(input)});
        while (m_entries.size() > m_capacity) m_entries.pop_front();
    }

    void clear() { m_entries.clear(); }
    bool empty() const { return m_entries.empty(); }
    std::size_t size() const { return m_entries.size(); }
    std::size_t capacity() const { return m_capacity; }

    /// @pre Not empty().
    HistoryEntry const& oldest() const { return m_entries.front(); }
    /// @pre Not empty().
    HistoryEntry const& newest() const { return m_entries.back(); }

    /// The entry recorded at `tick`, or nullptr if no longer retained (or
    /// never recorded). Linear scan over the bounded ring -- fine at these
    /// sizes; replace with a tick->index map if the window ever grows large.
    HistoryEntry const* at(TickPoint tick) const {
        for (HistoryEntry const& entry : m_entries) {
            if (toNanos(entry.state.tick) == toNanos(tick)) return &entry;
        }
        return nullptr;
    }

    /// Record-ordered iteration (oldest -> newest), e.g. to replay forward.
    std::deque<HistoryEntry>::const_iterator begin() const { return m_entries.begin(); }
    std::deque<HistoryEntry>::const_iterator end() const { return m_entries.end(); }

   private:
    std::size_t m_capacity;
    std::deque<HistoryEntry> m_entries;
};

}  // namespace unbound
