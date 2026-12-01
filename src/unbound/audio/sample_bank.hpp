/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/audio/sound_types.hpp"

namespace unbound {

/// \brief Decodes a RIFF/WAVE file of 16-bit integer PCM, one channel.
/// \detail Reads the 12-byte header ("RIFF", a 4-byte size, "WAVE"), then chunks in order (a
///   4-byte id, a 4-byte little-endian payload size, the payload, one pad byte after an odd
///   size), skipping every chunk except "fmt " and "data". The "fmt " chunk must precede "data"
///   and declare format tag 1 (PCM), 1 channel, a sample rate > 0 and 16 bits per sample. The
///   samples are the data chunk's little-endian int16 values divided by 32768. nullopt for: a
///   missing or wrong header; no "fmt " or no "data" chunk; "data" before "fmt "; another format
///   tag, channel count or bit depth; sample rate 0 or above INT_MAX; a chunk whose declared size
///   runs past the end of `bytes`; an odd data size. An empty data chunk gives a clip with no
///   samples. Reading stops at the first "data" chunk. A "fmt " payload shorter than 16 bytes
///   counts as a wrong format. Pure.
[[nodiscard]] std::optional<PcmClip> decodeWav(std::span<std::byte const> bytes);

/// \brief `samples` at `from_rate` Hz resampled to `to_rate` Hz by linear interpolation.
/// \pre from_rate > 0; to_rate > 0.
/// \detail from_rate == to_rate returns `samples` unchanged. Otherwise the result has
///   round(n * to_rate / from_rate) samples, at least 1 when n > 0; out[i] interpolates linearly
///   at source position i * from_rate / to_rate, clamped to the last sample. Empty in, empty out.
///   A constant signal stays constant; out[0] == samples[0]. Pure.
[[nodiscard]] std::vector<float> resampleLinear(std::span<float const> samples, int from_rate,
                                                int to_rate);

}  // namespace unbound
