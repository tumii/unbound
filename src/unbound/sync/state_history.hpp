#pragma once

#include <cstddef>
#include <deque>
#include <utility>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/world_state.hpp"

namespace unbound {

// One recorded tick: the WorldState *after* the tick, plus the WorldInput that
// produced it (i.e. the input applied to the previous entry's state). Storing
// both is what lets the sim rewind to any retained tick and re-simulate
// forward deterministically (rollback), or be scrubbed for spectating -- given
// an entry's state, replaying the recorded inputs of the following ticks
// reproduces their states exactly (see state_history_test).
struct HistoryEntry {
    WorldState state;
    WorldInput input;
};

// A bounded ring of recent HistoryEntry (oldest dropped once capacity is
// exceeded). This is the structure SnapshotBuffer (single-slot, latest-wins)
// deliberately is not: it keeps a *window of history*, which rollback / rewind
// / fast-forward / spectating all need, and which the server-snapshot
// correction path replays forward from. Not thread-safe on its own -- it's
// owned by whichever thread runs the sim.
//
// Ticks are assumed monotonic within one continuous simulation. A respawn that
// resets the sim clock should clear() the history first -- two entries with the
// same tick value are otherwise ambiguous to at().
class StateHistory {
   public:
    explicit StateHistory(std::size_t capacity) : m_capacity(capacity == 0 ? 1 : capacity) {}

    // Appends an entry, evicting the oldest if that would exceed capacity.
    void record(WorldState state, WorldInput input) {
        m_entries.push_back(HistoryEntry{std::move(state), std::move(input)});
        while (m_entries.size() > m_capacity) m_entries.pop_front();
    }

    void clear() { m_entries.clear(); }
    bool empty() const { return m_entries.empty(); }
    std::size_t size() const { return m_entries.size(); }
    std::size_t capacity() const { return m_capacity; }

    HistoryEntry const& oldest() const { return m_entries.front(); }
    HistoryEntry const& newest() const { return m_entries.back(); }

    // The entry recorded at `tick`, or nullptr if no longer retained (or never
    // recorded). Linear scan over the bounded ring -- fine at these sizes; a
    // tick->index map can replace it if the window ever grows large.
    HistoryEntry const* at(TickPoint tick) const {
        for (HistoryEntry const& entry : m_entries) {
            if (toNanos(entry.state.tick) == toNanos(tick)) return &entry;
        }
        return nullptr;
    }

    // Record-ordered iteration (oldest -> newest), e.g. to replay forward.
    std::deque<HistoryEntry>::const_iterator begin() const { return m_entries.begin(); }
    std::deque<HistoryEntry>::const_iterator end() const { return m_entries.end(); }

   private:
    std::size_t m_capacity;
    std::deque<HistoryEntry> m_entries;
};

}  // namespace unbound
