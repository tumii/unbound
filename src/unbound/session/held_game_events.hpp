/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace unbound {

/// \brief The most batches HeldGameEvents keeps.
inline constexpr std::size_t k_held_game_event_batches = 256;

/// \brief Event batches that arrived before the Welcome of the world they belong to. Not
///   thread-safe.
class HeldGameEvents {
   public:
    /// \brief Takes `batch` when the client cannot use it yet; returns whether it did.
    /// \param batch_generation The batch's map generation.
    /// \param held_generation The map generation the client holds.
    /// \param delayed Whether the client watches the delayed match.
    /// \detail True when `batch_generation` is newer than `held_generation` (the signed 32-bit
    ///   difference is above 0, so it holds across the wrap), or when they are equal and `delayed`
    ///   is true. False otherwise: the caller handles the batch now. With k_held_game_event_batches
    ///   batches kept, a further one is dropped and the result is still true.
    bool hold(std::vector<std::byte> const& batch, std::uint32_t batch_generation,
              std::uint32_t held_generation, bool delayed);

    /// \brief Removes and returns, in arrival order, the kept batches of `generation`; drops older
    ///   ones and keeps newer ones (older and newer as in hold).
    [[nodiscard]] std::vector<std::vector<std::byte>> take(std::uint32_t generation);

    /// \brief Drops everything kept.
    void clear();

    /// \brief How many batches are kept.
    [[nodiscard]] std::size_t size() const;

   private:
    struct Batch {
        std::uint32_t generation = 0;
        std::vector<std::byte> bytes;
    };

    std::vector<Batch> m_batches;
};

}  // namespace unbound
