/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/serve/request_guard.hpp"

#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"

// The rule on the Host and Origin headers. Every refused case differs from an accepted one in the
// header under test only.
namespace unbound {
namespace {

std::string host(std::string const& value) { return "Host: " + value + "\r\n"; }
std::string origin(std::string const& value) { return "Origin: " + value + "\r\n"; }

TEST(RequestGuardTest, ALoopbackHostPassesWithAndWithoutAPort) {
    for (char const* name : {"127.0.0.1", "localhost", "LOCALHOST", "LocalHost"}) {
        EXPECT_TRUE(isOwnPanelRequest(host(name))) << name;
        EXPECT_TRUE(isOwnPanelRequest(host(std::string(name) + ":7"))) << name;
        EXPECT_TRUE(isOwnPanelRequest(host(std::string(name) + ":7788"))) << name;
    }
}

TEST(RequestGuardTest, AnyOtherHostValueIsRefused) {
    for (char const* value : {"",
                              "example.com",
                              "example.com:7788",
                              "127.0.0.1.example.com",
                              "localhost.example.com",
                              "example.localhost",
                              "127.0.0.2",
                              "127.0.0.1:",
                              "localhost:",
                              "127.0.0.1:80x",
                              "127.0.0.1:x80",
                              "127.0.0.1:-1",
                              "127.0.0.1:80:80",
                              "127.0.0.1:80 80",
                              "[::1]",
                              "[::1]:7788",
                              "user@127.0.0.1",
                              "127.0.0.1@example.com",
                              "127.0.0.1/",
                              "127.0.0.1.",
                              "http://127.0.0.1",
                              "127.0.0.1, example.com"}) {
        EXPECT_FALSE(isOwnPanelRequest(host(value))) << value;
    }
}

TEST(RequestGuardTest, ExactlyOneHostHeaderIsNeeded) {
    EXPECT_FALSE(isOwnPanelRequest(""));
    EXPECT_FALSE(isOwnPanelRequest("Accept: */*\r\n"));
    EXPECT_FALSE(isOwnPanelRequest(origin("http://127.0.0.1")));
    EXPECT_FALSE(isOwnPanelRequest(host("127.0.0.1") + host("127.0.0.1")));
    EXPECT_FALSE(isOwnPanelRequest(host("127.0.0.1") + host("example.com")));
    EXPECT_FALSE(isOwnPanelRequest(host("example.com") + host("127.0.0.1")));
    EXPECT_FALSE(isOwnPanelRequest(host("127.0.0.1") + "hOST: 127.0.0.1\r\n"));
}

TEST(RequestGuardTest, OtherHeadersDoNotMatter) {
    std::string const before = "User-Agent: test\r\nAccept: */*\r\n";
    std::string const after = "Content-Length: 0\r\nReferer: http://example.com/\r\n";
    EXPECT_TRUE(isOwnPanelRequest(before + host("127.0.0.1:7788") + after));
    EXPECT_FALSE(isOwnPanelRequest(before + host("example.com") + after));
    EXPECT_FALSE(
        isOwnPanelRequest(before + host("127.0.0.1:7788") + after + origin("http://example.com")));
}

TEST(RequestGuardTest, HeaderNamesAreMatchedWithoutCase) {
    for (char const* name : {"host", "HOST", "hOsT"}) {
        EXPECT_TRUE(isOwnPanelRequest(std::string(name) + ": 127.0.0.1\r\n")) << name;
    }
    for (char const* name : {"origin", "ORIGIN", "oRiGiN"}) {
        std::string const line = std::string(name) + ": http://";
        EXPECT_TRUE(isOwnPanelRequest(host("127.0.0.1") + line + "127.0.0.1\r\n")) << name;
        EXPECT_FALSE(isOwnPanelRequest(host("127.0.0.1") + line + "example.com\r\n")) << name;
    }
}

TEST(RequestGuardTest, SpacesAndTabsAroundAValueAreIgnored) {
    for (auto const& [left, right] : std::vector<std::pair<std::string, std::string>>{
             {"", ""}, {"  ", "  "}, {"\t", "\t"}, {" \t ", " \t"}}) {
        EXPECT_TRUE(isOwnPanelRequest("Host:" + left + "127.0.0.1:7788" + right + "\r\nOrigin:" +
                                      left + "http://127.0.0.1:7788" + right + "\r\n"))
            << "'" << left << "' '" << right << "'";
    }
}

TEST(RequestGuardTest, AHeaderWhoseNameOnlyEndsInHostOrOriginDoesNotCount) {
    EXPECT_FALSE(isOwnPanelRequest("X-Forwarded-Host: 127.0.0.1\r\n"));
    EXPECT_TRUE(isOwnPanelRequest("X-Forwarded-Host: example.com\r\n" + host("127.0.0.1")));
    EXPECT_TRUE(isOwnPanelRequest(host("127.0.0.1") + "X-Forwarded-Host: 127.0.0.1\r\n"));
    EXPECT_TRUE(isOwnPanelRequest(host("127.0.0.1") + "X-Origin: http://example.com\r\n"));
}

TEST(RequestGuardTest, AnOriginEqualToTheHostPasses) {
    for (char const* name : {"127.0.0.1", "127.0.0.1:7788", "localhost", "localhost:7788"}) {
        std::string const own = origin(std::string("http://") + name);
        EXPECT_TRUE(isOwnPanelRequest(host(name) + own)) << name;
        EXPECT_TRUE(isOwnPanelRequest(own + host(name))) << name << ", Origin first";
    }
    EXPECT_TRUE(isOwnPanelRequest(host("localhost:7788") + origin("HTTP://LOCALHOST:7788")));
    EXPECT_TRUE(isOwnPanelRequest(host("LOCALHOST:7788") + origin("http://localhost:7788")));
}

TEST(RequestGuardTest, AnyOtherOriginIsRefused) {
    for (char const* value :
         {"", "null", "http://", "http://example.com", "http://example.com:7788",
          "https://127.0.0.1:7788", "127.0.0.1:7788", "http://127.0.0.1:9999", "http://127.0.0.1",
          "http://127.0.0.1:77880", "http://127.0.0.1:778", "http://localhost:7788",
          "http://127.0.0.1:7788/", "http://127.0.0.1:7788.example.com",
          "http://user@127.0.0.1:7788", "http://127.0.0.1:7788 http://example.com"}) {
        EXPECT_FALSE(isOwnPanelRequest(host("127.0.0.1:7788") + origin(value))) << value;
    }
    EXPECT_FALSE(isOwnPanelRequest(host("127.0.0.1") + origin("http://127.0.0.1:7788")))
        << "a port in the Origin only";
}

TEST(RequestGuardTest, TwoOriginHeadersAreRefused) {
    std::string const own = host("127.0.0.1") + origin("http://127.0.0.1");
    EXPECT_FALSE(isOwnPanelRequest(own + origin("http://127.0.0.1")));
    EXPECT_FALSE(isOwnPanelRequest(own + origin("http://example.com")));
}

// DNS rebinding: the page's Origin and Host agree, and both are its own name.
TEST(RequestGuardTest, AnOriginEqualToAForeignHostIsRefused) {
    EXPECT_FALSE(isOwnPanelRequest(host("example.com:7788") + origin("http://example.com:7788")));
}

}  // namespace
}  // namespace unbound
