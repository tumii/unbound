/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/port_mapping.hpp"

#include <cstdint>
#include <string>

#include "gtest/gtest.h"

// isPrivateIpv4 and describePortMapping: the two pure functions in the UPnP port-mapping seam.
// The two blocking calls (requestUdpPortMapping/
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

// RFC 1918 172.16.0.0/12.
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

// The doc names "a part with a leading zero" as malformed -- an
// otherwise-in-range octet written with an extra leading digit ("01", "007", "010") must be
// rejected even though the numeric value alone would be private, distinguishing this from a
// lone "0" digit (no leading zero possible), which every boundary test above already relies on
// staying valid.
TEST(IsPrivateIpv4Test, PartWithALeadingZeroIsMalformed) {
    EXPECT_FALSE(isPrivateIpv4("010.0.0.1"));
    EXPECT_FALSE(isPrivateIpv4("10.00.0.1"));
    EXPECT_FALSE(isPrivateIpv4("10.0.00.1"));
    EXPECT_FALSE(isPrivateIpv4("10.0.0.01"));
    EXPECT_FALSE(isPrivateIpv4("100.064.0.1"));  // in range (64) numerically, still malformed
    // A lone zero digit is not a "leading" zero -- every boundary test above already relies on
    // this staying valid; restated here as the direct contrast to the malformed cases.
    EXPECT_TRUE(isPrivateIpv4("10.0.0.0"));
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

// requestUdpPortMapping's own doc promises detail is always "<raw
// UPNP_AddPortMapping code> <strupnperror text>" for a real k_refused -- but that promise belongs
// to requestUdpPortMapping (untestable here without a gateway, same as the rest of the two
// blocking calls), not to describePortMapping, whose own doc only ever promised "appends
// result.detail when it is non-empty" with no format of its own. An arbitrary detail string is
// deliberately used below so this test does not quietly start assuming a format
// describePortMapping's doc never committed to.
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

// A 403 or 606 refusal (the gateway denies this client the action) carries the hint that the
// router does not let this device open ports; any other refusal code does not.
TEST(DescribePortMappingTest, RefusedWith403Or606AddsTheNotAllowedHint) {
    constexpr char const* k_hint = "the router does not let this device open ports";
    for (int const code : {403, 606}) {
        PortMappingResult result;
        result.status = PortMappingStatus::k_refused;
        result.refusal_code = code;
        result.detail = std::to_string(code) + " UnknownError";
        std::string const text = describePortMapping(result, /*port=*/54321);
        EXPECT_NE(text.find("54321"), std::string::npos) << code;
        EXPECT_NE(text.find(k_hint), std::string::npos) << code;
    }
    PortMappingResult other;
    other.status = PortMappingStatus::k_refused;
    other.refusal_code = 718;
    other.detail = "718 ConflictInMappingEntry";
    EXPECT_EQ(describePortMapping(other, /*port=*/54321).find(k_hint), std::string::npos);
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
