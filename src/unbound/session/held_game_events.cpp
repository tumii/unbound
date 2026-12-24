/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/held_game_events.hpp"

#include <utility>

namespace unbound {

namespace {

/// \brief Whether map generation `a` is newer than `b`: their signed 32-bit difference is above 0.
bool newerGeneration(std::uint32_t a, std::uint32_t b) {
    return static_cast<std::int32_t>(a - b) > 0;
}

}  // namespace

bool HeldGameEvents::hold(std::vector<std::byte> const& batch, std::uint32_t batch_generation,
                          std::uint32_t held_generation, bool delayed) {
    bool const waits = newerGeneration(batch_generation, held_generation) ||
                       (delayed && batch_generation == held_generation);
    if (!waits) return false;
    if (m_batches.size() < k_held_game_event_batches) {
        m_batches.push_back(Batch{.generation = batch_generation, .bytes = batch});
    }
    return true;
}

std::vector<std::vector<std::byte>> HeldGameEvents::take(std::uint32_t generation) {
    std::vector<std::vector<std::byte>> taken;
    std::vector<Batch> kept;
    for (Batch& batch : m_batches) {
        if (batch.generation == generation) {
            taken.push_back(std::move(batch.bytes));
        } else if (newerGeneration(batch.generation, generation)) {
            kept.push_back(std::move(batch));
        }
    }
    m_batches = std::move(kept);
    return taken;
}

void HeldGameEvents::clear() { m_batches.clear(); }

std::size_t HeldGameEvents::size() const { return m_batches.size(); }

}  // namespace unbound
