/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/hosting.hpp"

#include <cstdint>
#include <string>
#include <string_view>

#include "gtest/gtest.h"

namespace unbound {
namespace {

TEST(ResolveAdminPasswordTest, OffTurnsAdminLoginOffWithAnEmptyPassword) {
    ResolvedAdminPassword const resolved = resolveAdminPassword(k_admin_login_off, 7);
    EXPECT_EQ(resolved.login, AdminLogin::k_off);
    EXPECT_TRUE(resolved.password.empty());
}

TEST(ResolveAdminPasswordTest, EmptyGeneratesAPasswordOfTheStatedLengthFromTheAlphabet) {
    for (std::uint64_t const seed : {0ULL, 1ULL, 2ULL, 42ULL, 0xFFFFFFFFFFFFFFFFULL}) {
        ResolvedAdminPassword const resolved = resolveAdminPassword("", seed);
        EXPECT_EQ(resolved.login, AdminLogin::k_generated) << seed;
        EXPECT_EQ(resolved.password.size(), k_generated_admin_password_length) << seed;
        for (char const c : resolved.password) {
            EXPECT_NE(k_admin_password_alphabet.find(c), std::string_view::npos)
                << "seed " << seed << " drew '" << c << "'";
        }
    }
}

TEST(ResolveAdminPasswordTest, TheSameSeedGivesTheSamePassword) {
    EXPECT_EQ(resolveAdminPassword("", 1234).password, resolveAdminPassword("", 1234).password);
}

TEST(ResolveAdminPasswordTest, DifferentSeedsGiveDifferentPasswords) {
    EXPECT_NE(resolveAdminPassword("", 1).password, resolveAdminPassword("", 2).password);
}

TEST(ResolveAdminPasswordTest, AnyOtherValueIsUsedUnchangedAsConfigured) {
    for (std::string_view const configured : {"s3cret", "OFF", " off", "offline"}) {
        ResolvedAdminPassword const resolved = resolveAdminPassword(configured, 9);
        EXPECT_EQ(resolved.login, AdminLogin::k_configured) << configured;
        EXPECT_EQ(resolved.password, configured);
    }
}

TEST(AdminPasswordLineTest, GeneratedLineShowsThePassword) {
    ResolvedAdminPassword const resolved = resolveAdminPassword("", 5);
    std::string const line = adminPasswordLine(resolved);
    EXPECT_TRUE(line.starts_with("admin password: ")) << line;
    EXPECT_NE(line.find(resolved.password), std::string::npos) << line;
    EXPECT_NE(line.find("generated"), std::string::npos) << line;
}

TEST(AdminPasswordLineTest, ConfiguredLineNeverEchoesThePassword) {
    for (std::string_view const configured : {"s3cret", "offline", "hunter2-long-secret"}) {
        std::string const line = adminPasswordLine(resolveAdminPassword(configured, 5));
        EXPECT_EQ(line, "admin password: set in the server config");
        EXPECT_EQ(line.find(configured), std::string::npos) << line;
    }
}

TEST(AdminPasswordLineTest, OffLineSaysLoginIsOff) {
    EXPECT_EQ(adminPasswordLine(resolveAdminPassword(k_admin_login_off, 5)), "admin login is off");
}

TEST(AdminPasswordLineTest, LinesCarryNoPrefix) {
    for (std::string_view const configured : {"", "s3cret", "off"}) {
        std::string const line = adminPasswordLine(resolveAdminPassword(configured, 3));
        EXPECT_FALSE(line.starts_with("[")) << line;
    }
}

}  // namespace
}  // namespace unbound
