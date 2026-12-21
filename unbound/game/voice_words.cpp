/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/voice_words.hpp"

namespace unbound {
inline namespace game {

namespace {

/// \brief Every word's file, by VoiceWord.
constexpr std::array<std::string_view, static_cast<std::size_t>(VoiceWord::k_count)> k_word_files{
    "word_front.wav",  "word_back.wav",   "word_left.wav",   "word_right.wav",  "word_west.wav",
    "word_east.wav",   "word_to.wav",     "word_exit.wav",   "word_in_5s.wav",  "word_in_10s.wav",
    "word_in_15s.wav", "word_in_20s.wav", "word_in_25s.wav", "word_in_30s.wav", "word_in_35s.wav",
    "word_in_40s.wav", "word_in_45s.wav",
};

/// \brief Appends `clip` to `sequence`.
/// \pre sequence.size < sequence.clips.size().
void append(VoiceClipSequence& sequence, std::size_t clip) {
    sequence.clips[sequence.size] = clip;
    ++sequence.size;
}

/// \brief Appends the word of `direction` when it is in [k_front, k_east]; else nothing.
void appendDirection(VoiceClipSequence& sequence, VoiceDirection direction) {
    if (direction == VoiceDirection::k_none || direction >= VoiceDirection::k_count) return;
    append(sequence,
           voiceWordClip(static_cast<VoiceWord>(static_cast<std::uint8_t>(direction) - 1U)));
}

/// \brief Appends the in_s word of `time_step` when it is in [1, k_voice_time_steps]; else
///   nothing.
void appendTime(VoiceClipSequence& sequence, std::uint8_t time_step) {
    if (time_step < 1 || time_step > k_voice_time_steps) return;
    append(sequence, voiceWordClip(static_cast<VoiceWord>(
                         static_cast<std::uint8_t>(VoiceWord::k_in_5s) + time_step - 1U)));
}

}  // namespace

std::string_view voiceWordFile(VoiceWord word) {
    return k_word_files[static_cast<std::size_t>(word)];
}

std::string_view voiceClipFile(std::size_t clip) {
    constexpr auto k_line_count = static_cast<std::size_t>(VoiceLineId::k_count);
    if (clip < k_line_count)
        return voiceLineDescription(static_cast<VoiceLineId>(clip)).sample_file;
    return voiceWordFile(static_cast<VoiceWord>(clip - k_line_count));
}

VoiceClipSequence voiceCallClips(VoiceCall const& call) {
    VoiceClipSequence sequence;
    append(sequence, voiceLineClip(call.line));
    switch (call.line) {
        case VoiceLineId::k_grab_time:
            appendTime(sequence, call.time_step);
            break;
        case VoiceLineId::k_grab_exit:
            append(sequence, voiceWordClip(VoiceWord::k_exit));
            appendDirection(sequence, call.direction);
            appendTime(sequence, call.time_step);
            break;
        case VoiceLineId::k_grab_route:
            appendDirection(sequence, call.direction2);
            append(sequence, voiceWordClip(VoiceWord::k_to));
            appendDirection(sequence, call.direction);
            appendTime(sequence, call.time_step);
            break;
        default:
            break;
    }
    return sequence;
}

}  // namespace game
}  // namespace unbound
