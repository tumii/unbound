/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/view_state.hpp"
#include "unbound/game/voice_line.hpp"

namespace unbound::shell {

/// \brief The most rows one voice-timer box holds at once.
inline constexpr std::size_t k_voice_timer_rows = 2;
/// \brief How long a row fades after its time has run out, ns.
inline constexpr std::int64_t k_voice_timer_fade_ns = 1'000'000'000;

/// \brief Which box a timed line counts down in.
enum class VoiceTimerSide : std::uint8_t { k_offense, k_defense };

/// \brief The box of `line`: k_offense for k_grab_route, k_grab_exit and k_grab_time,
///   k_defense for k_capper_incoming, nullopt for every other line. Pure.
[[nodiscard]] std::optional<VoiceTimerSide> voiceTimerSide(VoiceLineId line);

/// \brief One running or fading timer.
struct VoiceTimer {
    std::uint64_t speaker = 0;
    VoiceCall call;
    std::int64_t start_ns = 0;  ///< the line's received_at_ns
    std::int64_t end_ns = 0;    ///< start_ns + call.time_step * k_voice_time_step_s s
    bool operator==(VoiceTimer const&) const = default;
};

/// \brief Both boxes' timers and how far the chat ring has been folded.
struct VoiceTimerState {
    std::vector<VoiceTimer> offense;  ///< admission order
    std::vector<VoiceTimer> defense;  ///< admission order
    std::int64_t last_ns = 0;         ///< the newest received_at_ns folded
    std::size_t at_last = 0;          ///< how many folded tags carry exactly last_ns
    bool operator==(VoiceTimerState const&) const = default;
};

/// \brief Folds the tags of `chat` not yet folded into `state`, in ring order. Pure on `state`.
/// \pre `state` is non-null; `chat` is in publish order (received_at_ns non-decreasing).
/// \detail Not yet folded: the tags after the first `state->at_last` tags stamped `last_ns` and
///   every tag stamped later than `last_ns`. When `chat`'s last tag is stamped earlier than
///   `last_ns`, `state` is reset to `VoiceTimerState{}` first (a ring older than the last folded
///   tag); an empty `chat` changes nothing. A folded tag admits an offense timer exactly when it
///   has `voice_call` and voiceGrabCallSeconds(*voice_call) is set (duration that many seconds),
///   a defense timer exactly when voice_call is a well-formed k_capper_incoming with
///   time_step >= 1 (duration time_step * k_voice_time_step_s s). Admitting into that side's list
///   at s = received_at_ns: (1) every timer with end_ns <= s leaves; (2) the timer of the same
///   speaker (from_agent) leaves; (3) if k_voice_timer_rows timers remain, the one with the
///   smallest start_ns leaves (the earlier admitted on a tie); (4) the new timer is appended. Every
///   other tag only advances last_ns / at_last. Folding the same ring again changes nothing.
void foldVoiceTimers(VoiceTimerState* state, std::vector<ChatLineTag> const& chat);

/// \brief The rows of `side` at `now_ns`, soonest end first (admission order on a tie). Pure.
/// \detail One row per timer with now_ns < end_ns + k_voice_timer_fade_ns: speaker; speaker_name
///   = name_of(speaker); what = "<voiceDirectionWord(direction2)> to <voiceDirectionWord
///   (direction)>" for k_grab_route ("back to front"), "exit <voiceDirectionWord(direction)>" for
///   k_grab_exit, "grab" for k_grab_time, "incoming" for k_capper_incoming; remaining_ns = end_ns -
///   now_ns; alpha 1 when remaining_ns > 0, else 1 - (now_ns - end_ns) / k_voice_timer_fade_ns (in
///   (0, 1]). Timers past their fade give no row (the state keeps them until the next admission
///   removes them).
/// \pre now_ns and the timers' stamps are on the same clock (the session's nowNs epoch).
[[nodiscard]] std::vector<HudVoiceTimer> voiceTimerRows(
    VoiceTimerState const& state, VoiceTimerSide side, std::int64_t now_ns,
    std::function<std::string(std::uint64_t)> const& name_of);

}  // namespace unbound::shell
