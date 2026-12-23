/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/player_name.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// cleanPlayerName: what it keeps, what it drops, and where it ends.
namespace unbound {
namespace {

constexpr std::size_t k_max = 32;

std::string const k_e_acute = "\xC3\xA9";         // U+00E9, two bytes
std::string const k_euro = "\xE2\x82\xAC";        // U+20AC, three bytes
std::string const k_rocket = "\xF0\x9F\x9A\x80";  // U+1F680, four bytes
std::string const k_nbsp = "\xC2\xA0";            // U+00A0
std::string const k_wide_space = "\xE3\x80\x80";  // U+3000

// The cleaned name; every use also checks that cleaning it again changes nothing.
std::string clean(std::string_view raw, std::size_t max_bytes = k_max) {
    std::string const once = cleanPlayerName(raw, max_bytes);
    EXPECT_EQ(cleanPlayerName(once, max_bytes), once) << "not stable";
    EXPECT_LE(once.size(), max_bytes);
    return once;
}

std::string repeated(std::string const& part, std::size_t count) {
    std::string out;
    for (std::size_t i = 0; i < count; ++i) out += part;
    return out;
}

// `code` as UTF-8, surrogates included (which makes them ill-formed).
std::string utf8(char32_t code) {
    auto const tail = [&](int shift) { return static_cast<char>(0x80 | ((code >> shift) & 0x3F)); };
    if (code < 0x80) return {static_cast<char>(code)};
    if (code < 0x800) return {static_cast<char>(0xC0 | (code >> 6)), tail(0)};
    if (code < 0x10000) return {static_cast<char>(0xE0 | (code >> 12)), tail(6), tail(0)};
    return {static_cast<char>(0xF0 | (code >> 18)), tail(12), tail(6), tail(0)};
}

TEST(CleanPlayerNameTest, AnEmptyNameStaysEmpty) { EXPECT_EQ(clean(""), ""); }

TEST(CleanPlayerNameTest, VisibleCharactersOfEveryLengthAreKept) {
    for (std::string const& name :
         {std::string{"ada"}, std::string{"[x] ~A-9_!"}, k_e_acute, k_euro, k_rocket,
          "a" + k_e_acute + "b" + k_euro + "c" + k_rocket + "d"}) {
        EXPECT_EQ(clean(name), name);
    }
}

TEST(CleanPlayerNameTest, EveryDroppedRangeGoesAtBothEndsAndItsNeighboursStay) {
    for (auto const& [first, last] : std::vector<std::pair<char32_t, char32_t>>{
             {0x0000, 0x001F},
             {0x007F, 0x009F},
             {0x00AD, 0x00AD},
             {0x061C, 0x061C},
             {0x200B, 0x200F},
             {0x2028, 0x202E},
             {0x2060, 0x206F},
             {0xFEFF, 0xFEFF},
         }) {
        SCOPED_TRACE(static_cast<unsigned>(first));
        EXPECT_EQ(clean("a" + utf8(first) + "b"), "ab");
        EXPECT_EQ(clean("a" + utf8(last) + "b"), "ab");
        if (first > 0) {
            std::string const before = "a" + utf8(first - 1) + "b";
            EXPECT_EQ(clean(before), before);
        }
        std::string const after = "a" + utf8(last + 1) + "b";
        EXPECT_EQ(clean(after), after);
    }
}

TEST(CleanPlayerNameTest, SeparatorsAndEmbeddingsAreDroppedWhereTheirGroupsMeet) {
    for (char32_t const code : {0x2028, 0x2029, 0x202A}) {
        EXPECT_EQ(clean("a" + utf8(code) + "b"), "ab") << static_cast<unsigned>(code);
    }
}

TEST(CleanPlayerNameTest, ANameIsOneLineWithoutNul) {
    EXPECT_EQ(clean("ada\nlove"), "adalove");
    EXPECT_EQ(clean("ada\r\n"), "ada");
    EXPECT_EQ(clean(std::string_view("a\0da", 4)), "ada");
}

TEST(CleanPlayerNameTest, BytesOfNoWellFormedSequenceAreDropped) {
    for (std::string const& bad : {
             std::string{"\x80"},              // a lone continuation byte
             std::string{"\xBF\xBF"},          // two of them
             std::string{"\xC3"},              // a lead byte alone
             std::string{"\xE2\x82"},          // a sequence one byte short
             std::string{"\xF0\x9F\x9A"},      // and a longer one
             std::string{"\xC0\xAF"},          // overlong, two bytes
             std::string{"\xC1\xBF"},          // the largest two-byte one
             std::string{"\xE0\x80\xAF"},      // overlong, three bytes
             std::string{"\xE0\x9F\xBF"},      // the largest three-byte one
             std::string{"\xF0\x80\x80\xAF"},  // overlong, four bytes
             std::string{"\xF0\x8F\xBF\xBF"},  // the largest four-byte one
             utf8(0xD800),                     // the first surrogate
             utf8(0xDFFF),                     // the last one
             utf8(0x110000),                   // the first value past U+10FFFF
             std::string{"\xF5\x80\x80\x80"},  // a lead byte only such values have
             std::string{"\xFF"},              // never in UTF-8
         }) {
        SCOPED_TRACE(::testing::PrintToString(bad));
        // The ASCII letter after it is no part of it.
        EXPECT_EQ(clean("a" + bad + "b"), "ab");
        EXPECT_EQ(clean("ab" + bad), "ab") << "at the end";
        EXPECT_EQ(clean("a" + bad + k_e_acute), "a" + k_e_acute)
            << "a valid character right after it stays";
        EXPECT_EQ(clean(bad), k_invalid_player_name);
    }
}

TEST(CleanPlayerNameTest, TheWellFormedNeighboursOfIllFormedValuesAreKept) {
    for (char32_t const code : {0x7E, 0x07FF, 0x0800, 0xD7FF, 0xE000, 0xFFFD, 0x10000, 0x10FFFF}) {
        std::string const name = "a" + utf8(code) + "b";
        EXPECT_EQ(clean(name), name) << static_cast<unsigned>(code);
    }
}

TEST(CleanPlayerNameTest, WhatADroppedCharacterSeparatedNeverJoinsIntoACharacter) {
    EXPECT_EQ(clean("a\xC3\n\xA9z"), "az");
}

TEST(CleanPlayerNameTest, ANameWithNothingToShowIsTheInvalidName) {
    for (std::string const& raw :
         {std::string{"\n\x01\x7F"}, utf8(0x200B) + utf8(0xFEFF), std::string{" "},
          std::string{"   "}, k_nbsp, k_wide_space, " " + k_nbsp + k_wide_space,
          " \n" + utf8(0x200B) + k_nbsp + "\xFF"}) {
        SCOPED_TRACE(::testing::PrintToString(raw));
        EXPECT_EQ(clean(raw), k_invalid_player_name);
    }
}

TEST(CleanPlayerNameTest, SpacesInsideAndAroundVisibleCharactersAreKept) {
    for (std::string const& name : {std::string{"ada love"}, std::string{"  ada  "},
                                    k_nbsp + "ada" + k_wide_space, std::string{" a"}}) {
        EXPECT_EQ(clean(name), name);
    }
}

// ---- the length ----------------------------------------------------------------------------

TEST(CleanPlayerNameTest, ANameOfTheLimitIsWholeAndALongerOneIsCutThere) {
    std::string const longest(k_max, 'x');
    EXPECT_EQ(clean(longest), longest);
    EXPECT_EQ(clean(longest + "y"), longest);
    std::string const wide = repeated(k_rocket, k_max / k_rocket.size());
    ASSERT_EQ(wide.size(), k_max);
    EXPECT_EQ(clean(wide), wide);
    EXPECT_EQ(clean(wide + "y"), wide);
}

TEST(CleanPlayerNameTest, ACharacterAcrossTheLimitIsLeftOutWholeAndEndsTheName) {
    for (std::string const& wide : {k_e_acute, k_euro, k_rocket}) {
        for (std::size_t room = 1; room < wide.size(); ++room) {
            std::string const start(k_max - room, 'x');
            EXPECT_EQ(clean(start + wide), start);
            EXPECT_EQ(clean(start + wide + "y"), start) << "though the y alone would fit";
        }
        std::string const fits(k_max - wide.size(), 'x');
        EXPECT_EQ(clean(fits + wide), fits + wide);
    }
}

TEST(CleanPlayerNameTest, DroppedBytesDoNotCountTowardsTheLimit) {
    std::string raw(k_max, '\n');
    for (std::size_t i = 0; i < k_max; ++i) raw += "x\x01\xFF" + utf8(0x200B);
    EXPECT_EQ(clean(raw), std::string(k_max, 'x'));
}

TEST(CleanPlayerNameTest, VisibleCharactersPastTheCutDoNotMakeANameOfSpacesUsable) {
    EXPECT_EQ(clean(std::string(k_max, ' ') + "ada"), k_invalid_player_name);
    std::string const last_fits = std::string(k_max - 1, ' ') + "a";
    EXPECT_EQ(clean(last_fits + "da"), last_fits);
}

TEST(CleanPlayerNameTest, TheSmallestLimitHoldsTheInvalidNameWhole) {
    std::size_t const smallest = k_invalid_player_name.size();
    EXPECT_EQ(clean("\n", smallest), k_invalid_player_name);
    EXPECT_EQ(clean(std::string(smallest, ' ') + "a", smallest), k_invalid_player_name);
    std::string const full(smallest, 'x');
    EXPECT_EQ(clean(full, smallest), full);
    EXPECT_EQ(clean(full + "y", smallest), full);
}

// Any bytes at all give a name that is stable, fits and is empty only for no bytes.
TEST(CleanPlayerNameTest, AnyBytesGiveAStableNameThatFits) {
    std::mt19937 random(20261222);
    auto const below = [&](std::size_t n) { return static_cast<std::size_t>(random() % n); };
    // Plain bytes seldom form a character, so half the parts are whole or cut ones.
    std::array<std::string, 9> const parts = {"a",    " ",          k_e_acute,    k_euro, k_rocket,
                                              k_nbsp, k_wide_space, utf8(0x200B), "\n"};
    for (int round = 0; round < 20'000; ++round) {
        std::string raw;
        for (std::size_t n = 1 + below(24); n > 0; --n) {
            if (below(2) == 0) {
                raw += static_cast<char>(below(256));
            } else {
                std::string const& part = parts.at(below(parts.size()));
                raw += part.substr(0, 1 + below(part.size()));
            }
        }
        SCOPED_TRACE(::testing::PrintToString(raw));
        for (std::size_t const limit : {k_invalid_player_name.size(), k_max}) {
            EXPECT_FALSE(clean(raw, limit).empty());
        }
        if (::testing::Test::HasFailure()) return;
    }
}

}  // namespace
}  // namespace unbound
