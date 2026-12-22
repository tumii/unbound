/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/spectator_row.hpp"
#include "src/unbound/render/view_state.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/flag.hpp"

namespace unbound::shell {

/// \brief The most timers one side keeps per team, and the most rows a box without a team shows.
inline constexpr std::size_t k_voice_timer_rows = 2;
/// \brief How long before its zero a row turns bright, ns.
inline constexpr std::int64_t k_voice_timer_bright_ns = 5'000'000'000;
/// \brief How long before and after its zero a row blinks, ns.
inline constexpr std::int64_t k_voice_timer_blink_ns = 3'000'000'000;
/// \brief One blink half (on or dim), ns.
inline constexpr std::int64_t k_voice_timer_blink_half_ns = 250'000'000;
/// \brief How long a row fades after its blink ends, ns.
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
    std::uint8_t team = 0;      ///< the speaker's team when the timer was admitted (team_of)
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
///   time_step >= 1 (duration time_step * k_voice_time_step_s s). The admitted timer's `team` is
///   `team_of(from_agent)`, called once per admitted timer; an empty `team_of` gives 0. Admitting
///   into that side's list at s = received_at_ns: (1) every timer with
///   end_ns + k_voice_timer_blink_ns + k_voice_timer_fade_ns <= s leaves; (2) the timer of the same
///   speaker (from_agent) leaves, whatever its team; (3) if k_voice_timer_rows timers of the new
///   timer's team remain on that side, the one of them with the smallest start_ns leaves (the
///   earlier admitted on a tie); timers of other teams are not counted and never evicted here;
///   (4) the new timer is appended. Every other tag only advances last_ns / at_last. Folding the
///   same ring again changes nothing.
void foldVoiceTimers(VoiceTimerState* state, std::vector<ChatLineTag> const& chat,
                     std::function<std::uint8_t(std::uint64_t)> const& team_of = {});

/// \brief The team a voice timer of `speaker` counts for: the `team_id` of the first entry of
///   `stats` whose agent_id is `speaker` (present or not); else the `spawn.team_id` of the first
///   entry of `agents` with that agent id; else 0. Pure.
/// \detail The spectator player list's rule (ui::buildSpectatorRows), so a timer sits under the
///   list that shows its speaker.
[[nodiscard]] std::uint8_t voiceSpeakerTeam(std::span<PlayerScore const> stats,
                                            std::span<PlayerState const> agents,
                                            std::uint64_t speaker);

/// \brief The status mark of a timer's speaker.
struct VoiceTimerMark {
    render::SpectatorStatus status = render::SpectatorStatus::k_none;
    std::uint8_t flag_team = 0;  ///< meaningful only for k_flag
    bool operator==(VoiceTimerMark const&) const = default;
};

/// \brief The mark of `speaker`: {k_dead, 0} when !has_body; else {k_flag, spawn.team_id of the
///   first flag of `flags` whose live.phase is k_carried and live.holder == speaker}; else
///   {k_none, 0}. A flag in any other phase never marks, whatever its holder field. Pure.
/// \detail has_body: whether the client's world holds a body with that agent id (the
///   spectator rows' "dead" rule).
[[nodiscard]] VoiceTimerMark voiceTimerMark(bool has_body, std::span<FlagState const> flags,
                                            std::uint64_t speaker);

/// \brief The rows of `side` at `now_ns`, soonest end first (admission order on a tie). Pure.
/// \detail With `team` set, only timers whose `team` equals it give rows. With `team` nullopt, the
///   timers of every team give rows and the result is cut to its first k_voice_timer_rows rows;
///   name_of and mark_of are not called for a row cut off.
///   One row per timer with now_ns < end_ns + k_voice_timer_blink_ns +
///   k_voice_timer_fade_ns: speaker; speaker_name = name_of(speaker); what = "<voiceDirectionWord
///   (direction2)> to <voiceDirectionWord(direction)>" for k_grab_route ("back to front"), "exit
///   <voiceDirectionWord(direction)>" for k_grab_exit, "grab" for k_grab_time, "incoming" for
///   k_capper_incoming; remaining_ns = end_ns - now_ns; bright = remaining_ns <=
///   k_voice_timer_bright_ns; blink_off = for end_ns - k_voice_timer_blink_ns <= now_ns <
///   end_ns + k_voice_timer_blink_ns, ((now_ns - (end_ns - k_voice_timer_blink_ns)) /
///   k_voice_timer_blink_half_ns) is odd (integer division), else false; alpha = 1 while now_ns <
///   end_ns + k_voice_timer_blink_ns, else 1 - (now_ns - end_ns - k_voice_timer_blink_ns) /
///   k_voice_timer_fade_ns (in (0, 1]). k_offense rows: mark and flag_team from mark_of(speaker),
///   called once per row; k_defense rows: k_none and 0, mark_of not called. Timers past their
///   fade give no row (the state keeps them until the next admission removes them).
/// \pre now_ns and the timers' stamps are on the same clock (the session's nowNs epoch).
[[nodiscard]] std::vector<HudVoiceTimer> voiceTimerRows(
    VoiceTimerState const& state, VoiceTimerSide side, std::int64_t now_ns,
    std::function<std::string(std::uint64_t)> const& name_of,
    std::function<VoiceTimerMark(std::uint64_t)> const& mark_of,
    std::optional<std::uint8_t> team = std::nullopt);

}  // namespace unbound::shell
