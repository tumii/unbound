/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/sign_text.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "unbound/common/enum.hpp"
#include "unbound/common/sign_content.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/loadout_stats.hpp"
#include "unbound/game/weapon_ttk.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

SignContent textSign(std::string text) {
    return SignContent{.source = SignSource::k_text, .text = std::move(text)};
}

SignContent weaponSign(SignSource source, WeaponType w) {
    return SignContent{.source = source, .weapon = w};
}

SignContent suitSign(SignSource source, suit::SuitType s) {
    return SignContent{.source = source, .suit = s};
}

bool allPrintable(std::vector<std::string> const& lines) {
    for (std::string const& line : lines) {
        for (char c : line) {
            auto const b = static_cast<unsigned char>(c);
            if (b < 0x20 || b > 0x7E) {
                return false;
            }
        }
    }
    return true;
}

// The documented sanitizing rule: each non-ASCII UTF-8 sequence becomes one space, any other byte
// outside 0x20..0x7E a space too.
std::string sanitized(std::string_view s) {
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        auto const b = static_cast<unsigned char>(s[i]);
        if (b >= 0x80) {
            while (i + 1 < s.size() && (static_cast<unsigned char>(s[i + 1]) & 0xC0U) == 0x80U) {
                ++i;
            }
            out += ' ';
        } else if (b < 0x20 || b > 0x7E) {
            out += ' ';
        } else {
            out += s[i];
        }
    }
    return out;
}

std::vector<WeaponType> allWeapons() {
    std::vector<WeaponType> out;
    for (std::size_t i = 1; i < toUnderlying(WeaponType::k_count); ++i) {
        out.push_back(static_cast<WeaponType>(i));
    }
    return out;
}

std::vector<suit::SuitType> allSuits() {
    std::vector<suit::SuitType> out;
    for (std::size_t i = 0; i < toUnderlying(suit::SuitType::k_count); ++i) {
        out.push_back(static_cast<suit::SuitType>(i));
    }
    return out;
}

bool isFiringNonMelee(WeaponType w) {
    return weapon::category(w) != weapon::WeaponCategoryType::k_melee &&
           weapon::describe(w).firing.pellets > 0;
}

bool hasLineStartingWith(std::vector<std::string> const& lines, std::string_view prefix) {
    for (std::string const& line : lines) {
        if (std::string_view{line}.starts_with(prefix)) {
            return true;
        }
    }
    return false;
}

std::string joined(std::vector<std::string> const& lines) {
    std::string out;
    for (std::string const& line : lines) {
        if (!out.empty()) {
            out += ' ';
        }
        out += line;
    }
    return out;
}

// The first wrap unit of `line`: its first word, with the one-character word after it bound to it.
std::string firstUnit(std::string const& line) {
    std::size_t const space = line.find(' ');
    if (space == std::string::npos) {
        return line;
    }
    std::size_t const next_space = line.find(' ', space + 1);
    std::size_t const next_size =
        (next_space == std::string::npos ? line.size() : next_space) - space - 1;
    return next_size == 1 ? line.substr(0, space + 2) : line.substr(0, space);
}

// The documented greedy wrap: the lines rejoin to the name, each fits the wrap width unless it is
// a single unit (a word, or a word with its bound one-character word), no line after the first
// starts with a one-character word, and no line could have taken the next line's first unit.
void expectGreedyWrap(std::string_view name, std::vector<std::string> const& lines) {
    ASSERT_FALSE(lines.empty()) << name;
    EXPECT_EQ(joined(lines), sanitized(name));
    for (std::size_t i = 0; i < lines.size(); ++i) {
        bool const single_unit = firstUnit(lines[i]) == lines[i];
        EXPECT_TRUE(lines[i].size() <= k_sign_wrap_columns || single_unit)
            << name << ": " << lines[i];
        if (i > 0) {
            EXPECT_GT(lines[i].substr(0, lines[i].find(' ')).size(), 1U)
                << name << ": line " << i << " starts with a stranded suffix";
        }
        if (i + 1 < lines.size()) {
            std::string const next_unit = firstUnit(lines[i + 1]);
            EXPECT_GT(lines[i].size() + 1 + next_unit.size(), k_sign_wrap_columns)
                << name << ": line " << i << " could hold the next word";
        }
    }
}

