/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/serve/request_guard.hpp"

#include <set>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/serve/http_test_client.hpp"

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

// Each spelling must count as the header: the own value passes, a foreign one is refused, and it is
// a second header beside a plain one.
TEST(RequestGuardTest, SpacesAndTabsBeforeTheColonAreIgnored) {
    for (std::string const gap : {" ", "  ", "\t", " \t "}) {
        std::string const host_name = "Host" + gap + ": ";
        std::string const origin_name = "Origin" + gap + ": ";
        EXPECT_TRUE(isOwnPanelRequest(host_name + "127.0.0.1\r\n")) << "'" << gap << "'";
        EXPECT_FALSE(isOwnPanelRequest(host_name + "example.com\r\n")) << "'" << gap << "'";
        EXPECT_FALSE(isOwnPanelRequest(host("127.0.0.1") + host_name + "127.0.0.1\r\n"))
            << "'" << gap << "'";
        EXPECT_FALSE(isOwnPanelRequest(host_name + "127.0.0.1\r\n" + host("127.0.0.1")))
            << "'" << gap << "'";

        EXPECT_TRUE(isOwnPanelRequest(host("127.0.0.1") + origin_name + "http://127.0.0.1\r\n"))
            << "'" << gap << "'";
        EXPECT_FALSE(isOwnPanelRequest(host("127.0.0.1") + origin_name + "http://example.com\r\n"))
            << "'" << gap << "'";
        EXPECT_FALSE(isOwnPanelRequest(host("127.0.0.1") + origin("http://127.0.0.1") +
                                       origin_name + "http://127.0.0.1\r\n"))
            << "'" << gap << "'";
    }
}

TEST(RequestGuardTest, ALineWithoutAColonIsIgnored) {
    std::string const own = host("127.0.0.1") + origin("http://127.0.0.1");
    for (std::string const line :
         {"garbage\r\n", "Host\r\n", "Host example.com\r\n", "Origin\r\n"}) {
        EXPECT_TRUE(isOwnPanelRequest(line + own)) << line;
        EXPECT_TRUE(isOwnPanelRequest(host("127.0.0.1") + line + origin("http://127.0.0.1")))
            << line;
        EXPECT_TRUE(isOwnPanelRequest(own + line)) << line;
        EXPECT_FALSE(isOwnPanelRequest(line + host("example.com"))) << line;
    }
    EXPECT_FALSE(isOwnPanelRequest("Host 127.0.0.1\r\n")) << "no Host header";
}

TEST(RequestGuardTest, ALastLineWithoutItsLineEndCounts) {
    EXPECT_TRUE(isOwnPanelRequest("Host: 127.0.0.1"));
    EXPECT_FALSE(isOwnPanelRequest("Host: example.com"));
    EXPECT_FALSE(isOwnPanelRequest(host("127.0.0.1") + "Host: 127.0.0.1"));
    EXPECT_TRUE(isOwnPanelRequest(host("127.0.0.1") + "Origin: http://127.0.0.1"));
    EXPECT_FALSE(isOwnPanelRequest(host("127.0.0.1") + "Origin: http://example.com"));
}

// The request without the folded line passes, so the fold alone refuses it.
TEST(RequestGuardTest, AFoldedLineAnywhereIsRefused) {
    std::string const first = host("127.0.0.1");
    std::string const second = origin("http://127.0.0.1");
    ASSERT_TRUE(isOwnPanelRequest(first + second));
    for (std::string const folded :
         {" more", "\tmore", " Accept: */*", "\tAccept: */*", " Host: 127.0.0.1"}) {
        std::string const line = folded + "\r\n";
        EXPECT_FALSE(isOwnPanelRequest(line + first + second)) << "first: " << folded;
        EXPECT_FALSE(isOwnPanelRequest(first + line + second)) << "in the middle: " << folded;
        EXPECT_FALSE(isOwnPanelRequest(first + second + line)) << "last: " << folded;
        EXPECT_FALSE(isOwnPanelRequest(first + second + folded))
            << "last, without a line end: " << folded;
    }
}

// The panel tests loop over foreignHeaders: a kind missing there would go untested unnoticed.
TEST(RequestGuardTest, TheTestClientsHeadersCoverTheRule) {
    for (char const* name : {"127.0.0.1", "localhost"}) {
        std::string const address = std::string(name) + ":7788";
        EXPECT_EQ(ownHeaders(7788, name), host(address) + origin("http://" + address));
    }
    std::set<std::string> sent;
    for (auto const& [what, headers] : foreignHeaders(7788)) {
        EXPECT_FALSE(isOwnPanelRequest(headers)) << what;
        sent.insert(headers);
    }
    std::string const own_host = host("127.0.0.1:7788");
    std::string const foreign_host = host("example.com:7788");
    for (std::string const& kind :
         {own_host + origin("http://example.com"), own_host + origin("http://127.0.0.1"),
          own_host + origin("null"), foreign_host + origin("http://example.com:7788"),
          foreign_host}) {
        EXPECT_TRUE(sent.contains(kind)) << kind;
    }
}

}  // namespace
}  // namespace unbound
