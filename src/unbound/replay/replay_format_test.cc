/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/replay_format.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <string>

// replay_format.hpp's name/parse contract.
namespace unbound::replay {
namespace {

TEST(ReplayFormatTest, EveryFidelityRoundTripsThroughItsName) {
    for (std::uint8_t i = 0; i < k_fidelity_count; ++i) {
        auto const fidelity = static_cast<Fidelity>(i);
        std::optional<Fidelity> const parsed = parseFidelity(fidelityName(fidelity));
        ASSERT_TRUE(parsed.has_value()) << fidelityName(fidelity);
        EXPECT_EQ(*parsed, fidelity);
    }
}

TEST(ReplayFormatTest, FidelityNamesAreLowAndHigh) {
    EXPECT_EQ(fidelityName(Fidelity::k_low), "low");
    EXPECT_EQ(fidelityName(Fidelity::k_high), "high");
}

TEST(ReplayFormatTest, ParseFidelityIgnoresAsciiCase) {
    EXPECT_EQ(parseFidelity("LOW"), Fidelity::k_low);
    EXPECT_EQ(parseFidelity("High"), Fidelity::k_high);
    EXPECT_EQ(parseFidelity("hIgH"), Fidelity::k_high);
}

TEST(ReplayFormatTest, ParseFidelityRejectsAnythingElse) {
    EXPECT_FALSE(parseFidelity("").has_value());
    EXPECT_FALSE(parseFidelity(" low").has_value());
    EXPECT_FALSE(parseFidelity("low ").has_value());
    EXPECT_FALSE(parseFidelity("medium").has_value());
    EXPECT_FALSE(parseFidelity("lowx").has_value());
}

TEST(ReplayFormatTest, RoleNamesAreServerAndClientAndDistinct) {
    EXPECT_EQ(roleName(Role::k_server), "server");
    EXPECT_EQ(roleName(Role::k_client), "client");
    static_assert(k_role_count == 2);
}

TEST(ReplayFormatTest, RecordKindNamesAreTheDocumentedOnesInOrder) {
    std::string const expected[] = {"world_key", "world_delta", "input_key", "input_delta",
                                    "",          "message",     "viewer"};
    static_assert(std::size(expected) == k_record_kind_count);
    for (std::uint8_t i = 0; i < k_record_kind_count; ++i) {
        if (i == k_unassigned_record_kind) continue;
        EXPECT_EQ(recordKindName(static_cast<RecordKind>(i)), expected[i]);
    }
}

}  // namespace
}  // namespace unbound::replay
