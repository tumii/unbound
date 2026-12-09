/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/common/game_version.hpp"

#include <gtest/gtest.h>

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// GameVersion: validity bounds per field, the five-character text form, the (year, week, letter)
// order, the release-history rule of isGameVersionTableValid on synthetic tables, and the
// relations k_game_versions and k_game_version keep at every release.

namespace unbound {
namespace {

GameVersionRecord row(std::uint8_t year, std::uint8_t week, char letter) {
    return GameVersionRecord{GameVersion{year, week, letter}, 0, 0, 0};
}

bool tableValid(std::vector<GameVersionRecord> const& table) {
    return isGameVersionTableValid(table);
}

TEST(IsValidGameVersionTest, YearUpTo99IsValid) {
    EXPECT_TRUE(isValidGameVersion({0, 1, 'A'}));
    EXPECT_TRUE(isValidGameVersion({99, 1, 'A'}));
    EXPECT_FALSE(isValidGameVersion({100, 1, 'A'}));
}

TEST(IsValidGameVersionTest, WeekFrom1To53IsValid) {
    EXPECT_FALSE(isValidGameVersion({26, 0, 'A'}));
    EXPECT_TRUE(isValidGameVersion({26, 1, 'A'}));
    EXPECT_TRUE(isValidGameVersion({26, 53, 'A'}));
    EXPECT_FALSE(isValidGameVersion({26, 54, 'A'}));
}

TEST(IsValidGameVersionTest, OnlyUppercaseLettersAreValid) {
    EXPECT_FALSE(isValidGameVersion({26, 50, '@'}));
    EXPECT_TRUE(isValidGameVersion({26, 50, 'A'}));
    EXPECT_TRUE(isValidGameVersion({26, 50, 'Z'}));
    EXPECT_FALSE(isValidGameVersion({26, 50, '['}));
    EXPECT_FALSE(isValidGameVersion({26, 50, 'a'}));
}

TEST(IsValidGameVersionTest, WeekFiftyThreeIsValidInEveryYear) {
    for (int year = 0; year <= 99; ++year) {
        EXPECT_TRUE(isValidGameVersion({static_cast<std::uint8_t>(year), 53, 'A'})) << year;
    }
}

TEST(IsValidGameVersionTest, ADefaultVersionIsValid) { EXPECT_TRUE(isValidGameVersion({})); }

TEST(FormatGameVersionTest, DoxygenExamples) {
    EXPECT_EQ(formatGameVersion({26, 50, 'A'}), "2650A");
    EXPECT_EQ(formatGameVersion({27, 1, 'C'}), "2701C");
    EXPECT_EQ(formatGameVersion({0, 53, 'Z'}), "0053Z");
}

TEST(FormatGameVersionTest, EveryValidVersionIsZeroPaddedYearWeekAndItsLetter) {
    for (int year = 0; year <= 99; ++year) {
        for (int week = 1; week <= 53; ++week) {
            for (char letter : {'A', 'M', 'Z'}) {
                GameVersion const v{static_cast<std::uint8_t>(year),
                                    static_cast<std::uint8_t>(week), letter};
                std::string const text = formatGameVersion(v);
                ASSERT_EQ(text.size(), 5u) << text;
                for (std::size_t i = 0; i < 4; ++i) {
                    ASSERT_TRUE(std::isdigit(static_cast<unsigned char>(text[i]))) << text;
                }
                EXPECT_EQ(text[4], letter) << text;
                EXPECT_EQ(std::stoi(text.substr(0, 2)), year) << text;
                EXPECT_EQ(std::stoi(text.substr(2, 2)), week) << text;
            }
        }
    }
}

TEST(GameVersionOrderTest, YearDominatesWeekWhichDominatesLetter) {
    EXPECT_LT((GameVersion{26, 53, 'Z'}), (GameVersion{27, 1, 'A'}));
    EXPECT_LT((GameVersion{26, 50, 'B'}), (GameVersion{26, 51, 'A'}));
    EXPECT_LT((GameVersion{26, 50, 'A'}), (GameVersion{26, 50, 'B'}));
    EXPECT_EQ((GameVersion{26, 50, 'A'}), (GameVersion{26, 50, 'A'}));
}

TEST(IsGameVersionTableValidTest, AnEmptyTableIsRejected) { EXPECT_FALSE(tableValid({})); }

TEST(IsGameVersionTableValidTest, OneRowWithLetterAIsAccepted) {
    EXPECT_TRUE(tableValid({row(26, 50, 'A')}));
}

TEST(IsGameVersionTableValidTest, AFirstRowNotStartingAtAIsRejected) {
    EXPECT_FALSE(tableValid({row(26, 50, 'B')}));
}

TEST(IsGameVersionTableValidTest, ConsecutiveLettersInOneWeekAreAccepted) {
    EXPECT_TRUE(tableValid({row(26, 50, 'A'), row(26, 50, 'B'), row(26, 50, 'C')}));
}

TEST(IsGameVersionTableValidTest, ALaterWeekRestartingAtAIsAccepted) {
    EXPECT_TRUE(tableValid({row(26, 49, 'A'), row(26, 50, 'A')}));
    EXPECT_TRUE(tableValid({row(26, 53, 'A'), row(26, 53, 'B'), row(27, 1, 'A')}));
}

TEST(IsGameVersionTableValidTest, EqualOrDescendingNeighboursAreRejected) {
    EXPECT_FALSE(tableValid({row(26, 50, 'A'), row(26, 50, 'A')}));
    EXPECT_FALSE(tableValid({row(26, 50, 'A'), row(26, 49, 'A')}));
    EXPECT_FALSE(tableValid({row(27, 1, 'A'), row(26, 53, 'A')}));
}

TEST(IsGameVersionTableValidTest, ASkippedLetterIsRejected) {
    EXPECT_FALSE(tableValid({row(26, 50, 'A'), row(26, 50, 'C')}));
}

TEST(IsGameVersionTableValidTest, ANewWeekNotStartingAtAIsRejected) {
    EXPECT_FALSE(tableValid({row(26, 49, 'A'), row(26, 50, 'B')}));
}

TEST(IsGameVersionTableValidTest, ARowWithAnInvalidVersionIsRejected) {
    EXPECT_FALSE(tableValid({row(26, 49, 'A'), row(26, 54, 'A')}));
    EXPECT_FALSE(tableValid({row(100, 1, 'A')}));
}

TEST(IsGameVersionTableValidTest, HashesAndSnapshotVersionsNeverChangeTheResult) {
    std::vector<std::vector<GameVersionRecord>> const tables = {
        {row(26, 50, 'A')},
        {row(26, 50, 'B')},
        {row(26, 50, 'A'), row(26, 50, 'B')},
        {row(26, 50, 'A'), row(26, 50, 'C')},
    };
    for (std::vector<GameVersionRecord> const& table : tables) {
        std::vector<GameVersionRecord> other = table;
        for (std::size_t i = 0; i < other.size(); ++i) {
            other[i].kernel_identity_hash = 0x9e3779b97f4a7c15ULL * (i + 1);
            other[i].ski_lock_identity_hash = ~other[i].kernel_identity_hash;
            other[i].snapshot_format_version = static_cast<std::uint8_t>(200 - i);
        }
        EXPECT_EQ(tableValid(table), tableValid(other));
    }
}

TEST(GameVersionTableTest, TheReleasedTableIsValidAndItsNewestRowIsThisBuild) {
    EXPECT_TRUE(isGameVersionTableValid(k_game_versions));
    EXPECT_EQ(k_game_version, k_game_versions.back().version);
}

}  // namespace
}  // namespace unbound
