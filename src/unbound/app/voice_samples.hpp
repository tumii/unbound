/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/audio/sound_types.hpp"

namespace unbound::app {

/// \brief The voice pack the game ships and falls back to: the directory sounds/voice/standin.
inline constexpr std::string_view k_default_voice_pack = "standin";

/// \brief Every voice line's sample: `pack_dir` / voiceLineDescription(line).sample_file read
///   whole and decodeWav'd. A missing or undecodable file leaves that entry empty and prints one
///   line "[sound] voice line '<sample_file>': missing" or "...: undecodable". A line whose
///   sample_file is empty is left without a clip and prints nothing.
/// \detail `pack_dir` is one voice pack directory (`sounds/voice/<pack>/`), whose files are named
///   by sample_file directly. A `pack_dir` that does not exist leaves every entry empty and prints
///   one "missing" line per line with a sample_file.
[[nodiscard]] VoiceSampleBank loadVoiceSamples(std::filesystem::path const& pack_dir);

/// \brief What loadVoicePack loaded.
struct VoicePackLoad {
    VoiceSampleBank bank;             ///< per line: the pack's clip, else standin's, else empty
    std::string pack;                 ///< the pack used: the requested name, or "standin"
    std::size_t lines_from_pack = 0;  ///< entries filled from `pack`'s own directory
};

/// \brief Whether `pack` can name a voice pack directory: 1 to 32 characters, each a lowercase
///   ASCII letter, a digit, '_' or '-'.
/// \detail "standin", "t2_male1", "my-pack" are valid; "", "T2", "a/b", "..", "a b" and a
///   33-character name are not, nor is any name holding a backslash, a '.' or a non-ASCII byte.
///   Pure.
[[nodiscard]] bool voicePackNameValid(std::string_view pack);

/// \brief Every voice line's sample from the voice pack `requested`, each line it lacks from
///   k_default_voice_pack, resolved under `roots` (as platform::resolveUnder does).
/// \detail Fallback: loadVoiceSamples(resolveUnder(roots, "sounds/voice/standin")), which keeps
///   printing its own "missing" and "undecodable" lines.
///   - requested == k_default_voice_pack: that bank; pack "standin"; lines_from_pack = its
///     filled entries; nothing else is printed.
///   - !voicePackNameValid(requested), or resolveUnder(roots, "sounds/voice/<requested>") is not
///     an existing directory (absent under every root, or a regular file): the fallback bank;
///     pack "standin"; lines_from_pack 0; one line "[sound] voice pack '<requested>': invalid
///     name, using 'standin'" or "[sound] voice pack '<requested>': not found, using 'standin'".
///   - else pack == requested; for each line with a sample_file, the pack directory's
///     sample_file, if it exists and decodeWav accepts it, replaces the fallback entry and counts
///     in lines_from_pack. If it exists but does not decode, the fallback stays and one line
///     "[sound] voice line '<requested>/<sample_file>': undecodable" is printed. If it is missing,
///     the fallback stays and nothing is printed. Then one line "[sound] voice pack
///     '<requested>': <n> of <VoiceLineId::k_count> lines, the rest from 'standin'".
///   A line missing from both the pack and standin keeps an empty entry. The first root holding
///   the pack directory wins, even when a later root also has one. Reads files only; prints to
///   stdout.
[[nodiscard]] VoicePackLoad loadVoicePack(std::vector<std::string> const& roots,
                                          std::string_view requested);

}  // namespace unbound::app
