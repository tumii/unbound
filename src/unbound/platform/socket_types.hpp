/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

// The socket type surface, apart from the functions that act on it
// (socket.hpp), so a transport can name a handle without pulling in the shim.
// Free of OS headers: a public header can name a handle without dragging
// <winsock2.h> (and its `near`/`far`/`min`/`max` macros) into every includer.
// The BSD-style calls and the OS types they take are in socket_os.hpp.
namespace unbound::platform {

#ifdef _WIN32
using SocketHandle = std::uintptr_t;                                // SOCKET
inline constexpr SocketHandle k_invalid_socket = ~SocketHandle{0};  // INVALID_SOCKET
#else
using SocketHandle = int;
inline constexpr SocketHandle k_invalid_socket = -1;
#endif

[[nodiscard]] constexpr bool isValidSocket(SocketHandle socket) {
    return socket != k_invalid_socket;
}

/// \brief A socket's kernel buffer sizes in bytes (SO_SNDBUF, SO_RCVBUF); 0 = unknown.
struct SocketBufferSizes {
    int send_bytes = 0;
    int receive_bytes = 0;
};

/// \brief The failures a transport branches on; anything else is k_other, which always means
///   "this socket is dead".
enum class SocketError {
    /// \brief No error.
    k_none,
    /// \brief EWOULDBLOCK / EAGAIN / WSAEWOULDBLOCK: nothing queued.
    k_would_block,
    /// \brief EINTR: retry (no Winsock counterpart).
    k_interrupted,
    /// \brief EINPROGRESS / EALREADY: a non-blocking connect is still running.
    k_in_progress,
    /// \brief ENOTCONN: that connect has not completed yet.
    k_not_connected,
    /// \brief WSAECONNRESET / WSAENETRESET (Windows, after an ICMP port-unreachable on a UDP
    ///   socket) / ECONNREFUSED (POSIX, only ever seen on a connect()ed UDP socket, harmless
    ///   here): a benign receive error on one datagram, not a dead socket.
    k_connection_reset,
    /// \brief Any other failure: the socket is dead.
    k_other,
};

}  // namespace unbound::platform