TEST(SignLines, TextWithoutNewlineIsOneLine) {
    EXPECT_EQ(signLines(textSign("TESTBED")), std::vector<std::string>{"TESTBED"});
}

TEST(SignLines, TextSplitsAtNewlines) {
    EXPECT_EQ(signLines(textSign("ONE\nTWO\nTHREE")),
              (std::vector<std::string>{"ONE", "TWO", "THREE"}));
}

TEST(SignLines, EmptyTextSegmentGivesEmptyLine) {
    EXPECT_EQ(signLines(textSign("A\n\nB")), (std::vector<std::string>{"A", "", "B"}));
}

TEST(SignLines, TextLineIsNotWrapped) {
    std::string const long_line = "THIS LINE IS FAR LONGER THAN THE WRAP WIDTH";
    EXPECT_EQ(signLines(textSign(long_line)), std::vector<std::string>{long_line});
}

TEST(SignLines, LongWeaponNameWrapsAtSpaces) {
    std::string_view const name = weapon::displayName(WeaponType::k_shuriken_launcher_s);
    ASSERT_GT(name.size(), k_sign_wrap_columns);
    std::vector<std::string> const lines =
        signLines(weaponSign(SignSource::k_weapon_name, WeaponType::k_shuriken_launcher_s));
    EXPECT_GE(lines.size(), 2U);
    expectGreedyWrap(name, lines);
}

TEST(SignLines, EveryWeaponAndSuitNameWrapsGreedily) {
    for (WeaponType w : allWeapons()) {
        expectGreedyWrap(weapon::displayName(w),
                         signLines(weaponSign(SignSource::k_weapon_name, w)));
    }
    for (suit::SuitType s : allSuits()) {
        expectGreedyWrap(suit::displayName(s), signLines(suitSign(SignSource::k_suit_name, s)));
    }
}

// A one-character word after another word is bound to it: the line holding it also holds the
// word before it, whatever the name's length.
TEST(SignLines, AOneCharacterSuffixStaysWithTheWordBeforeIt) {
    std::size_t wrapped_with_suffix = 0;
    for (WeaponType w : allWeapons()) {
        std::string const name = sanitized(weapon::displayName(w));
        std::size_t const last_space = name.rfind(' ');
        if (last_space == std::string::npos || name.size() - last_space - 1 != 1) continue;
        std::vector<std::string> const lines = signLines(weaponSign(SignSource::k_weapon_name, w));
        ASSERT_FALSE(lines.empty()) << name;
        std::string const& last = lines.back();
        EXPECT_GE(last.size(), 3U) << name << ": the suffix stands alone";
        EXPECT_EQ(last.back(), name.back()) << name;
        EXPECT_EQ(last[last.size() - 2], ' ') << name;
        if (lines.size() > 1) ++wrapped_with_suffix;
    }
    EXPECT_GT(wrapped_with_suffix, 0U) << "test premise: some suffixed name wraps";
}

// No word is ever split: each word of a name is a whole word of exactly one line, so a word
// longer than k_sign_wrap_columns stands alone and unbroken. (No table name holds such a word
// today; this checks the no-split property over every name.)
TEST(SignLines, WordsStayWhole) {
    auto words = [](std::string const& s) {
        std::vector<std::string> out;
        std::size_t start = 0;
        while (start <= s.size()) {
            std::size_t const end = std::min(s.find(' ', start), s.size());
            if (end > start) {
                out.push_back(s.substr(start, end - start));
            }
            start = end + 1;
        }
        return out;
    };
    auto check = [&](std::string_view name, std::vector<std::string> const& lines) {
        std::vector<std::string> from_lines;
        for (std::string const& line : lines) {
            for (std::string const& w : words(line)) {
                from_lines.push_back(w);
            }
        }
        EXPECT_EQ(from_lines, words(sanitized(name))) << name;
        for (std::string const& line : lines) {
            if (line.size() > k_sign_wrap_columns) {
                EXPECT_EQ(words(line).size(), 1U) << name << ": " << line;
            }
        }
    };
    for (WeaponType w : allWeapons()) {
        check(weapon::displayName(w), signLines(weaponSign(SignSource::k_weapon_name, w)));
    }
    for (suit::SuitType s : allSuits()) {
        check(suit::displayName(s), signLines(suitSign(SignSource::k_suit_name, s)));
    }
}

