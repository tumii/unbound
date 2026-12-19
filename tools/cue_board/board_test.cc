/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/cue_board/board.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "src/unbound/audio/sound_cues.hpp"
#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/audio/synth.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapon_type.hpp"

namespace unbound::cue_board {
namespace {

using weapon::WeaponType;

struct Board {
    std::vector<BoardFile> files;
    std::map<std::string, std::vector<float>> by_name;
    std::vector<SheetEntry> index;
};

Board build() {
    Board b;
    buildCueBoard([&b](BoardFile const& f) { b.files.push_back(f); }, &b.index);
    for (auto const& f : b.files) b.by_name[f.name] = f.interleaved;
    return b;
}

Board const& board() {
    static Board const k_board = build();
    return k_board;
}

bool startsWith(std::string const& s, std::string const& p) { return s.rfind(p, 0) == 0; }
bool endsWith(std::string const& s, std::string const& x) {
    return s.size() >= x.size() && s.compare(s.size() - x.size(), x.size(), x) == 0;
}

std::size_t countPrefix(std::string const& prefix) {
    std::size_t n = 0;
    for (auto const& f : board().files) n += startsWith(f.name, prefix) ? 1 : 0;
    return n;
}

std::vector<float> stereo(std::vector<float> const& mono) {
    std::vector<float> out;
    out.reserve(mono.size() * 2);
    for (float s : mono) {
        out.push_back(s);
        out.push_back(s);
    }
    return out;
}

std::vector<float> const& file(std::string const& name) {
    static std::vector<float> const k_empty;
    auto it = board().by_name.find(name);
    EXPECT_NE(it, board().by_name.end()) << name;
    return it == board().by_name.end() ? k_empty : it->second;
}

std::int64_t frames(std::vector<float> const& v) { return static_cast<std::int64_t>(v.size() / 2); }

std::int64_t gapFrames() { return std::int64_t{k_sheet_gap_ms} * k_board_sample_rate / 1000; }

double rms(std::vector<float> const& v, double from_s, double len_s) {
    auto const a = static_cast<std::size_t>(from_s * k_board_sample_rate) * 2;
    auto const b = static_cast<std::size_t>((from_s + len_s) * k_board_sample_rate) * 2;
    double sum = 0.0;
    std::size_t n = 0;
    for (std::size_t i = a; i < b && i < v.size(); ++i, ++n) sum += double{v[i]} * v[i];
    return n == 0 ? 0.0 : std::sqrt(sum / static_cast<double>(n));
}

double spinupS(WeaponType w) {
    return static_cast<double>(weaponSpinup(w).numerical_value_in(ns)) / 1e9;
}

constexpr WeaponType k_chainguns[] = {WeaponType::k_chaingun_s, WeaponType::k_chaingun_m,
                                      WeaponType::k_chaingun_l};

std::size_t weaponCountSwordToFlagThrow() {
    return static_cast<std::size_t>(WeaponType::k_flag_throw) -
           static_cast<std::size_t>(WeaponType::k_sword) + 1;
}

TEST(CueBoardNames, AreUniqueAndEndInWav) {
    std::set<std::string> names;
    for (auto const& f : board().files) {
        EXPECT_TRUE(endsWith(f.name, ".wav")) << f.name;
        EXPECT_TRUE(names.insert(f.name).second) << "duplicate " << f.name;
    }
}

TEST(CueBoardNames, FireSetHasTwoFilesPerWeaponFromSwordToFlagThrow) {
    EXPECT_EQ(countPrefix("fire_"), 2 * weaponCountSwordToFlagThrow());
}

TEST(CueBoardNames, ExplosionSetHasTwoFilesPerExplosionRow) {
    EXPECT_EQ(countPrefix("explosion_"), 2 * weapon::k_explosion_extensions.size());
}

TEST(CueBoardNames, EachChaingunHasASpinAndABurstFile) {
    for (char const* w : {"chaingun_s", "chaingun_m", "chaingun_l"}) {
        EXPECT_EQ(board().by_name.count(std::string("spin_") + w + ".wav"), 1U) << w;
        EXPECT_EQ(board().by_name.count(std::string("burst_") + w + ".wav"), 1U) << w;
    }
    EXPECT_EQ(countPrefix("spin_"), std::size(k_chainguns));
}

TEST(CueBoardFiles, AreEvenNonEmptyAndLeftEqualsRight) {
    for (auto const& f : board().files) {
        ASSERT_FALSE(f.interleaved.empty()) << f.name;
        ASSERT_EQ(f.interleaved.size() % 2, 0U) << f.name;
        for (std::size_t i = 0; i < f.interleaved.size(); i += 2) {
            ASSERT_EQ(f.interleaved[i], f.interleaved[i + 1]) << f.name << " frame " << i / 2;
        }
    }
}

TEST(CueBoardFiles, FileOrderIsFireExplosionBounceCueSpinBurstThenSheets) {
    std::vector<std::string> const order = {"fire_", "explosion_", "bounce_", "cue_",
                                            "spin_", "burst_",     "sheet_"};
    std::size_t rank = 0;
    for (auto const& f : board().files) {
        std::size_t r = order.size();
        for (std::size_t i = 0; i < order.size(); ++i) {
            if (startsWith(f.name, order[i])) r = i;
        }
        ASSERT_LT(r, order.size()) << f.name;
        // spin and burst files interleave per chaingun, so they share one rank.
        std::size_t const merged = r == 5 ? 4 : r;
        EXPECT_GE(merged, rank) << f.name;
        rank = merged;
    }
}

TEST(CueBoardFiles, FireFileIsTheRenderedRecipeOnBothChannels) {
    SoundEvent e;
    e.kind = SoundKind::k_fire;
    e.origin = SoundOrigin::k_remote;
    e.weapon = WeaponType::k_disc_launcher_m;
    EXPECT_EQ(file("fire_disc_launcher_m_remote.wav"),
              stereo(renderRecipe(cueRecipe(e), k_board_sample_rate)));
}

TEST(CueBoardFiles, ExplosionFileIsTheRenderedRecipeOnBothChannels) {
    SoundEvent e;
    e.kind = SoundKind::k_explosion;
    e.origin = SoundOrigin::k_remote;
    e.weapon = WeaponType::k_mortar;
    EXPECT_EQ(file("explosion_mortar_remote.wav"),
              stereo(renderRecipe(cueRecipe(e), k_board_sample_rate)));
}

TEST(CueBoardFiles, HurtCueFileIsTheRenderedRecipeAtItsIntensity) {
    SoundEvent e;
    e.kind = SoundKind::k_hurt;
    e.weapon = WeaponType::k_none;
    e.intensity = 0.5;
    EXPECT_EQ(file("cue_hurt_50.wav"), stereo(renderRecipe(cueRecipe(e), k_board_sample_rate)));
}

TEST(CueBoardSheets, FireLocalSheetIsItsEntriesInOrderEachFollowedByAGap) {
    std::vector<float> const& sheet = file("sheet_fire_local.wav");
    std::int64_t running = 0;
    std::size_t entries = 0;
    for (auto const& se : board().index) {
        if (se.sheet != "sheet_fire_local.wav") continue;
        ++entries;
        EXPECT_TRUE(startsWith(se.entry, "fire_") && endsWith(se.entry, "_local.wav")) << se.entry;
        EXPECT_EQ(se.start_sample, running) << se.entry;
        std::vector<float> const& e = file(se.entry);
        auto const at = static_cast<std::size_t>(running) * 2;
        ASSERT_LE(at + e.size() + static_cast<std::size_t>(gapFrames()) * 2, sheet.size());
        EXPECT_TRUE(std::equal(e.begin(), e.end(), sheet.begin() + static_cast<std::ptrdiff_t>(at)))
            << se.entry;
        for (std::size_t i = at + e.size(); i < at + e.size() + gapFrames() * 2; ++i) {
            ASSERT_EQ(sheet[i], 0.0F) << "gap after " << se.entry;
        }
        running += frames(e) + gapFrames();
    }
    EXPECT_EQ(entries, weaponCountSwordToFlagThrow());
    EXPECT_EQ(frames(sheet), running);
}

TEST(CueBoardSheets, EveryIndexEntryNamesABoardFileAndASheet) {
    for (auto const& se : board().index) {
        EXPECT_TRUE(startsWith(se.sheet, "sheet_")) << se.sheet;
        EXPECT_EQ(board().by_name.count(se.sheet), 1U) << se.sheet;
        EXPECT_EQ(board().by_name.count(se.entry), 1U) << se.entry;
    }
}

TEST(CueBoard, TwoCallsGiveEqualFiles) {
    Board const again = build();
    ASSERT_EQ(again.files.size(), board().files.size());
    for (std::size_t i = 0; i < again.files.size(); ++i) {
        EXPECT_EQ(again.files[i].name, board().files[i].name);
        EXPECT_TRUE(again.files[i].interleaved == board().files[i].interleaved)
            << again.files[i].name;
    }
}

// Smoke: the whole board through a counting sink, as the binary drives it.
TEST(CueBoardSmoke, CountsEveryFileSetAndNoFileIsEmpty) {
    std::size_t count = 0;
    std::size_t bytes = 0;
    std::size_t empty = 0;
    std::vector<SheetEntry> index;
    buildCueBoard(
        [&](BoardFile const& f) {
            ++count;
            bytes += f.interleaved.size() * sizeof(float);
            empty += f.interleaved.empty() ? 1 : 0;
        },
        &index);
    std::size_t sum = 0;
    for (char const* p : {"fire_", "explosion_", "bounce_", "cue_", "spin_", "burst_", "sheet_"}) {
        sum += countPrefix(p);
    }
    EXPECT_EQ(count, sum);
    EXPECT_EQ(count, board().files.size());
    EXPECT_GT(bytes, 0U);
    EXPECT_EQ(empty, 0U);
    EXPECT_EQ(countPrefix("sheet_"), 5U);  // fire and explosion per origin, plus cues
}

TEST(SpinPass, EveryChaingunWithAndWithoutFireIsStereoAndLeftEqualsRight) {
    for (WeaponType w : k_chainguns) {
        for (bool fire : {false, true}) {
            std::vector<float> const v = spinPass(w, fire);
            ASSERT_FALSE(v.empty());
            ASSERT_EQ(v.size() % 2, 0U);
            for (std::size_t i = 0; i < v.size(); i += 2) ASSERT_EQ(v[i], v[i + 1]);
        }
    }
}

TEST(SpinPass, LengthGrowsWithTwiceTheSpinupDifference) {
    std::int64_t const piece = k_board_sample_rate / 100;
    std::int64_t const s = frames(spinPass(WeaponType::k_chaingun_s, false));
    std::int64_t const l = frames(spinPass(WeaponType::k_chaingun_l, false));
    double const expect = 2.0 *
                          (spinupS(WeaponType::k_chaingun_l) - spinupS(WeaponType::k_chaingun_s)) *
                          k_board_sample_rate;
    EXPECT_NEAR(static_cast<double>(l - s), expect, static_cast<double>(piece));
}

TEST(SpinPass, LengthIsThreeSecondsPlusTwoSpinups) {
    for (WeaponType w : k_chainguns) {
        double const expect = (3.0 + 2.0 * spinupS(w)) * k_board_sample_rate;
        EXPECT_NEAR(static_cast<double>(frames(spinPass(w, false))), expect,
                    k_board_sample_rate / 100.0);
    }
}

TEST(SpinPass, WithoutFireTheFirstHalfSecondIsSilent) {
    for (WeaponType w : k_chainguns) {
        std::vector<float> const v = spinPass(w, false);
        for (std::size_t i = 0; i < static_cast<std::size_t>(k_board_sample_rate) && i < v.size();
             ++i) {
            ASSERT_EQ(v[i], 0.0F) << "sample " << i;
        }
    }
}

TEST(SpinPass, HoldWindowSoundsAndFireAddsEnergy) {
    for (WeaponType w : k_chainguns) {
        double const from = 0.5 + spinupS(w) + 0.1;
        double const dry = rms(spinPass(w, false), from, 1.0);
        double const wet = rms(spinPass(w, true), from, 1.0);
        EXPECT_GT(dry, 0.0);
        EXPECT_GT(wet, dry);
    }
}

TEST(SpinPass, IsDeterministic) {
    EXPECT_EQ(spinPass(WeaponType::k_chaingun_m, true), spinPass(WeaponType::k_chaingun_m, true));
}

TEST(IndexText, OneLinePerEntryWithThreeDecimals) {
    std::vector<SheetEntry> const in = {{"sheet_a.wav", 24'000, "x.wav"},
                                        {"sheet_a.wav", 0, "y.wav"}};
    EXPECT_EQ(indexText(in), "sheet_a.wav\t0.500\tx.wav\nsheet_a.wav\t0.000\ty.wav\n");
}

TEST(IndexText, EmptyIndexGivesEmptyText) { EXPECT_EQ(indexText({}), ""); }

TEST(IndexText, BoardIndexHasOneLinePerEntry) {
    std::string const text = indexText(board().index);
    EXPECT_EQ(static_cast<std::size_t>(std::count(text.begin(), text.end(), '\n')),
              board().index.size());
}

}  // namespace
}  // namespace unbound::cue_board
