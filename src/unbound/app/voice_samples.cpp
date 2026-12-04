/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/voice_samples.hpp"

#include <cstddef>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/audio/sample_bank.hpp"
#include "unbound/game/voice_line.hpp"

namespace unbound::app {

VoiceSampleBank loadVoiceSamples(std::filesystem::path const& sounds_dir) {
    VoiceSampleBank bank;
    for (std::size_t i = 0; i < bank.size(); ++i) {
        std::string const file{voiceLineDescription(static_cast<VoiceLineId>(i)).sample_file};
        if (file.empty()) continue;
        std::ifstream in(sounds_dir / file, std::ios::binary);
        if (!in) {
            std::printf("[sound] voice line '%s': missing\n", file.c_str());
            continue;
        }
        std::vector<char> const raw{std::istreambuf_iterator<char>(in),
                                    std::istreambuf_iterator<char>()};
        std::vector<std::byte> bytes(raw.size());
        for (std::size_t b = 0; b < raw.size(); ++b) bytes[b] = static_cast<std::byte>(raw[b]);
        bank[i] = decodeWav(bytes);
        if (!bank[i].has_value())
            std::printf("[sound] voice line '%s': undecodable\n", file.c_str());
    }
    return bank;
}

}  // namespace unbound::app