TEST(SignLines, ShortNameStaysOnOneLine) {
    for (WeaponType w : allWeapons()) {
        std::string_view const name = weapon::displayName(w);
        if (name.size() <= k_sign_wrap_columns) {
            EXPECT_EQ(signLines(weaponSign(SignSource::k_weapon_name, w)).size(), 1U) << name;
        }
    }
}

TEST(SignLines, MagazineLineIffWeaponHasMagazine) {
    bool saw_magazine = false;
    bool saw_plain = false;
    for (WeaponType w : allWeapons()) {
        if (!isFiringNonMelee(w)) {
            continue;
        }
        bool const has_mag = weaponStats(w).magazine > 0;
        (has_mag ? saw_magazine : saw_plain) = true;
        EXPECT_EQ(
            hasLineStartingWith(signLines(weaponSign(SignSource::k_weapon_stats, w)), "MAGAZINE "),
            has_mag)
            << weapon::name(w);
    }
    EXPECT_TRUE(saw_magazine);
    EXPECT_TRUE(saw_plain);
}

TEST(SignLines, ZeroValuedStatsAreOmitted) {
    struct Field {
        std::string_view prefix;
        double (*value)(WeaponStats const&);
    };
    std::vector<Field> const fields = {
        {"DPS ", [](WeaponStats const& s) { return s.dps; }},
        {"SPLASH DPS ", [](WeaponStats const& s) { return s.splash_dps; }},
        {"HITS ", [](WeaponStats const& s) { return s.pouch_refill_s; }},
        {"REFILL ", [](WeaponStats const& s) { return s.pouch_refill_s; }},
        {"PER HIT ", [](WeaponStats const& s) { return s.shot_damage; }},
        {"SHOTS/S ", [](WeaponStats const& s) { return s.shots_per_second; }},
        {"SPEED ", [](WeaponStats const& s) { return s.muzzle_speed_kph; }},
        {"SPLASH ", [](WeaponStats const& s) { return s.splash_radius_m; }},
    };
    bool saw_no_splash = false;
    for (WeaponType w : allWeapons()) {
        if (!isFiringNonMelee(w)) {
            continue;
        }
        WeaponStats const stats = weaponStats(w);
        std::vector<std::string> const lines = signLines(weaponSign(SignSource::k_weapon_stats, w));
        for (Field const& f : fields) {
            EXPECT_EQ(hasLineStartingWith(lines, f.prefix), f.value(stats) > 0.0)
                << weapon::name(w) << " " << f.prefix;
        }
        saw_no_splash = saw_no_splash || stats.splash_radius_m <= 0.0;
    }
    EXPECT_TRUE(saw_no_splash);
}

TEST(SignLines, StatLinesFollowDocumentedOrder) {
    std::vector<std::string_view> const order = {"DPS ",    "SPLASH DPS ", "HITS ",
                                                 "REFILL ", "PER HIT ",    "SHOTS/S ",
                                                 "SPEED ",  "SPLASH ",     "MAGAZINE "};
    for (WeaponType w : allWeapons()) {
        if (!isFiringNonMelee(w)) {
            continue;
        }
        std::size_t next = 0;
        for (std::string const& line : signLines(weaponSign(SignSource::k_weapon_stats, w))) {
            while (next < order.size() && !std::string_view{line}.starts_with(order[next])) {
                ++next;
            }
            EXPECT_LT(next, order.size()) << weapon::name(w) << ": " << line;
            ++next;
        }
    }
}

std::string oneDecimal(double v) {
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.1f", v);
    return buf;
}

std::string hitsLine(WeaponStats const& s) {
    std::string line = "HITS ";
    for (std::size_t i = 0; i < s.hits_to_kill.size(); ++i) {
        line += (i > 0 ? "/" : "") + std::to_string(s.hits_to_kill[i]);
    }
    return line;
}

std::string rounded(double v) { return std::to_string(std::llround(v)); }

