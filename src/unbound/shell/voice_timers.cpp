/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/voice_timers.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>

#include "unbound/game/voice_rules.hpp"

namespace unbound::shell {

namespace {

/// \brief Nanoseconds per second.
constexpr std::int64_t k_ns_per_s = 1'000'000'000;

/// \brief Admits `timer` into `list` by the four rules of foldVoiceTimers.
void admitTimer(std::vector<VoiceTimer>* list, VoiceTimer const& timer) {
    std::erase_if(*list, [&](VoiceTimer const& t) {
        return t.end_ns + k_voice_timer_blink_ns + k_voice_timer_fade_ns <= timer.start_ns ||
               t.speaker == timer.speaker;
    });
    if (list->size() >= k_voice_timer_rows) {
        auto const oldest = std::ranges::min_element(
            *list,
            [](VoiceTimer const& a, VoiceTimer const& b) { return a.start_ns < b.start_ns; });
        list->erase(oldest);
    }
    list->push_back(timer);
}

/// \brief Folds one tag: admits its timer when it carries a timed, well-formed voice call.
void foldTag(VoiceTimerState* state, ChatLineTag const& tag) {
    if (!tag.voice_call) return;
    VoiceCall const& call = *tag.voice_call;
    std::optional<std::int64_t> const grab_s = voiceGrabCallSeconds(call);
    std::optional<VoiceTimerSide> side;
    std::int64_t duration_ns = 0;
    if (grab_s) {
        side = voiceTimerSide(call.line);
        duration_ns = *grab_s * k_ns_per_s;
    } else if (voiceCallWellFormed(call) && call.line == VoiceLineId::k_capper_incoming &&
               call.time_step >= 1) {
        side = voiceTimerSide(call.line);
        duration_ns = static_cast<std::int64_t>(call.time_step) * k_voice_time_step_s * k_ns_per_s;
    }
    if (!side) return;
    VoiceTimer const timer{tag.from_agent, call, tag.received_at_ns,
                           tag.received_at_ns + duration_ns};
    admitTimer(*side == VoiceTimerSide::k_offense ? &state->offense : &state->defense, timer);
}

/// \brief The row label of `call` as voiceTimerRows documents it.
std::string timerWhat(VoiceCall const& call) {
    switch (call.line) {
        case VoiceLineId::k_grab_route:
            return std::string(voiceDirectionWord(call.direction2)) + " to " +
                   std::string(voiceDirectionWord(call.direction));
        case VoiceLineId::k_grab_exit:
            return "exit " + std::string(voiceDirectionWord(call.direction));
        case VoiceLineId::k_grab_time:
            return "grab";
        default:
            return "incoming";
    }
}

}  // namespace

std::optional<VoiceTimerSide> voiceTimerSide(VoiceLineId line) {
    switch (line) {
        case VoiceLineId::k_grab_route:
        case VoiceLineId::k_grab_exit:
        case VoiceLineId::k_grab_time:
            return VoiceTimerSide::k_offense;
        case VoiceLineId::k_capper_incoming:
            return VoiceTimerSide::k_defense;
        default:
            return std::nullopt;
    }
}

void foldVoiceTimers(VoiceTimerState* state, std::vector<ChatLineTag> const& chat) {
    if (chat.empty()) return;
    if (chat.back().received_at_ns < state->last_ns) *state = VoiceTimerState{};
    std::size_t seen_at_last = 0;
    for (ChatLineTag const& tag : chat) {
        if (tag.received_at_ns < state->last_ns) continue;
        if (tag.received_at_ns == state->last_ns && seen_at_last < state->at_last) {
            ++seen_at_last;
            continue;
        }
        if (tag.received_at_ns > state->last_ns) {
            state->last_ns = tag.received_at_ns;
            state->at_last = 0;
            seen_at_last = 0;
        }
        ++state->at_last;
        ++seen_at_last;
        foldTag(state, tag);
    }
}

VoiceTimerMark voiceTimerMark(bool has_body, std::span<FlagState const> flags,
                              std::uint64_t speaker) {
    if (!has_body) return {render::SpectatorStatus::k_dead, 0};
    for (FlagState const& flag : flags) {
        if (flag.live.phase == FlagPhase::k_carried && flag.live.holder == speaker) {
            return {render::SpectatorStatus::k_flag, flag.spawn.team_id};
        }
    }
    return {};
}

std::vector<HudVoiceTimer> voiceTimerRows(
    VoiceTimerState const& state, VoiceTimerSide side, std::int64_t now_ns,
    std::function<std::string(std::uint64_t)> const& name_of,
    std::function<VoiceTimerMark(std::uint64_t)> const& mark_of) {
    std::vector<VoiceTimer> timers =
        side == VoiceTimerSide::k_offense ? state.offense : state.defense;
    std::ranges::stable_sort(timers, {}, &VoiceTimer::end_ns);
    std::vector<HudVoiceTimer> rows;
    for (VoiceTimer const& timer : timers) {
        std::int64_t const blink_end_ns = timer.end_ns + k_voice_timer_blink_ns;
        if (now_ns >= blink_end_ns + k_voice_timer_fade_ns) continue;
        std::int64_t const remaining_ns = timer.end_ns - now_ns;
        std::int64_t const blink_start_ns = timer.end_ns - k_voice_timer_blink_ns;
        bool const blink_off = now_ns >= blink_start_ns && now_ns < blink_end_ns &&
                               ((now_ns - blink_start_ns) / k_voice_timer_blink_half_ns) % 2 == 1;
        float const alpha =
            now_ns < blink_end_ns
                ? 1.0f
                : static_cast<float>(1.0 - static_cast<double>(now_ns - blink_end_ns) /
                                               static_cast<double>(k_voice_timer_fade_ns));
        HudVoiceTimer row{timer.speaker, name_of(timer.speaker), timerWhat(timer.call),
                          remaining_ns, alpha};
        row.bright = remaining_ns <= k_voice_timer_bright_ns;
        row.blink_off = blink_off;
        if (side == VoiceTimerSide::k_offense) {
            VoiceTimerMark const mark = mark_of(timer.speaker);
            row.mark = mark.status;
            row.flag_team = mark.flag_team;
        }
        rows.push_back(std::move(row));
    }
    return rows;
}

}  // namespace unbound::shell
