/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/voice_samples.hpp"

#include <array>
#include <cstddef>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "src/unbound/audio/sample_bank.hpp"
#include "src/unbound/platform/paths.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/game/voice_words.hpp"

namespace unbound::app {

static_assert(render::k_faction_count * k_gender_count == k_voice_bank_count);
static_assert(k_standin_voice_packs[render::factionIndex(render::Faction::k_merc)] ==
              "standin_merc");
static_assert(k_standin_voice_packs[render::factionIndex(render::Faction::k_core)] ==
              "standin_core");
static_assert(k_standin_voice_packs[render::factionIndex(render::Faction::k_deep)] ==
              "standin_deep");

namespace {

/// \brief The longest voice pack name voicePackNameValid accepts.
constexpr std::size_t k_max_voice_pack_name = 32;

/// \brief One WAV file read whole: whether it could be opened, and its decoded clip.
struct ClipFileRead {
    bool found = false;           ///< the file exists and opened for reading
    std::optional<PcmClip> clip;  ///< decodeWav of its bytes; empty when not found or undecodable
};

/// \brief Reads `path` whole and decodeWav's it.
/// \detail A file that cannot be opened gives found false and no clip; one that opens but does not
///   decode gives found true and no clip. Prints nothing.
ClipFileRead readClipFile(std::filesystem::path const& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    std::vector<char> const raw{std::istreambuf_iterator<char>(in),
                                std::istreambuf_iterator<char>()};
    std::vector<std::byte> bytes(raw.size());
    for (std::size_t b = 0; b < raw.size(); ++b) bytes[b] = static_cast<std::byte>(raw[b]);
    return {true, decodeWav(bytes)};
}

/// \brief The number of line entries (indices below VoiceLineId::k_count) of `bank` that hold a
///   clip; word entries are not counted.
std::size_t filledLineEntries(VoiceSampleBank const& bank) {
    std::size_t filled = 0;
    for (std::size_t i = 0; i < static_cast<std::size_t>(VoiceLineId::k_count); ++i) {
        if (bank[i].has_value()) ++filled;
    }
    return filled;
}

/// \brief Replaces every word entry of `bank` with `dir`'s word files when all of them exist
///   and decode; otherwise empties every word entry.
/// \detail Each word file that exists but does not decode prints "[sound] voice line
///   '<name>/<file>': undecodable". Returns whether the words were taken from `dir`.
bool takeWordsAllOrNone(VoiceSampleBank& bank, std::filesystem::path const& dir,
                        std::string const& name) {
    std::array<std::optional<PcmClip>, static_cast<std::size_t>(VoiceWord::k_count)> words;
    bool complete = true;
    for (std::size_t w = 0; w < words.size(); ++w) {
        std::string const file{voiceWordFile(static_cast<VoiceWord>(w))};
        ClipFileRead read = readClipFile(dir / file);
        if (read.found && !read.clip.has_value()) {
            std::printf("[sound] voice line '%s/%s': undecodable\n", name.c_str(), file.c_str());
        }
        if (!read.clip.has_value()) complete = false;
        words[w] = std::move(read.clip);
    }
    for (std::size_t w = 0; w < words.size(); ++w) {
        bank[voiceWordClip(static_cast<VoiceWord>(w))] =
            complete ? std::move(words[w]) : std::nullopt;
    }
    return complete;
}

}  // namespace

VoiceSampleBank loadVoiceSamples(std::filesystem::path const& pack_dir) {
    VoiceSampleBank bank;
    for (std::size_t i = 0; i < bank.size(); ++i) {
        std::string const file{voiceClipFile(i)};
        if (file.empty()) continue;
        ClipFileRead read = readClipFile(pack_dir / file);
        if (!read.found) {
            std::printf("[sound] voice line '%s': missing\n", file.c_str());
            continue;
        }
        bank[i] = std::move(read.clip);
        if (!bank[i].has_value())
            std::printf("[sound] voice line '%s': undecodable\n", file.c_str());
    }
    return bank;
}

bool voicePackNameValid(std::string_view pack) {
    if (pack.empty() || pack.size() > k_max_voice_pack_name) return false;
    for (char const c : pack) {
        bool const allowed =
            (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!allowed) return false;
    }
    return true;
}

VoicePackLoad loadVoicePack(std::vector<std::string> const& roots, std::string_view requested,
                            std::string_view fallback) {
    std::string const standin{fallback};
    VoicePackLoad load;
    load.bank = loadVoiceSamples(platform::resolveUnder(roots, "sounds/voice/" + standin));
    load.pack = standin;
    std::string const name{requested};
    if (requested == fallback) {
        load.lines_from_pack = filledLineEntries(load.bank);
        return load;
    }
    if (!voicePackNameValid(requested)) {
        std::printf("[sound] voice pack '%s': invalid name, using '%s'\n", name.c_str(),
                    standin.c_str());
        return load;
    }
    std::filesystem::path const dir = platform::resolveUnder(roots, "sounds/voice/" + name);
    std::error_code error;
    if (!std::filesystem::is_directory(dir, error)) {
        std::printf("[sound] voice pack '%s': not found, using '%s'\n", name.c_str(),
                    standin.c_str());
        return load;
    }
    load.pack = name;
    for (std::size_t i = 0; i < static_cast<std::size_t>(VoiceLineId::k_count); ++i) {
        std::string const file{voiceLineDescription(static_cast<VoiceLineId>(i)).sample_file};
        if (file.empty()) continue;
        ClipFileRead read = readClipFile(dir / file);
        if (!read.found) continue;
        if (!read.clip.has_value()) {
            std::printf("[sound] voice line '%s/%s': undecodable\n", name.c_str(), file.c_str());
            continue;
        }
        load.bank[i] = std::move(read.clip);
        ++load.lines_from_pack;
    }
    load.words_from_pack = takeWordsAllOrNone(load.bank, dir, name);
    std::printf("[sound] voice pack '%s': %zu of %zu lines, the rest from '%s'\n", name.c_str(),
                load.lines_from_pack, static_cast<std::size_t>(VoiceLineId::k_count),
                standin.c_str());
    return load;
}

std::array<std::string, k_voice_bank_count> voicePacksOf(GameConfig const& config) {
    std::array<std::string, k_voice_bank_count> packs;
    packs[render::factionIndex(render::Faction::k_merc)] = config.voice_pack_merc;
    packs[render::factionIndex(render::Faction::k_core)] = config.voice_pack_core;
    packs[render::factionIndex(render::Faction::k_deep)] = config.voice_pack_deep;
    packs[render::k_faction_count + render::factionIndex(render::Faction::k_merc)] =
        config.voice_pack_merc_female;
    packs[render::k_faction_count + render::factionIndex(render::Faction::k_core)] =
        config.voice_pack_core_female;
    packs[render::k_faction_count + render::factionIndex(render::Faction::k_deep)] =
        config.voice_pack_deep_female;
    return packs;
}

VoiceBanks loadVoiceBanks(std::vector<std::string> const& roots,
                          std::array<std::string, k_voice_bank_count> const& requested) {
    VoiceBanks banks;
    for (std::size_t b = 0; b < k_voice_bank_count; ++b) {
        banks[b] = loadVoicePack(roots, requested[b], k_standin_voice_packs[b]).bank;
    }
    return banks;
}

}  // namespace unbound::app