// The k_weapon_stats list signLines documents, every line of it, off `weaponStats`.
std::vector<std::string> documentedStatLines(WeaponStats const& s) {
    std::vector<std::string> lines;
    if (s.dps > 0) lines.push_back("DPS " + std::to_string(shownDps(s.dps)));
    if (s.splash_dps > 0) lines.push_back("SPLASH DPS " + std::to_string(shownDps(s.splash_dps)));
    if (s.pouch_refill_s > 0) {
        lines.push_back(hitsLine(s));
        lines.push_back("REFILL " + rounded(s.pouch_refill_s) + " S");
    }
    if (s.shot_damage > 0) lines.push_back("PER HIT " + rounded(s.shot_damage));
    if (s.shots_per_second > 0) lines.push_back("SHOTS/S " + oneDecimal(s.shots_per_second));
    if (s.muzzle_speed_kph > 0) lines.push_back("SPEED " + rounded(s.muzzle_speed_kph) + " KM/H");
    if (s.splash_radius_m > 0) lines.push_back("SPLASH " + oneDecimal(s.splash_radius_m) + " M");
    if (s.magazine > 0) {
        lines.push_back("MAGAZINE " + std::to_string(s.magazine) + ", RELOAD " +
                        oneDecimal(s.magazine_reload_s) + " S");
    }
    return lines;
}

TEST(SignLines, EveryFiringRowShowsExactlyTheDocumentedStatLines) {
    for (WeaponType w : allWeapons()) {
        if (!isFiringNonMelee(w)) continue;
        EXPECT_EQ(signLines(weaponSign(SignSource::k_weapon_stats, w)),
                  documentedStatLines(weaponStats(w)))
            << weapon::name(w);
    }
}

// End to end for a disc: the sign prints the two numbers of the sim's output model, in that order.
TEST(SignLines, ADiscSignOpensWithTheSustainedDpsThenTheSplashDps) {
    WeaponType const disc = WeaponType::k_disc_launcher_s;
    std::vector<std::string> const lines = signLines(weaponSign(SignSource::k_weapon_stats, disc));
    ASSERT_GE(lines.size(), 3U);
    EXPECT_EQ(lines[0], "DPS " + std::to_string(shownDps(sustainedDps(disc))));
    EXPECT_EQ(lines[1], "SPLASH DPS " + std::to_string(shownDps(sustainedSplashDps(disc))));
    EXPECT_TRUE(lines[2].starts_with("PER HIT ")) << lines[2];
}

TEST(SignLines, AChaingunSignShowsOnlyTheOneDps) {
    WeaponType const chaingun = WeaponType::k_chaingun_s;
    std::vector<std::string> const lines =
        signLines(weaponSign(SignSource::k_weapon_stats, chaingun));
    ASSERT_GE(lines.size(), 2U);
    EXPECT_EQ(lines[0], "DPS " + std::to_string(shownDps(sustainedDps(chaingun))));
    EXPECT_TRUE(lines[1].starts_with("PER HIT ")) << lines[1];
    EXPECT_FALSE(hasLineStartingWith(lines, "SPLASH DPS "));
}

TEST(SignLines, ARailgunSignShowsHitsAndRefillAndNoDps) {
    WeaponStats const stats = weaponStats(WeaponType::k_railgun);
    std::vector<std::string> const lines =
        signLines(weaponSign(SignSource::k_weapon_stats, WeaponType::k_railgun));
    ASSERT_GE(lines.size(), 3U);
    EXPECT_EQ(lines[0], hitsLine(stats));
    EXPECT_EQ(lines[1], "REFILL " + rounded(stats.pouch_refill_s) + " S");
    EXPECT_TRUE(lines[2].starts_with("PER HIT ")) << lines[2];
    EXPECT_FALSE(hasLineStartingWith(lines, "DPS "));
    EXPECT_FALSE(hasLineStartingWith(lines, "SPLASH DPS "));
}

TEST(SignLines, MeleeWeaponGivesMeleeStatLines) {
    for (WeaponType w : allWeapons()) {
        if (weapon::category(w) != weapon::WeaponCategoryType::k_melee) {
            continue;
        }
        std::vector<std::string> const melee = meleeStatLines(w);
        std::vector<std::string> const lines = signLines(weaponSign(SignSource::k_weapon_stats, w));
        ASSERT_EQ(lines.size(), melee.size()) << weapon::name(w);
        for (std::size_t i = 0; i < lines.size(); ++i) {
            EXPECT_EQ(lines[i], sanitized(melee[i]));
        }
    }
}

