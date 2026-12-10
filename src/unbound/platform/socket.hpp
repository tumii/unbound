/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <chrono>
#include <string>
#include <vector>

#include "src/unbound/platform/socket_types.hpp"

// The handful of socket operations that are genuinely per-OS; everything else
// is BSD-compatible and stays spelled out at the call site (socket_os.hpp).
namespace unbound::platform {

/// \brief Brings the process's socket stack up. A no-op on POSIX, WSAStartup
/// (Winsock 2.2) on Windows; idempotent and thread-safe, so every socket owner
/// calls it in its constructor rather than any one caller having to remember to.
/// \detail There is deliberately no counterpart: the stack is torn down when
/// the process exits, and a WSACleanup racing a live socket in another thread
/// is a worse bug than leaking a refcount at exit.
void initSockets();

/// close / closesocket. A k_invalid_socket is ignored.
void closeSocket(SocketHandle socket);

/// \brief A new IPv4 TCP socket that child processes never inherit.
/// \detail POSIX: socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0), closed on exec. Windows:
///   WSASocketW with WSA_FLAG_NO_HANDLE_INHERIT (and WSA_FLAG_OVERLAPPED, as socket() sets).
///   k_invalid_socket on failure (lastSocketError() says why).
[[nodiscard]] SocketHandle openTcpSocketNoInherit();

/// \brief A new IPv4 UDP socket that child processes never inherit.
/// \detail POSIX: socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0), closed on exec. Windows:
///   WSASocketW with WSA_FLAG_NO_HANDLE_INHERIT (and WSA_FLAG_OVERLAPPED, as socket() sets).
///   k_invalid_socket on failure (lastSocketError() says why).
[[nodiscard]] SocketHandle openUdpSocketNoInherit();

/// \brief Accepts the next connection on the listening `socket`, as a socket child processes
///   never inherit (POSIX: accept4 with SOCK_CLOEXEC; Windows: accept, then the handle's
///   HANDLE_FLAG_INHERIT cleared, and the socket closed with k_invalid_socket returned when that
///   fails; a process spawned by another thread between the two calls can still inherit it).
///   Blocks like accept on a blocking listener and fails with k_would_block on a non-blocking one
///   with nothing pending; k_invalid_socket on failure (lastSocketError() says why).
/// \pre `socket` is a listening TCP socket.
[[nodiscard]] SocketHandle acceptNoInherit(SocketHandle socket);

/// fcntl(O_NONBLOCK) / ioctlsocket(FIONBIO).
[[nodiscard]] bool setNonBlocking(SocketHandle socket);

/// Bounds how long a BLOCKING receive waits (SO_RCVTIMEO takes a timeval on
/// POSIX and a millisecond DWORD on Windows).
[[nodiscard]] bool setReceiveTimeout(SocketHandle socket, std::chrono::milliseconds timeout);

/// \brief Asks for `requested` send and receive buffer sizes (a field <= 0 is left alone) and
///   returns the sizes the OS then granted, in the units of the request.
/// \detail Best effort: a refused request leaves the socket usable, and a size that cannot be
///   read back is 0. Linux caps each request at net.core.wmem_max / rmem_max and reports twice
///   the granted value, which is halved here, so a grant below the request means it was capped;
///   Windows grants the request.
/// \pre isValidSocket(socket).
[[nodiscard]] SocketBufferSizes requestSocketBuffers(SocketHandle socket,
                                                     SocketBufferSizes requested);

/// This thread's last socket failure (errno / WSAGetLastError).
/// @pre Called immediately after the failing call; any intervening call may
/// overwrite it.
[[nodiscard]] SocketError lastSocketError();

/// The same failure as text, for an exception message.
/// @pre Same as lastSocketError(): call immediately after the failing call.
[[nodiscard]] std::string lastSocketErrorText();

/// \brief Stops a UDP socket from surfacing ICMP port-unreachable as a receive error.
/// \detail Windows: SIO_UDP_CONNRESET off; returns false if the ioctl fails (the socket stays
///   usable). POSIX: nothing to do, returns true. Calling it on a TCP socket is harmless.
/// \pre isValidSocket(socket).
[[nodiscard]] bool disableUdpConnectionReset(SocketHandle socket);

/// \brief Dotted-quad IPv4 addresses of this machine's up, non-loopback interfaces, in OS order.
/// \detail Empty when none or when the OS query fails; never throws. Link-local 169.254/16
///   addresses are omitted.
[[nodiscard]] std::vector<std::string> localIpv4Addresses();

}  // namespace unbound::platform
