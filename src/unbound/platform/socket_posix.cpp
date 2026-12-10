/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <sys/time.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

#include "src/unbound/platform/socket.hpp"
#include "src/unbound/platform/socket_os.hpp"

namespace unbound::platform {

void initSockets() {}  // POSIX sockets need no process-wide startup.

void closeSocket(SocketHandle socket) {
    if (isValidSocket(socket)) ::close(socket);
}

SocketHandle openTcpSocketNoInherit() { return ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0); }

SocketHandle openUdpSocketNoInherit() { return ::socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0); }

SocketHandle acceptNoInherit(SocketHandle socket) {
    return ::accept4(socket, nullptr, nullptr, SOCK_CLOEXEC);
}

bool setNonBlocking(SocketHandle socket) {
    int const flags = ::fcntl(socket, F_GETFL, 0);
    return flags >= 0 && ::fcntl(socket, F_SETFL, flags | O_NONBLOCK) >= 0;
}

bool setReceiveTimeout(SocketHandle socket, std::chrono::milliseconds timeout) {
    timeval value{};
    value.tv_sec = static_cast<decltype(value.tv_sec)>(timeout.count() / 1000);
    value.tv_usec = static_cast<decltype(value.tv_usec)>((timeout.count() % 1000) * 1000);
    return ::setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO, &value, sizeof(value)) == 0;
}

SocketBufferSizes requestSocketBuffers(SocketHandle socket, SocketBufferSizes requested) {
    auto const apply = [socket](int option, int bytes) {
        if (bytes > 0) (void)::setsockopt(socket, SOL_SOCKET, option, &bytes, sizeof(bytes));
        int granted = 0;
        socklen_t len = sizeof(granted);
        if (::getsockopt(socket, SOL_SOCKET, option, &granted, &len) != 0) return 0;
#if defined(__linux__)
        // Linux reports twice the size it granted (the doubled part is its bookkeeping).
        granted /= 2;
#endif
        return granted;
    };
    return SocketBufferSizes{.send_bytes = apply(SO_SNDBUF, requested.send_bytes),
                             .receive_bytes = apply(SO_RCVBUF, requested.receive_bytes)};
}

SocketError lastSocketError() {
    switch (errno) {
        case 0:
            return SocketError::k_none;
#if EWOULDBLOCK != EAGAIN
        case EWOULDBLOCK:
#endif
        case EAGAIN:
            return SocketError::k_would_block;
        case EINTR:
            return SocketError::k_interrupted;
        case EINPROGRESS:
        case EALREADY:
            return SocketError::k_in_progress;
        case ENOTCONN:
            return SocketError::k_not_connected;
        case ECONNREFUSED:
            return SocketError::k_connection_reset;
        default:
            return SocketError::k_other;
    }
}

std::string lastSocketErrorText() { return std::strerror(errno); }

bool disableUdpConnectionReset(SocketHandle) {
    return true;  // POSIX UDP never surfaces the ICMP reply on an unconnected socket this way.
}

std::vector<std::string> localIpv4Addresses() {
    std::vector<std::string> addresses;
    ifaddrs* interfaces = nullptr;
    if (::getifaddrs(&interfaces) != 0) return addresses;
    for (ifaddrs const* it = interfaces; it != nullptr; it = it->ifa_next) {
        if (it->ifa_addr == nullptr || it->ifa_addr->sa_family != AF_INET) continue;
        if ((it->ifa_flags & IFF_UP) == 0 || (it->ifa_flags & IFF_LOOPBACK) != 0) continue;
        auto const* address = reinterpret_cast<sockaddr_in const*>(it->ifa_addr);
        char text[INET_ADDRSTRLEN] = {};
        if (::inet_ntop(AF_INET, &address->sin_addr, text, sizeof(text)) == nullptr) continue;
        std::string const dotted_quad(text);
        if (dotted_quad.rfind("169.254.", 0) == 0) continue;
        addresses.push_back(dotted_quad);
    }
    ::freeifaddrs(interfaces);
    return addresses;
}

}  // namespace unbound::platform