TEST(SignLines, NonAsciiTableTextBecomesPrintable) {
    // meleeStatLines spells N·s with U+00B7, a multi-byte sequence.
    bool saw_non_ascii = false;
    for (std::string const& line : meleeStatLines(WeaponType::k_sword)) {
        saw_non_ascii = saw_non_ascii || sanitized(line) != line;
    }
    ASSERT_TRUE(saw_non_ascii);
    EXPECT_TRUE(
        allPrintable(signLines(weaponSign(SignSource::k_weapon_stats, WeaponType::k_sword))));
}

TEST(SignLines, SuitStatsAreSixLinesFromLoadoutStats) {
    for (suit::SuitType s : allSuits()) {
        LoadoutStats const stats = loadoutStats(defaultLoadout(s));
        std::vector<std::string> const expected = {
            "ARMOR " + std::to_string(stats.armor_max),
            "SHIELD " + std::to_string(stats.shield_max),
            "ENERGY " + std::to_string(stats.energy_max),
            "REGEN " + std::to_string(stats.energy_regen_per_s) + "/S",
            "MASS " + std::to_string(std::lround(stats.mass_kg)) + " KG",
            "WEAPONS " + std::to_string(stats.weapon_slot_count),
        };
        EXPECT_EQ(signLines(suitSign(SignSource::k_suit_stats, s)), expected);
    }
}

SignContent prefixed(SignContent c, std::string prefix) {
    c.text = std::move(prefix);
    return c;
}

TEST(SignLines, AWeaponNamePrefixComesFirstThenTheUnprefixedLines) {
    for (WeaponType w : allWeapons()) {
        SignContent const plain = weaponSign(SignSource::k_weapon_name, w);
        std::vector<std::string> expected{"UTILITY ARM:"};
        for (std::string const& line : signLines(plain)) expected.push_back(line);
        EXPECT_EQ(signLines(prefixed(plain, "UTILITY ARM:")), expected);
    }
}

TEST(SignLines, ASuitNamePrefixComesFirstThenTheUnprefixedLines) {
    for (suit::SuitType s : allSuits()) {
        SignContent const plain = suitSign(SignSource::k_suit_name, s);
        std::vector<std::string> expected{"ARMOUR"};
        for (std::string const& line : signLines(plain)) expected.push_back(line);
        EXPECT_EQ(signLines(prefixed(plain, "ARMOUR")), expected);
    }
}

TEST(SignLines, AnEmptyPrefixLeavesTheNameLinesUnchanged) {
    SignContent const plain = weaponSign(SignSource::k_weapon_name, WeaponType::k_chaingun_s);
    EXPECT_EQ(signLines(prefixed(plain, "")), signLines(plain));
}

TEST(SignLines, APrefixOfExactlyTheWrapWidthStaysOneLine) {
    std::string const prefix(k_sign_wrap_columns, 'A');
    SignContent const plain = weaponSign(SignSource::k_weapon_name, WeaponType::k_chaingun_s);
    std::vector<std::string> const lines = signLines(prefixed(plain, prefix));
    ASSERT_FALSE(lines.empty());
    EXPECT_EQ(lines.front(), prefix);
    EXPECT_EQ(lines.size(), signLines(plain).size() + 1);
}

TEST(SignLines, APrefixWithSpacesIsNotWrapped) {
    std::string const prefix = "A B C D E F G";
    SignContent const plain = suitSign(SignSource::k_suit_name, suit::SuitType::k_heavy);
    EXPECT_EQ(signLines(prefixed(plain, prefix)).front(), prefix);
}

TEST(SignLines, EveryTableOutputIsPrintableAscii) {
    for (WeaponType w : allWeapons()) {
        EXPECT_TRUE(allPrintable(signLines(weaponSign(SignSource::k_weapon_name, w))));
        EXPECT_TRUE(allPrintable(signLines(weaponSign(SignSource::k_weapon_stats, w))));
    }
    for (suit::SuitType s : allSuits()) {
        EXPECT_TRUE(allPrintable(signLines(suitSign(SignSource::k_suit_name, s))));
        EXPECT_TRUE(allPrintable(signLines(suitSign(SignSource::k_suit_stats, s))));
    }
}

}  // namespace
}  // namespace unbound
