/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <climits>
#include <cstddef>
#include <cstdint>

#include "src/unbound/platform/socket_types.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#endif

/// \brief The OS socket headers and the types and helpers whose spelling differs per OS
///   (SocketLen, k_send_no_signal, SocketBufferLen, SocketSSize, sendBuffer, recvBuffer, the
///   length narrowing). Include from .cpp/.cc files only; on Windows it defines NOMINMAX and
///   WIN32_LEAN_AND_MEAN before <winsock2.h> when the TU has not.
/// \detail The BSD-compatible half of the API -- socket/bind/listen/accept/connect/send/recv/
///   sendto/recvfrom/setsockopt/getsockname/htons/inet_pton, sockaddr_in, SO_REUSEADDR,
///   TCP_NODELAY -- is spelled identically against Winsock2 and is deliberately NOT wrapped.
///   Only the genuinely divergent pieces are named here.
namespace unbound::platform {

#ifdef _WIN32
using SocketLen = int;
inline constexpr int k_send_no_signal = 0;  // Windows has no SIGPIPE to suppress
using SocketBufferLen = int;                // the buffer length type send/recv take
#else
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

}  // namespace unbound::platform
