/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/voice_samples.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/game/voice_words.hpp"

namespace unbound::app {
namespace {

namespace fs = std::filesystem;

constexpr auto k_shazbot = static_cast<std::size_t>(VoiceLineId::k_shazbot);

void put32(std::string& b, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) b.push_back(static_cast<char>((v >> (8U * i)) & 0xFFU));
}
void put16(std::string& b, std::uint16_t v) {
    b.push_back(static_cast<char>(v & 0xFFU));
    b.push_back(static_cast<char>(v >> 8U));
}

// A minimal mono PCM16 WAV of `samples` at 22050 Hz.
std::string monoWav(std::vector<std::int16_t> const& samples) {
    std::string b = "RIFF";
    put32(b, static_cast<std::uint32_t>(36 + samples.size() * 2));
    b += "WAVEfmt ";
    put32(b, 16);
    put16(b, 1);
    put16(b, 1);
    put32(b, 22'050);
    put32(b, 22'050 * 2);
    put16(b, 2);
    put16(b, 16);
    b += "data";
    put32(b, static_cast<std::uint32_t>(samples.size() * 2));
    for (std::int16_t s : samples) put16(b, static_cast<std::uint16_t>(s));
    return b;
}

fs::path freshDir(std::string const& name) {
    fs::path const dir = fs::path(::testing::TempDir()) / name;
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

void writeSample(fs::path const& dir, std::string const& bytes) {
    fs::path const file =
        dir / std::string(voiceLineDescription(VoiceLineId::k_shazbot).sample_file);
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << bytes;
}

TEST(LoadVoiceSamplesTest, AValidWavFillsItsLinesEntry) {
    fs::path const dir = freshDir("voice_samples_valid");
    writeSample(dir, monoWav({16384, -16384, 0}));
    VoiceSampleBank const bank = loadVoiceSamples(dir);
    ASSERT_TRUE(bank[k_shazbot].has_value());
    EXPECT_EQ(bank[k_shazbot]->sample_rate, 22'050);
    EXPECT_EQ(bank[k_shazbot]->samples.size(), 3U);
}

TEST(LoadVoiceSamplesTest, AMissingFileLeavesTheEntryEmpty) {
    VoiceSampleBank const bank = loadVoiceSamples(freshDir("voice_samples_missing"));
    EXPECT_FALSE(bank[k_shazbot].has_value());
}

TEST(LoadVoiceSamplesTest, AGarbageFileLeavesTheEntryEmpty) {
    fs::path const dir = freshDir("voice_samples_garbage");
    writeSample(dir, "this is not a wave file at all");
    EXPECT_FALSE(loadVoiceSamples(dir)[k_shazbot].has_value());
}

TEST(LoadVoiceSamplesTest, OnlyShazbotsEntryHasAClipWhenOnlyItsFileExists) {
    fs::path const dir = freshDir("voice_samples_only_shazbot");
    writeSample(dir, monoWav({16384, -16384, 0}));
    ASSERT_TRUE(fs::exists(dir / "shazbot.wav"));
    VoiceSampleBank const bank = loadVoiceSamples(dir);
    ASSERT_EQ(bank.size(), k_voice_clip_count);
    for (std::size_t i = 0; i < bank.size(); ++i) {
        EXPECT_EQ(bank[i].has_value(), i == k_shazbot) << i;
    }
}

TEST(LoadVoiceSamplesTest, ANonexistentPackDirLeavesEveryEntryEmpty) {
    fs::path const dir = freshDir("voice_samples_absent") / "no_such_pack";
    ASSERT_FALSE(fs::exists(dir));
    VoiceSampleBank const bank = loadVoiceSamples(dir);
    ASSERT_EQ(bank.size(), k_voice_clip_count);
    for (std::size_t i = 0; i < bank.size(); ++i) EXPECT_FALSE(bank[i].has_value()) << i;
}

// -- voicePackNameValid ----------------------------------------------

TEST(VoicePackNameValidTest, AcceptsLowercaseDigitsUnderscoreAndDashFromOneTo32Chars) {
    for (std::string const name :
         {std::string("a"), std::string(32, 'z'), std::string("t2_male1"), std::string("my-pack"),
          std::string("standin"), std::string("0_-9")}) {
        EXPECT_TRUE(voicePackNameValid(name)) << name;
    }
}

TEST(VoicePackNameValidTest, RejectsEmptyTooLongUppercaseSeparatorsDotsSpacesAndNonAscii) {
    for (std::string const name :
         {std::string(), std::string(33, 'z'), std::string("T2"), std::string("aB"),
          std::string("a/b"), std::string("a\\b"), std::string("a.b"), std::string(".."),
          std::string("a b"), std::string("caf\xC3\xA9"), std::string("\xFF")}) {
        EXPECT_FALSE(voicePackNameValid(name)) << name;
    }
}

// -- loadVoicePack ---------------------------------------------------

constexpr std::size_t k_lines = static_cast<std::size_t>(VoiceLineId::k_count);

std::string sampleFile(std::size_t i) {
    return std::string(voiceLineDescription(static_cast<VoiceLineId>(i)).sample_file);
}

void writeLine(fs::path const& dir, std::size_t line, std::string const& bytes) {
    fs::path const file = dir / sampleFile(line);
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << bytes;
}

// Stand-in clips have 2 samples, pack clips 5, so an entry's source shows in its length.
constexpr std::size_t k_standin_len = 2;
constexpr std::size_t k_pack_len = 5;
std::string standinWav() { return monoWav({100, -100}); }
std::string packWav() { return monoWav({1, 2, 3, 4, 5}); }

// The fallback pack of these tests, a name no shipped pack has.
constexpr std::string_view k_fb = "fb";

// A root whose sounds/voice/fb holds a clip for every line with a sample_file except
// `skip` (k_lines for none).
fs::path standinRoot(std::string const& name, std::size_t skip = k_lines) {
    fs::path const root = freshDir(name);
    fs::path const dir = root / "sounds" / "voice" / std::string(k_fb);
    fs::create_directories(dir);
    for (std::size_t i = 0; i < k_lines; ++i) {
        if (i != skip && !sampleFile(i).empty()) writeLine(dir, i, standinWav());
    }
    return root;
}

fs::path packDir(fs::path const& root, std::string const& pack) {
    fs::path const dir = root / "sounds" / "voice" / pack;
    fs::create_directories(dir);
    return dir;
}

// The first and last lines that have a sample_file.
std::vector<std::size_t> someLines() {
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < k_lines; ++i) {
        if (!sampleFile(i).empty()) out.push_back(i);
    }
    return {out.front(), out.back()};
}

std::size_t filled(VoiceSampleBank const& bank) {
    std::size_t n = 0;
    for (auto const& entry : bank) n += entry.has_value() ? 1U : 0U;
    return n;
}

void expectSameBank(VoiceSampleBank const& actual, VoiceSampleBank const& expected) {
    ASSERT_EQ(actual.size(), expected.size());
    for (std::size_t i = 0; i < actual.size(); ++i) {
        ASSERT_EQ(actual[i].has_value(), expected[i].has_value()) << i;
        if (!actual[i]) continue;
        EXPECT_EQ(actual[i]->sample_rate, expected[i]->sample_rate) << i;
        EXPECT_EQ(actual[i]->samples, expected[i]->samples) << i;
    }
}

void expectStandinFallback(VoicePackLoad const& load, fs::path const& root) {
    EXPECT_EQ(load.pack, k_fb);
    EXPECT_EQ(load.lines_from_pack, 0U);
    expectSameBank(load.bank, loadVoiceSamples(root / "sounds" / "voice" / std::string(k_fb)));
}

TEST(LoadVoicePackTest, RequestingTheFallbackLoadsTheFallbackDirectory) {
    fs::path const root = standinRoot("voice_pack_standin");
    VoicePackLoad const load = loadVoicePack({root.string()}, k_fb, k_fb);
    VoiceSampleBank const expected =
        loadVoiceSamples(root / "sounds" / "voice" / std::string(k_fb));
    EXPECT_EQ(load.pack, k_fb);
    expectSameBank(load.bank, expected);
    EXPECT_EQ(load.lines_from_pack, filled(expected));
    EXPECT_GT(load.lines_from_pack, 0U);
}

TEST(LoadVoicePackTest, APackWithSomeLinesFillsThoseAndTakesTheRestFromStandin) {
    fs::path const root = standinRoot("voice_pack_subset");
    fs::path const pack = packDir(root, "mine");
    std::vector<std::size_t> const ours = someLines();
    for (std::size_t i : ours) writeLine(pack, i, packWav());
    VoicePackLoad const load = loadVoicePack({root.string()}, "mine", k_fb);
    EXPECT_EQ(load.pack, "mine");
    EXPECT_EQ(load.lines_from_pack, ours.size());
    for (std::size_t i = 0; i < k_lines; ++i) {
        if (sampleFile(i).empty()) continue;
        ASSERT_TRUE(load.bank[i].has_value()) << i;
        bool const from_pack = i == ours.front() || i == ours.back();
        EXPECT_EQ(load.bank[i]->samples.size(), from_pack ? k_pack_len : k_standin_len) << i;
    }
}

TEST(LoadVoicePackTest, AnAbsentPackFallsBackToStandin) {
    fs::path const root = standinRoot("voice_pack_absent");
    expectStandinFallback(loadVoicePack({root.string()}, "nosuchpack", k_fb), root);
}

TEST(LoadVoicePackTest, AnInvalidNameFallsBackToStandin) {
    fs::path const root = standinRoot("voice_pack_invalid");
    // sounds/voice/../fb exists, so accepting "../fb" would load this pack clip.
    writeLine(root / "sounds" / std::string(k_fb), someLines().front(), packWav());
    for (std::string const name : {std::string("../fb"), std::string()}) {
        expectStandinFallback(loadVoicePack({root.string()}, name, k_fb), root);
    }
}

TEST(LoadVoicePackTest, AGarbagePackFileKeepsStandinsClipAndIsNotCounted) {
    fs::path const root = standinRoot("voice_pack_garbage");
    fs::path const pack = packDir(root, "mine");
    std::vector<std::size_t> const lines = someLines();
    writeLine(pack, lines.front(), "this is not a wave file at all");
    writeLine(pack, lines.back(), packWav());
    VoicePackLoad const load = loadVoicePack({root.string()}, "mine", k_fb);
    EXPECT_EQ(load.pack, "mine");
    EXPECT_EQ(load.lines_from_pack, 1U);
    ASSERT_TRUE(load.bank[lines.front()].has_value());
    EXPECT_EQ(load.bank[lines.front()]->samples.size(), k_standin_len);
    ASSERT_TRUE(load.bank[lines.back()].has_value());
    EXPECT_EQ(load.bank[lines.back()]->samples.size(), k_pack_len);
}

TEST(LoadVoicePackTest, ALineMissingFromPackAndStandinStaysEmpty) {
    std::size_t const gap = someLines().front();
    fs::path const root = standinRoot("voice_pack_gap", gap);
    writeLine(packDir(root, "mine"), someLines().back(), packWav());
    VoicePackLoad const load = loadVoicePack({root.string()}, "mine", k_fb);
    EXPECT_EQ(load.pack, "mine");
    EXPECT_FALSE(load.bank[gap].has_value());
}

TEST(LoadVoicePackTest, APackOnlyInTheSecondRootIsFound) {
    fs::path const first = standinRoot("voice_pack_root1");
    fs::path const second = freshDir("voice_pack_root2");
    std::size_t const line = someLines().front();
    writeLine(packDir(second, "mine"), line, packWav());
    VoicePackLoad const load = loadVoicePack({first.string(), second.string()}, "mine", k_fb);
    EXPECT_EQ(load.pack, "mine");
    EXPECT_EQ(load.lines_from_pack, 1U);
    ASSERT_TRUE(load.bank[line].has_value());
    EXPECT_EQ(load.bank[line]->samples.size(), k_pack_len);
}

TEST(LoadVoicePackTest, ThePackInTheFirstRootWinsOverTheSecond) {
    fs::path const first = standinRoot("voice_pack_first1");
    fs::path const second = freshDir("voice_pack_first2");
    std::size_t const line = someLines().front();
    writeLine(packDir(first, "mine"), line, packWav());
    writeLine(packDir(second, "mine"), line, monoWav({7, 7, 7, 7, 7, 7, 7, 7, 7}));
    VoicePackLoad const load = loadVoicePack({first.string(), second.string()}, "mine", k_fb);
    EXPECT_EQ(load.pack, "mine");
    ASSERT_TRUE(load.bank[line].has_value());
    EXPECT_EQ(load.bank[line]->samples.size(), k_pack_len);
}

TEST(LoadVoicePackTest, APackNameThatIsARegularFileFallsBackToStandin) {
    fs::path const root = standinRoot("voice_pack_regular_file");
    std::ofstream(root / "sounds" / "voice" / "mine") << "not a directory";
    expectStandinFallback(loadVoicePack({root.string()}, "mine", k_fb), root);
}

// -- word clips --------------------------------------------------------

constexpr std::size_t k_words = static_cast<std::size_t>(VoiceWord::k_count);

void writeWords(fs::path const& dir, std::string const& bytes, std::size_t skip = k_words) {
    fs::create_directories(dir);
    for (std::size_t w = 0; w < k_words; ++w) {
        if (w == skip) continue;
        std::ofstream(dir / std::string(voiceWordFile(static_cast<VoiceWord>(w))), std::ios::binary)
            << bytes;
    }
}

// A stand-in root whose fallback pack also holds every word.
fs::path standinRootWithWords(std::string const& name) {
    fs::path const root = standinRoot(name);
    writeWords(root / "sounds" / "voice" / std::string(k_fb), standinWav());
    return root;
}

std::size_t wordEntry(std::size_t w) { return voiceWordClip(static_cast<VoiceWord>(w)); }

TEST(LoadVoiceSamplesTest, WordFilesFillTheirWordEntries) {
    fs::path const dir = freshDir("voice_samples_words");
    writeWords(dir, packWav());
    VoiceSampleBank const bank = loadVoiceSamples(dir);
    for (std::size_t w = 0; w < k_words; ++w) {
        ASSERT_TRUE(bank[wordEntry(w)].has_value()) << w;
        EXPECT_EQ(bank[wordEntry(w)]->samples.size(), k_pack_len) << w;
    }
}

TEST(LoadVoicePackTest, RequestingTheFallbackKeepsItsWordsAndDoesNotCountThemAsFromPack) {
    fs::path const root = standinRootWithWords("voice_pack_words_fb");
    VoicePackLoad const load = loadVoicePack({root.string()}, k_fb, k_fb);
    EXPECT_FALSE(load.words_from_pack);
    for (std::size_t w = 0; w < k_words; ++w) {
        ASSERT_TRUE(load.bank[wordEntry(w)].has_value()) << w;
        EXPECT_EQ(load.bank[wordEntry(w)]->samples.size(), k_standin_len) << w;
    }
}

TEST(LoadVoicePackTest, APackWithEveryWordSuppliesAllOfThem) {
    fs::path const root = standinRootWithWords("voice_pack_words_all");
    writeWords(packDir(root, "mine"), packWav());
    VoicePackLoad const load = loadVoicePack({root.string()}, "mine", k_fb);
    EXPECT_TRUE(load.words_from_pack);
    EXPECT_EQ(load.lines_from_pack, 0U);
    for (std::size_t w = 0; w < k_words; ++w) {
        ASSERT_TRUE(load.bank[wordEntry(w)].has_value()) << w;
        EXPECT_EQ(load.bank[wordEntry(w)]->samples.size(), k_pack_len) << w;
    }
}

TEST(LoadVoicePackTest, APackMissingOneWordEmptiesEveryWordEntry) {
    for (std::size_t skip : {std::size_t{0}, k_words - 1}) {
        fs::path const root = standinRootWithWords("voice_pack_words_missing");
        writeWords(packDir(root, "mine"), packWav(), skip);
        writeLine(packDir(root, "mine"), someLines().front(), packWav());
        VoicePackLoad const load = loadVoicePack({root.string()}, "mine", k_fb);
        EXPECT_FALSE(load.words_from_pack) << skip;
        EXPECT_EQ(load.lines_from_pack, 1U) << skip;
        for (std::size_t w = 0; w < k_words; ++w) {
            EXPECT_FALSE(load.bank[wordEntry(w)].has_value()) << skip << " " << w;
        }
    }
}

TEST(LoadVoicePackTest, APackWithLinesButNoWordsEmptiesEveryWordEntry) {
    fs::path const root = standinRootWithWords("voice_pack_words_none");
    writeLine(packDir(root, "mine"), someLines().front(), packWav());
    VoicePackLoad const load = loadVoicePack({root.string()}, "mine", k_fb);
    EXPECT_FALSE(load.words_from_pack);
    for (std::size_t w = 0; w < k_words; ++w) {
        EXPECT_FALSE(load.bank[wordEntry(w)].has_value()) << w;
    }
}

TEST(LoadVoicePackTest, AnUndecodableWordEmptiesEveryWordEntryAndPrintsOneUndecodableLine) {
    fs::path const root = standinRootWithWords("voice_pack_words_garbage");
    fs::path const pack = packDir(root, "mine");
    writeWords(pack, packWav());
    std::string const bad(voiceWordFile(VoiceWord::k_in_40s));
    std::ofstream(pack / bad, std::ios::binary) << "this is not a wave file at all";
    testing::internal::CaptureStdout();
    VoicePackLoad const load = loadVoicePack({root.string()}, "mine", k_fb);
    std::string const out = testing::internal::GetCapturedStdout();
    EXPECT_FALSE(load.words_from_pack);
    for (std::size_t w = 0; w < k_words; ++w) {
        EXPECT_FALSE(load.bank[wordEntry(w)].has_value()) << w;
    }
    std::string const line = "[sound] voice line 'mine/" + bad + "': undecodable";
    std::size_t const at = out.find(line);
    ASSERT_NE(at, std::string::npos) << out;
    EXPECT_EQ(out.find(line, at + 1), std::string::npos) << out;
    std::size_t count = 0;
    for (std::size_t p = out.find("undecodable"); p != std::string::npos;
         p = out.find("undecodable", p + 1)) {
        ++count;
    }
    EXPECT_EQ(count, 1U) << out;
}

// -- voicePacksOf ----------------------------------------------------

TEST(VoicePacksOfTest, ReturnsTheThreeKeysInBankOrder) {
    GameConfig config;
    config.voice_pack_merc = "m";
    config.voice_pack_core = "c";
    config.voice_pack_deep = "d";
    auto const packs = voicePacksOf(config);
    EXPECT_EQ(packs[render::factionIndex(render::Faction::k_merc)], "m");
    EXPECT_EQ(packs[render::factionIndex(render::Faction::k_core)], "c");
    EXPECT_EQ(packs[render::factionIndex(render::Faction::k_deep)], "d");
}

TEST(VoicePacksOfTest, ADefaultConfigGivesTheStandinPacks) {
    auto const packs = voicePacksOf(GameConfig{});
    for (std::size_t b = 0; b < k_voice_bank_count; ++b) {
        EXPECT_EQ(packs[b], k_standin_voice_packs[b]) << b;
    }
}

TEST(VoicePacksOfTest, HasOneEntryPerBankAndTheFemaleBanksFollowTheirKeys) {
    GameConfig config;
    config.voice_pack_merc = "m";
    config.voice_pack_core = "c";
    config.voice_pack_deep = "d";
    config.voice_pack_merc_female = "mf";
    config.voice_pack_core_female = "cf";
    config.voice_pack_deep_female = "df";
    auto const packs = voicePacksOf(config);
    ASSERT_EQ(packs.size(), 6U);
    EXPECT_EQ(packs[0], "m");
    EXPECT_EQ(packs[1], "c");
    EXPECT_EQ(packs[2], "d");
    EXPECT_EQ(packs[3], "mf");
    EXPECT_EQ(packs[4], "cf");
    EXPECT_EQ(packs[5], "df");
}

TEST(StandinVoicePacksTest, NamesOnePackPerBankInBankOrder) {
    ASSERT_EQ(k_standin_voice_packs.size(), 6U);
    EXPECT_EQ(k_standin_voice_packs[0], "standin_merc");
    EXPECT_EQ(k_standin_voice_packs[1], "standin_core");
    EXPECT_EQ(k_standin_voice_packs[2], "standin_deep");
    EXPECT_EQ(k_standin_voice_packs[3], "standin_merc_female");
    EXPECT_EQ(k_standin_voice_packs[4], "standin_core_female");
    EXPECT_EQ(k_standin_voice_packs[5], "standin_deep_female");
}

// -- loadVoiceBanks --------------------------------------------------

// Each bank's stand-in clips have a length of their own, distinct from k_pack_len and from each
// other, so an entry's source shows in its length.
std::size_t standinLen(std::size_t bank) { return k_pack_len + 1 + bank; }

// A root holding all three stand-in packs, each with a clip for every line with a sample_file.
fs::path standinsRoot(std::string const& name) {
    fs::path const root = freshDir(name);
    for (std::size_t b = 0; b < k_voice_bank_count; ++b) {
        fs::path const dir = packDir(root, std::string(k_standin_voice_packs[b]));
        std::vector<std::int16_t> const clip(standinLen(b), static_cast<std::int16_t>(100 * b + 1));
        for (std::size_t i = 0; i < k_lines; ++i) {
            if (!sampleFile(i).empty()) writeLine(dir, i, monoWav(clip));
        }
    }
    return root;
}

std::array<std::string, k_voice_bank_count> standinRequests() {
    std::array<std::string, k_voice_bank_count> requested;
    for (std::size_t b = 0; b < k_voice_bank_count; ++b) {
        requested[b] = std::string(k_standin_voice_packs[b]);
    }
    return requested;
}

void expectStandinBank(VoiceSampleBank const& bank, std::size_t b) {
    for (std::size_t i = 0; i < k_lines; ++i) {
        if (sampleFile(i).empty()) continue;
        ASSERT_TRUE(bank[i].has_value()) << b << " " << i;
        EXPECT_EQ(bank[i]->samples.size(), standinLen(b)) << b << " " << i;
    }
}

TEST(LoadVoiceBanksTest, EachBankHoldsItsOwnStandinPack) {
    fs::path const root = standinsRoot("voice_banks_standins");
    VoiceBanks const banks = loadVoiceBanks({root.string()}, standinRequests());
    for (std::size_t b = 0; b < k_voice_bank_count; ++b) expectStandinBank(banks[b], b);
}

TEST(LoadVoiceBanksTest, ASubsetPackForOneFactionMixesWithItsStandinAndLeavesTheOthers) {
    fs::path const root = standinsRoot("voice_banks_subset");
    std::vector<std::size_t> const ours = someLines();
    for (std::size_t i : ours) writeLine(packDir(root, "mine"), i, packWav());
    std::size_t const core = render::factionIndex(render::Faction::k_core);
    auto requested = standinRequests();
    requested[core] = "mine";
    VoiceBanks const banks = loadVoiceBanks({root.string()}, requested);
    for (std::size_t i = 0; i < k_lines; ++i) {
        if (sampleFile(i).empty()) continue;
        ASSERT_TRUE(banks[core][i].has_value()) << i;
        bool const from_pack = i == ours.front() || i == ours.back();
        if (from_pack) {
            EXPECT_EQ(banks[core][i]->samples.size(), k_pack_len) << i;
        } else {
            EXPECT_EQ(banks[core][i]->samples.size(), standinLen(core)) << i;
        }
    }
    for (std::size_t b = 0; b < k_voice_bank_count; ++b) {
        if (b != core) expectStandinBank(banks[b], b);
    }
}

TEST(LoadVoiceBanksTest, AnAbsentPackForOneFactionGivesItsStandinAndLeavesTheOthers) {
    fs::path const root = standinsRoot("voice_banks_absent");
    std::size_t const deep = render::factionIndex(render::Faction::k_deep);
    auto requested = standinRequests();
    requested[deep] = "nosuchpack";
    VoiceBanks const banks = loadVoiceBanks({root.string()}, requested);
    for (std::size_t b = 0; b < k_voice_bank_count; ++b) expectStandinBank(banks[b], b);
}

TEST(LoadVoiceBanksTest, AFemaleDeepPackWithOneLineMixesWithItsStandinAndLeavesMaleDeep) {
    fs::path const root = standinsRoot("voice_banks_female_deep");
    std::size_t const line = someLines().front();
    writeLine(packDir(root, "t2_fem1"), line, packWav());
    std::size_t const female_deep = 5;
    auto requested = standinRequests();
    requested[female_deep] = "t2_fem1";
    VoiceBanks const banks = loadVoiceBanks({root.string()}, requested);
    for (std::size_t i = 0; i < k_lines; ++i) {
        if (sampleFile(i).empty()) continue;
        ASSERT_TRUE(banks[female_deep][i].has_value()) << i;
        EXPECT_EQ(banks[female_deep][i]->samples.size(),
                  i == line ? k_pack_len : standinLen(female_deep))
            << i;
    }
    for (std::size_t b = 0; b < female_deep; ++b) expectStandinBank(banks[b], b);
}

TEST(LoadVoiceBanksTest, TheShippedStandinsFillEveryLineAndWordOfEveryBank) {
    std::array<std::string, k_voice_bank_count> requested;
    for (std::size_t b = 0; b < k_voice_bank_count; ++b) {
        requested[b] = std::string(k_standin_voice_packs[b]);
    }
    VoiceBanks const banks = loadVoiceBanks({fs::current_path().string()}, requested);
    for (std::size_t b = 0; b < k_voice_bank_count; ++b) {
        ASSERT_EQ(banks[b].size(), k_voice_clip_count) << b;
        for (std::size_t i = 0; i < k_voice_clip_count; ++i) {
            ASSERT_TRUE(banks[b][i].has_value()) << b << " " << i;
            EXPECT_GT(banks[b][i]->sample_rate, 0) << b << " " << i;
            EXPECT_FALSE(banks[b][i]->samples.empty()) << b << " " << i;
        }
    }
}

TEST(LoadVoiceBanksTest, TheShippedDefaultBanksVoiceMaleAndFemaleDeepDifferently) {
    VoiceBanks const banks =
        loadVoiceBanks({fs::current_path().string()}, voicePacksOf(GameConfig{}));
    for (std::size_t b = 0; b < k_voice_bank_count; ++b) {
        for (std::size_t i = 0; i < k_lines; ++i) {
            if (sampleFile(i).empty()) continue;
            EXPECT_TRUE(banks[b][i].has_value()) << b << " " << i;
        }
    }
    ASSERT_TRUE(banks[2][k_shazbot].has_value());
    ASSERT_TRUE(banks[5][k_shazbot].has_value());
    EXPECT_NE(banks[2][k_shazbot]->samples, banks[5][k_shazbot]->samples);
}

}  // namespace
}  // namespace unbound::app
