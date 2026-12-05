/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/platform/socket.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/platform/process.hpp"
#include "src/unbound/platform/socket_os.hpp"
#include "src/unbound/platform/socket_types.hpp"

namespace unbound::platform {
namespace {

// \pre isValidSocket(socket): a freshly opened UDP socket satisfies it. The POSIX arm's own doc
// says "nothing to do, returns true" -- this is that arm, on the dev box.
TEST(SocketTest, DisableUdpConnectionResetReturnsTrueOnAFreshUdpSocket) {
    initSockets();
    SocketHandle const fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (!isValidSocket(fd)) {
        GTEST_SKIP() << "no UDP socket available here";
    }
    EXPECT_TRUE(disableUdpConnectionReset(fd));
    closeSocket(fd);
}

// Every address localIpv4Addresses reports is a dotted-quad IPv4 literal -- the same class
// UdpChannel::connectTo accepts (net/udp_channel.hpp) -- and never loopback or link-local.
// Emptiness is allowed (a sandboxed runner with no configured interface); no specific address or
// count is asserted.
TEST(SocketTest, LocalIpv4AddressesAreLiteralsExcludingLoopbackAndLinkLocal) {
    std::vector<std::string> const addresses = localIpv4Addresses();
    for (std::string const& address : addresses) {
        EXPECT_TRUE(UdpChannel::isIpv4Literal(address)) << address;
        EXPECT_FALSE(address.starts_with("127.")) << address;
        EXPECT_FALSE(address.starts_with("169.254.")) << address;
    }
}

// openTcpSocketNoInherit / acceptNoInherit: usable TCP sockets that a spawned child never holds.

#if defined(__linux__)
// Whether a child started now has file descriptor `fd` open (Linux: /proc/self/fd of the child
// shell); nullopt when the child could not be run.
std::optional<bool> childHoldsFd(SocketHandle fd) {
    std::optional<int> const code = runAndWait(
        "/bin/sh", {"-c", "test -e /proc/self/fd/" + std::to_string(fd)}, std::chrono::seconds{10});
    if (!code.has_value()) return std::nullopt;
    return *code == 0;
}
#endif

TEST(SocketNoInheritTest, OpenTcpSocketGivesAValidSocketAChildDoesNotHold) {
    initSockets();
    SocketHandle const fd = openTcpSocketNoInherit();
    ASSERT_TRUE(isValidSocket(fd)) << lastSocketErrorText();
#if defined(__linux__)
    EXPECT_EQ(childHoldsFd(fd), std::optional<bool>{false});
#endif
    closeSocket(fd);
}

TEST(SocketNoInheritTest, AcceptGivesTheConnectionAsASocketAChildDoesNotHold) {
    initSockets();
    SocketHandle const listener = openTcpSocketNoInherit();
    ASSERT_TRUE(isValidSocket(listener)) << lastSocketErrorText();
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = 0;
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    if (::bind(listener, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 ||
        ::listen(listener, 1) != 0) {
        closeSocket(listener);
        GTEST_SKIP() << "no loopback TCP here";
    }
    SocketLen len = sizeof(addr);
    ASSERT_EQ(::getsockname(listener, reinterpret_cast<sockaddr*>(&addr), &len), 0);

    SocketHandle const client = ::socket(AF_INET, SOCK_STREAM, 0);
    ASSERT_TRUE(isValidSocket(client));
    ASSERT_EQ(::connect(client, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)), 0);
    SocketHandle const conn = acceptNoInherit(listener);
    ASSERT_TRUE(isValidSocket(conn)) << lastSocketErrorText();

    // The accepted socket is the client's peer: a byte sent by the client arrives on it.
    char const out = 'q';
    ASSERT_EQ(::send(client, sendBuffer(&out), bufferLen(1), 0), static_cast<SocketSSize>(1));
    char in = 0;
    EXPECT_EQ(::recv(conn, recvBuffer(&in), bufferLen(1), 0), static_cast<SocketSSize>(1));
    EXPECT_EQ(in, out);
#if defined(__linux__)
    EXPECT_EQ(childHoldsFd(conn), std::optional<bool>{false});
#endif
    closeSocket(conn);
    closeSocket(client);
    closeSocket(listener);
}

}  // namespace
}  // namespace unbound::platform
