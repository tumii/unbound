#include "src/unbound/platform/socket.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "src/unbound/net/udp_channel.hpp"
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

}  // namespace
}  // namespace unbound::platform
