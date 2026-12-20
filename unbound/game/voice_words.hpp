/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "unbound/game/voice_line.hpp"

namespace unbound {
inline namespace game {

/// \brief A word clip a composed voice call appends after its line's own clip.
enum class VoiceWord : std::uint8_t {
    k_front,
    k_back,
    k_left,
    k_right,
    k_west,
    k_east,
    k_to,
    k_exit,
    k_in_5s,
    k_in_10s,
    k_in_15s,
    k_in_20s,
    k_in_25s,
    k_in_30s,
    k_in_35s,
    k_in_40s,
    k_in_45s,
    k_count,
};

/// \brief How many clips a voice bank holds: every line, then every word.
inline constexpr std::size_t k_voice_clip_count =
    static_cast<std::size_t>(VoiceLineId::k_count) + static_cast<std::size_t>(VoiceWord::k_count);

/// \brief A bank index of a line's own clip: `size_t(line)`.
/// \pre line < VoiceLineId::k_count.
[[nodiscard]] constexpr std::size_t voiceLineClip(VoiceLineId line) {
    return static_cast<std::size_t>(line);
}

/// \brief A bank index of a word's clip: `VoiceLineId::k_count + size_t(word)`.
/// \pre word < VoiceWord::k_count.
[[nodiscard]] constexpr std::size_t voiceWordClip(VoiceWord word) {
    return static_cast<std::size_t>(VoiceLineId::k_count) + static_cast<std::size_t>(word);
}

/// \brief The file of `word` inside a voice pack directory: "word_" + the enumerator name
///   without `k_` + ".wav" (e.g. "word_front.wav", "word_in_40s.wav").
/// \pre word < VoiceWord::k_count.
[[nodiscard]] std::string_view voiceWordFile(VoiceWord word);

/// \brief The file of bank index `clip`: the line's `sample_file` below VoiceLineId::k_count,
///   else voiceWordFile of the word.
/// \pre clip < k_voice_clip_count.
[[nodiscard]] std::string_view voiceClipFile(std::size_t clip);

/// \brief The bank indices a call plays, in order (at most 5); entries at and past `size` are 0.
struct VoiceClipSequence {
    std::array<std::size_t, 5> clips{};
    std::size_t size = 0;
    bool operator==(VoiceClipSequence const&) const = default;
};

/// \brief The clips `call` plays: its line's clip, then for the capper grab lines the words of
///   its arguments.
/// \detail k_grab_time: line, in_s. k_grab_exit: line, exit, d1, in_s. k_grab_route: line, d2,
///   to, d1, in_s. Every other line: line alone, whatever its arguments. d1 = call.direction,
///   d2 = call.direction2, in_s = k_in_5s + (time_step - 1). A direction word is appended only
///   for a direction in [k_front, k_east] (k_none or >= k_count: left out); in_s only for
///   time_step in [1, k_voice_time_steps] (0 or larger: left out). `k_exit` and `k_to` are
///   appended whenever their line is, independent of the arguments. Examples:
///   {k_grab_time, step 8} -> [grab_time, in_40s]; {k_grab_route, front, back, 4} ->
///   [grab_route, back, to, front, in_20s]; {k_grab_exit, west, -, 0} -> [grab_exit, exit,
///   west]; {k_grab_time, step 0} -> [grab_time]; {k_attack_via, west} -> [attack_via]. Pure.
///   Audience and placement do not matter.
/// \pre call.line < VoiceLineId::k_count.
[[nodiscard]] VoiceClipSequence voiceCallClips(VoiceCall const& call);

}  // namespace game
}  // namespace unbound
