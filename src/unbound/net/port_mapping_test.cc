#include "src/unbound/net/port_mapping.hpp"

#include <cstdint>
#include <string>

#include "gtest/gtest.h"

// isPrivateIpv4 and describePortMapping: the two pure functions in the UPnP port-mapping seam
// (PLAN-win3-upnp-port-mapping). The two blocking calls (requestUdpPortMapping/
// releaseUdpPortMapping) are covered separately: port_mapping_network_test.cc (the one automated
// assertion the sandbox allows) and port_mapping_manual_test.cc (a real-gateway check run by
// hand).
namespace unbound {
namespace {

// RFC 1918 10.0.0.0/8, boundaries either side.
TEST(IsPrivateIpv4Test, Rfc1918TenSlashEightBoundaries) {
    EXPECT_FALSE(isPrivateIpv4("9.255.255.255"));
    EXPECT_TRUE(isPrivateIpv4("10.0.0.0"));
    EXPECT_TRUE(isPrivateIpv4("10.255.255.255"));
    EXPECT_FALSE(isPrivateIpv4("11.0.0.0"));
}

// RFC 1918 172.16.0.0/12, the plan's own worked example.
TEST(IsPrivateIpv4Test, Rfc1918OneSeventyTwoSlashTwelveBoundaries) {
    EXPECT_FALSE(isPrivateIpv4("172.15.255.255"));
    EXPECT_TRUE(isPrivateIpv4("172.16.0.0"));
    EXPECT_TRUE(isPrivateIpv4("172.31.255.255"));
    EXPECT_FALSE(isPrivateIpv4("172.32.0.0"));
}

// RFC 1918 192.168.0.0/16, boundaries either side.
TEST(IsPrivateIpv4Test, Rfc1918OneNinetyTwoOneSixtyEightSlashSixteenBoundaries) {
    EXPECT_FALSE(isPrivateIpv4("192.167.255.255"));
    EXPECT_TRUE(isPrivateIpv4("192.168.0.0"));
    EXPECT_TRUE(isPrivateIpv4("192.168.255.255"));
    EXPECT_FALSE(isPrivateIpv4("192.169.0.0"));
}

// RFC 6598 carrier-grade NAT 100.64.0.0/10, boundaries either side.
TEST(IsPrivateIpv4Test, CarrierGradeNatOneHundredSixtyFourSlashTenBoundaries) {
    EXPECT_FALSE(isPrivateIpv4("100.63.255.255"));
    EXPECT_TRUE(isPrivateIpv4("100.64.0.0"));
    EXPECT_TRUE(isPrivateIpv4("100.127.255.255"));
    EXPECT_FALSE(isPrivateIpv4("100.128.0.0"));
}

// Link-local 169.254.0.0/16, boundaries either side.
TEST(IsPrivateIpv4Test, LinkLocalOneSixtyNineTwoFiftyFourSlashSixteenBoundaries) {
    EXPECT_FALSE(isPrivateIpv4("169.253.255.255"));
    EXPECT_TRUE(isPrivateIpv4("169.254.0.0"));
    EXPECT_TRUE(isPrivateIpv4("169.254.255.255"));
    EXPECT_FALSE(isPrivateIpv4("169.255.0.0"));
}

// Loopback 127.0.0.0/8, boundaries either side.
TEST(IsPrivateIpv4Test, LoopbackOneTwentySevenSlashEightBoundaries) {
    EXPECT_FALSE(isPrivateIpv4("126.255.255.255"));
    EXPECT_TRUE(isPrivateIpv4("127.0.0.0"));
    EXPECT_TRUE(isPrivateIpv4("127.255.255.255"));
    EXPECT_FALSE(isPrivateIpv4("128.0.0.0"));
}

// A public address, outside every reserved block above.
TEST(IsPrivateIpv4Test, PublicAddressIsFalse) { EXPECT_FALSE(isPrivateIpv4("8.8.8.8")); }

// Every malformed class the doc names: wrong part count (too few/too many), an out-of-range or
// non-numeric part, and leading/trailing garbage.
TEST(IsPrivateIpv4Test, MalformedInputIsFalse) {
    EXPECT_FALSE(isPrivateIpv4(""));
    EXPECT_FALSE(isPrivateIpv4("10.0.0"));
    EXPECT_FALSE(isPrivateIpv4("10.0.0.0.0"));
    EXPECT_FALSE(isPrivateIpv4("10.0.0.256"));
    EXPECT_FALSE(isPrivateIpv4("10.0.0.abc"));
    EXPECT_FALSE(isPrivateIpv4(" 10.0.0.0"));
    EXPECT_FALSE(isPrivateIpv4("10.0.0.0 "));
}

// describePortMapping's own doc contract: k_mapped names result.external_address and
// result.external_port -- deliberately different from the `port` argument here so the test can
// tell which one the message actually names.
TEST(DescribePortMappingTest, MappedNamesTheResultsExternalAddressAndPort) {
    PortMappingResult result;
    result.status = PortMappingStatus::k_mapped;
    result.external_address = "203.0.113.7";
    result.external_port = 55123;

    std::string const text = describePortMapping(result, /*port=*/7777);

    EXPECT_NE(text.find("203.0.113.7"), std::string::npos);
    EXPECT_NE(text.find("55123"), std::string::npos);
}

// The manual-forward cases (k_no_gateway, k_refused) both name the `port` argument.
TEST(DescribePortMappingTest, NoGatewayNamesThePortToForwardByHand) {
    PortMappingResult const result;  // default status is k_no_gateway
    std::string const text = describePortMapping(result, /*port=*/54321);
    EXPECT_NE(text.find("54321"), std::string::npos);
}

TEST(DescribePortMappingTest, RefusedNamesThePortAndAppendsTheDetail) {
    PortMappingResult result;
    result.status = PortMappingStatus::k_refused;
    result.detail = "409 conflict with an existing rule";

    std::string const text = describePortMapping(result, /*port=*/54321);

    EXPECT_NE(text.find("54321"), std::string::npos);
    EXPECT_NE(text.find("409 conflict with an existing rule"), std::string::npos);
}

// The doc's own conditional: detail is appended only "when it is non-empty" -- an empty detail
// must not stop the manual-forward line from still naming the port.
TEST(DescribePortMappingTest, RefusedWithEmptyDetailStillNamesThePort) {
    PortMappingResult result;
    result.status = PortMappingStatus::k_refused;

    std::string const text = describePortMapping(result, /*port=*/54321);

    EXPECT_NE(text.find("54321"), std::string::npos);
}

// k_double_nat: the doc promises no particular substring, only that a line is produced ("Pure;
// never empty").
TEST(DescribePortMappingTest, DoubleNatMessageIsNeverEmpty) {
    PortMappingResult result;
    result.status = PortMappingStatus::k_double_nat;
    result.external_address = "10.0.0.1";

    std::string const text = describePortMapping(result, /*port=*/54321);

    EXPECT_FALSE(text.empty());
}

}  // namespace
}  // namespace unbound
