/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/raw_udp_socket.hpp"

#include <utility>

#include "src/unbound/platform/socket.hpp"
#include "src/unbound/platform/socket_os.hpp"

namespace unbound {

namespace {

/// \brief 127.0.0.1:`port` as the socket calls take it.
sockaddr_in loopback(std::uint16_t port) {
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    ::inet_pton(AF_INET, "127.0.0.1", &address.sin_addr);
    return address;
}

}  // namespace

RawUdpSocket::~RawUdpSocket() { platform::closeSocket(m_fd); }

bool RawUdpSocket::open(std::chrono::milliseconds receive_wait) {
    platform::initSockets();
    m_fd = platform::openUdpSocketNoInherit();
    if (!platform::isValidSocket(m_fd)) return false;
    sockaddr_in const local = loopback(0);
    if (::bind(m_fd, reinterpret_cast<sockaddr const*>(&local), sizeof(local)) != 0) return false;
    return receive_wait.count() == 0 ? platform::setNonBlocking(m_fd)
                                     : platform::setReceiveTimeout(m_fd, receive_wait);
}

std::uint16_t RawUdpSocket::port() const {
    sockaddr_in local{};
    platform::SocketLen len = sizeof(local);
    ::getsockname(m_fd, reinterpret_cast<sockaddr*>(&local), &len);
    return ntohs(local.sin_port);
}

void RawUdpSocket::sendTo(std::uint16_t to_port, std::vector<std::byte> const& datagram) const {
    sockaddr_in const to = loopback(to_port);
    ::sendto(m_fd, platform::sendBuffer(datagram.data()), platform::bufferLen(datagram.size()), 0,
             reinterpret_cast<sockaddr const*>(&to), sizeof(to));
}

std::optional<RawUdpSocket::Received> RawUdpSocket::receiveFrom() {
    sockaddr_in from{};
    platform::SocketLen from_len = sizeof(from);
    platform::SocketSSize const n = ::recvfrom(m_fd, platform::recvBuffer(m_buffer.data()),
                                               platform::bufferLen(m_buffer.size()), 0,
                                               reinterpret_cast<sockaddr*>(&from), &from_len);
    if (n < 0) return std::nullopt;
    return Received{ntohs(from.sin_port), {m_buffer.begin(), m_buffer.begin() + n}};
}

std::optional<std::vector<std::byte>> RawUdpSocket::recv() {
    std::optional<Received> received = receiveFrom();
    if (!received) return std::nullopt;
    return std::move(received->bytes);
}

}  // namespace unbound
