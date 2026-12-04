/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <filesystem>

#include "src/unbound/audio/sound_types.hpp"

namespace unbound::app {

/// \brief Every voice line's sample: `sounds_dir` / voiceLineDescription(line).sample_file read
///   whole and decodeWav'd. A missing or undecodable file leaves that entry empty and prints one
///   line "[sound] voice line '<sample_file>': missing" or "...: undecodable". A line whose
///   sample_file is empty is left without a clip and prints nothing.
[[nodiscard]] VoiceSampleBank loadVoiceSamples(std::filesystem::path const& sounds_dir);

}  // namespace unbound::app
