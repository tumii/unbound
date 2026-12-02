/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/snapshot_baselines.hpp"
#include "src/unbound/net/snapshot_intake.hpp"
#include "unbound/common/units.hpp"

namespace unbound {

/// \brief A test client's cadence-snapshot receiver over SnapshotIntake: yields each snapshot
///   tick once all its parts have arrived. Test-only.
class TestSnapshotReceiver {
   public:
    /// \brief Takes one received datagram; returns the decoded snapshot when it is a
    ///   k_snapshot_part after which the newest held tick with part 0 is complete and newer than
    ///   every tick returned since the last map generation change; nullopt otherwise (other
    ///   message types, incomplete ticks, parts the intake ignores).
    /// \detail A k_welcome sets the intake's map generation to the Welcome's, as the session
    ///   does; a Welcome of a new generation also forgets the newest returned tick. On a return,
    ///   every complete held tick is remembered as a baseline and queued for takeAcks().
    /// \throws std::runtime_error as SnapshotIntake::add or decodeWelcomeMapGeneration.
    std::optional<ReceivedSnapshot> receive(std::vector<std::byte> const& datagram) {
        MessageType const type = messageType(datagram);
        if (type == MessageType::k_welcome) {
            std::uint32_t const generation = decodeWelcomeMapGeneration(datagram);
            if (generation != m_intake.mapGeneration()) m_last_ns = -1;
            m_intake.setMapGeneration(generation);
            return std::nullopt;
        }
        if (type != MessageType::k_snapshot_part) return std::nullopt;
        m_intake.add(datagram);
        std::optional<ReceivedSnapshot> received = m_intake.takeNewest(m_last_ns);
        if (!received || !received->complete) return std::nullopt;
        m_last_ns = toNanos(received->world.tick);
        for (std::int64_t const tick : m_intake.rememberComplete()) m_acks.push_back(tick);
        return received;
    }

    /// \brief The ticks remembered since the last call, ascending (the ones a client acks).
    std::vector<std::int64_t> takeAcks() {
        std::vector<std::int64_t> acks;
        acks.swap(m_acks);
        return acks;
    }

   private:
    SnapshotIntake m_intake;
    std::int64_t m_last_ns = -1;
    std::vector<std::int64_t> m_acks;
};

}  // namespace unbound
