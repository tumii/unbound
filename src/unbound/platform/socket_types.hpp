#pragma once

#include <cstdint>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#endif

// The socket type surface, apart from the functions that act on it
// (socket.hpp), so a transport can name a handle without pulling in the shim.
// Includes the OS socket headers, because the BSD-compatible half of the API --
// socket/bind/listen/accept/connect/send/recv/sendto/recvfrom/setsockopt/
// getsockname/htons/inet_pton, sockaddr_in, SO_REUSEADDR, TCP_NODELAY -- is
// spelled identically against Winsock2 and is deliberately NOT wrapped. Only
// the genuinely divergent pieces are named here.
namespace unbound::platform {

#ifdef _WIN32
using SocketHandle = std::uintptr_t;                                // SOCKET
inline constexpr SocketHandle k_invalid_socket = ~SocketHandle{0};  // INVALID_SOCKET
using SocketLen = int;
inline constexpr int k_send_no_signal = 0;  // Windows has no SIGPIPE to suppress
#else
using SocketHandle = int;
inline constexpr SocketHandle k_invalid_socket = -1;
using SocketLen = socklen_t;
inline constexpr int k_send_no_signal = MSG_NOSIGNAL;
#endif

// send/recv's return type: ssize_t on POSIX, int on Winsock -- widened so one
// spelling holds on both.
using SocketSSize = std::int64_t;

[[nodiscard]] constexpr bool isValidSocket(SocketHandle socket) {
    return socket != k_invalid_socket;
}

// The failures a transport branches on; anything else is k_other, which always
// means "this socket is dead".
enum class SocketError {
    k_none,
    k_would_block,    // EWOULDBLOCK / EAGAIN / WSAEWOULDBLOCK: nothing queued
    k_interrupted,    // EINTR: retry (no Winsock counterpart)
    k_in_progress,    // EINPROGRESS / EALREADY: a non-blocking connect is still running
    k_not_connected,  // ENOTCONN: that connect has not completed yet
    k_other,
};

}  // namespace unbound::platform
