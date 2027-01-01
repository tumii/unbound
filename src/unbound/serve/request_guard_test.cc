/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/serve/request_guard.hpp"

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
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

// --- panelPageOrigin ---

constexpr std::uint16_t k_panel_port = 7788;

TEST(PanelPageOriginTest, AnOriginOfThePanelIsReturnedAsItWasSent) {
    for (std::string const value : {"http://127.0.0.1:7788", "http://localhost:7788",
                                    "HTTP://LOCALHOST:7788", "http://LocalHost:7788"}) {
        for (char const* name :
             {"127.0.0.1", "localhost", "LOCALHOST", "127.0.0.1:40123", "localhost:7788"}) {
            EXPECT_EQ(panelPageOrigin(host(name) + origin(value), k_panel_port), value) << name;
            EXPECT_EQ(panelPageOrigin(origin(value) + host(name), k_panel_port), value)
                << name << ", Origin first";
        }
    }
}

TEST(PanelPageOriginTest, TheReturnedTextPointsIntoTheHeadersWithoutTheBlanks) {
    std::string const headers = host("127.0.0.1:1") + "oRiGiN \t: \t http://LocalHost:7788 \t\r\n";
    std::optional<std::string_view> const got = panelPageOrigin(headers, k_panel_port);
    ASSERT_TRUE(got.has_value());
    EXPECT_EQ(*got, "http://LocalHost:7788");
    EXPECT_EQ(got->data(), headers.data() + headers.find("http://"));
}

TEST(PanelPageOriginTest, ThePortIsThePanelsInPlainDecimal) {
    for (std::uint16_t const port : {1, 80, 9, 65535}) {
        std::string const own = "http://127.0.0.1:" + std::to_string(port);
        EXPECT_EQ(panelPageOrigin(host("127.0.0.1") + origin(own), port), own);
        EXPECT_EQ(panelPageOrigin(host("127.0.0.1") + origin(own), k_panel_port), std::nullopt);
    }
}

TEST(PanelPageOriginTest, AnyOtherOriginGivesNothing) {
    for (char const* value :
         {"", "null", "http://", "http://127.0.0.1", "http://localhost",
          "http://127.0.0.1:", "http://127.0.0.1:7789", "http://127.0.0.1:77880",
          "http://127.0.0.1:778", "http://127.0.0.1:07788", "http://127.0.0.1:+7788",
          "https://127.0.0.1:7788", "127.0.0.1:7788", "http://127.0.0.1:7788/",
          "http://127.0.0.2:7788", "http://example.com:7788", "http://127.0.0.1:7788.example.com",
          "http://user@127.0.0.1:7788", "http://127.0.0.1:7788 http://example.com"}) {
        EXPECT_EQ(panelPageOrigin(host("127.0.0.1") + origin(value), k_panel_port), std::nullopt)
            << value;
    }
}

TEST(PanelPageOriginTest, ExactlyOneOriginIsNeeded) {
    std::string const own = origin("http://127.0.0.1:7788");
    EXPECT_EQ(panelPageOrigin(host("127.0.0.1"), k_panel_port), std::nullopt) << "missing";
    EXPECT_EQ(panelPageOrigin(host("127.0.0.1") + own + own, k_panel_port), std::nullopt);
    EXPECT_EQ(panelPageOrigin(host("127.0.0.1") + own + origin("http://example.com"), k_panel_port),
              std::nullopt);
    EXPECT_EQ(panelPageOrigin(host("127.0.0.1") + origin("http://example.com") + own, k_panel_port),
              std::nullopt);
}

TEST(PanelPageOriginTest, ExactlyOneLoopbackHostIsNeeded) {
    std::string const own = origin("http://127.0.0.1:7788");
    EXPECT_EQ(panelPageOrigin("", k_panel_port), std::nullopt);
    EXPECT_EQ(panelPageOrigin(own, k_panel_port), std::nullopt) << "missing";
    EXPECT_EQ(panelPageOrigin(host("127.0.0.1") + host("127.0.0.1") + own, k_panel_port),
              std::nullopt);
    for (char const* value : {"", "example.com", "example.com:7788", "127.0.0.1:", "127.0.0.1:80x",
                              "127.0.0.1.example.com", "[::1]:7788"}) {
        EXPECT_EQ(panelPageOrigin(host(value) + own, k_panel_port), std::nullopt) << value;
    }
}

TEST(PanelPageOriginTest, AFoldedLineAnywhereGivesNothing) {
    std::string const first = host("127.0.0.1");
    std::string const second = origin("http://127.0.0.1:7788");
    ASSERT_TRUE(panelPageOrigin(first + second, k_panel_port).has_value());
    for (std::string const line : {" more\r\n", "\tAccept: */*\r\n"}) {
        EXPECT_EQ(panelPageOrigin(line + first + second, k_panel_port), std::nullopt);
        EXPECT_EQ(panelPageOrigin(first + line + second, k_panel_port), std::nullopt);
        EXPECT_EQ(panelPageOrigin(first + second + line, k_panel_port), std::nullopt);
    }
}

TEST(PanelPageOriginTest, LinesWithoutAColonAndAMissingLastLineEndDoNotMatter) {
    EXPECT_EQ(panelPageOrigin("garbage\r\n" + host("localhost") + "Origin: http://127.0.0.1:7788",
                              k_panel_port),
              "http://127.0.0.1:7788");
}

// --- findHeader ---

TEST(FindHeaderTest, CountsAHeaderInAnyCaseAndGivesItsLastValueWithoutBlanks) {
    std::string const headers = "Accept: a\r\nX-Accept: no\r\nACCEPT \t:\t b c \r\nAccept\r\n";
    HeaderMatch const match = findHeader(headers, "aCCept");
    EXPECT_EQ(match.count, 2U) << "a longer name and a line without a colon are other things";
    EXPECT_EQ(match.value, "b c");
}

TEST(FindHeaderTest, AnAbsentHeaderHasCountZeroAndNoValue) {
    HeaderMatch const match = findHeader(host("127.0.0.1"), "Origin");
    EXPECT_EQ(match.count, 0U);
    EXPECT_TRUE(match.value.empty());
}

TEST(FindHeaderTest, AHeaderWithAnEmptyValueOccurs) {
    HeaderMatch const match = findHeader("Origin:\r\n", "Origin");
    EXPECT_EQ(match.count, 1U);
    EXPECT_TRUE(match.value.empty());
}

}  // namespace
}  // namespace unbound
