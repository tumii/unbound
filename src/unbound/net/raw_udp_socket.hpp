/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.
/// \file raw_udp_socket.hpp
/// \brief A plain loopback UDP socket for tests that forge or read datagrams on the wire.

#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/platform/socket_types.hpp"

namespace unbound {

/// \brief A loopback UDP socket for datagrams as they are on the wire; closes on destruction.
///   Neither copied nor moved.
class RawUdpSocket {
   public:
    /// \brief A datagram and the loopback port it came from.
    struct Received {
        std::uint16_t from_port = 0;
        std::vector<std::byte> bytes;
    };

    /// \brief A socket that is not open yet.
    RawUdpSocket() = default;
    RawUdpSocket(RawUdpSocket const&) = delete;
    RawUdpSocket& operator=(RawUdpSocket const&) = delete;
    /// \brief Closes the socket if it is open.
    ~RawUdpSocket();

    /// \brief Opens the socket on a free port of 127.0.0.1; false when the machine refuses.
    /// \detail `receive_wait` is how long a receive waits for a datagram; 0 = not at all
    ///   (non-blocking).
    /// \pre Called at most once; `receive_wait >= 0`.
    [[nodiscard]] bool open(std::chrono::milliseconds receive_wait = std::chrono::milliseconds{
                                100});

    /// \brief The bound port.
    /// \pre open() returned true (for every member below too).
    [[nodiscard]] std::uint16_t port() const;

    /// \brief Sends `datagram` to 127.0.0.1:`to_port`; a refused send is ignored.
    void sendTo(std::uint16_t to_port, std::vector<std::byte> const& datagram) const;

    /// \brief The next datagram, or nullopt when none came within the wait.
    /// \detail An empty datagram is returned with no bytes.
    [[nodiscard]] std::optional<Received> receiveFrom();

    /// \brief receiveFrom() without the port.
    [[nodiscard]] std::optional<std::vector<std::byte>> recv();

   private:
    platform::SocketHandle m_fd = platform::k_invalid_socket;
    std::vector<std::byte> m_buffer = std::vector<std::byte>(65536);
};

}  // namespace unbound
