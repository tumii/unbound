#pragma once

#include <climits>
#include <cstddef>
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
using SocketBufferLen = int;                // the buffer length type send/recv take
#else
using SocketHandle = int;
inline constexpr SocketHandle k_invalid_socket = -1;
using SocketLen = socklen_t;
inline constexpr int k_send_no_signal = MSG_NOSIGNAL;
using SocketBufferLen = std::size_t;  // the buffer length type send/recv take
#endif

// send/recv's return type: ssize_t on POSIX, int on Winsock -- widened so one
// spelling holds on both.
using SocketSSize = std::int64_t;

/// \brief Reinterprets an outgoing payload as the character buffer
/// send/sendto want.
/// \detail POSIX takes `void const*` and Winsock `char const*`; one spelling
/// that compiles as both keeps the call sites free of #ifdef. Accepts any
/// object pointer (`std::byte const*`, `char const*`, ...) through the
/// implicit conversion to `void const*`.
[[nodiscard]] inline char const* sendBuffer(void const* data) {
    return static_cast<char const*>(data);
}

/// \brief Reinterprets a receive buffer as the character buffer recv/recvfrom
/// want. The counterpart of sendBuffer.
[[nodiscard]] inline char* recvBuffer(void* data) { return static_cast<char*>(data); }

/// \brief Narrows a byte count to the length type send/recv take.
/// \detail Identity on POSIX. On Winsock the parameter is `int`, so a count
/// above INT_MAX is clamped to INT_MAX rather than wrapping negative -- every
/// caller in this repo sends at most a 64 KiB datagram, so the clamp is a
/// guard against a future caller, not a live path. A short send is already
/// handled by every call site.
[[nodiscard]] constexpr SocketBufferLen bufferLen(std::size_t bytes) {
#ifdef _WIN32
    constexpr std::size_t k_int_max = static_cast<std::size_t>(INT_MAX);
    return static_cast<SocketBufferLen>(bytes < k_int_max ? bytes : k_int_max);
#else
    return bytes;
#endif
}

[[nodiscard]] constexpr bool isValidSocket(SocketHandle socket) {
    return socket != k_invalid_socket;
}

// The failures a transport branches on; anything else is k_other, which always
// means "this socket is dead".
enum class SocketError {
    k_none,
    k_would_block,       // EWOULDBLOCK / EAGAIN / WSAEWOULDBLOCK: nothing queued
    k_interrupted,       // EINTR: retry (no Winsock counterpart)
    k_in_progress,       // EINPROGRESS / EALREADY: a non-blocking connect is still running
    k_not_connected,     // ENOTCONN: that connect has not completed yet
    k_connection_reset,  // WSAECONNRESET / WSAENETRESET (Windows, after an ICMP port-unreachable
                         // on a UDP socket) / ECONNREFUSED (POSIX, only ever seen on a
                         // connect()ed UDP socket -- harmless here): a benign receive error on
                         // one datagram, not a dead socket
    k_other,
};

}  // namespace unbound::platform
