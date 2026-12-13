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

/// \brief `samples` at `from_rate` Hz resampled to `to_rate` Hz by a band-limited
///   (Kaiser-windowed sinc) kernel whose cutoff is 0.45 of the lower of the two rates.
/// \pre from_rate > 0; to_rate > 0.
/// \detail from_rate == to_rate returns `samples` unchanged. Empty in, empty out. Otherwise the
///   result has round(n * to_rate / from_rate) samples, at least 1 when n > 0.
///   out[i] is the normalised weighted sum of the input around source position
///   x = i * from_rate / to_rate: s = max(1, from_rate / to_rate); every input index j with
///   |x - j| < 32 * s is a tap; a j outside [0, n) reads the nearest end sample; tap weight
///   g(|x - j| / s) with g(t) = sinc(0.9 * t) * I0(8 * sqrt(1 - (t / 32)^2)) / I0(8) for t < 32;
///   the weights of one output sum to 1. g is tabulated once per call and interpolated.
///   Consequences the caller may rely on: a constant signal stays that constant (within 1e-6) at
///   every output sample, the ends included; a sine of frequency f <= 0.4 * min(from_rate,
///   to_rate) keeps its frequency and, more than 64 * s input samples from either end, its
///   amplitude within 0.1 %; when upsampling, the output holds less than -80 dB (relative to
///   such a sine) of energy above from_rate / 2; when downsampling, a sine of frequency f with
///   0.55 * to_rate <= f < from_rate / 2 comes out at least 60 dB below its input level. Pure.
[[nodiscard]] std::vector<float> resampleBandLimited(std::span<float const> samples, int from_rate,
                                                     int to_rate);

}  // namespace unbound
