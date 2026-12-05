/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <filesystem>
#include <string_view>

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

}  // namespace unbound::app
