/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/voice_rules.hpp"

#include <array>
#include <cstddef>

namespace unbound {
inline namespace game {

namespace {

/// \brief The bit of `role` in a voiceLineRoles set.
[[nodiscard]] constexpr std::uint8_t roleBit(PlayerRole role) {
    return static_cast<std::uint8_t>(1U << static_cast<unsigned>(role));
}

/// \brief Whether `direction` names an actual direction (k_front..k_east).
[[nodiscard]] bool isDirection(VoiceDirection direction) {
    return direction != VoiceDirection::k_none && direction < VoiceDirection::k_count;
}

/// \brief Whether `time_step` is a valid time of a timed line (0..k_voice_time_steps).
[[nodiscard]] bool isTimeStep(std::uint8_t time_step) { return time_step <= k_voice_time_steps; }

/// \brief Replaces every `key` in `text` with `value`.
void replaceAll(std::string& text, std::string_view key, std::string_view value) {
    for (std::size_t at = text.find(key); at != std::string::npos;
         at = text.find(key, at + value.size()))
        text.replace(at, key.size(), value);
}

constexpr std::array<std::string_view, static_cast<std::size_t>(VoiceDirection::k_count)>
    k_direction_words{"", "front", "back", "left", "right", "west", "east"};

}  // namespace

bool voiceCallWellFormed(VoiceCall const& call) {
    if (call.line >= VoiceLineId::k_count) return false;
    bool const no_direction = call.direction == VoiceDirection::k_none;
    bool const no_direction2 = call.direction2 == VoiceDirection::k_none;
    switch (voiceLineDescription(call.line).shape) {
        case VoiceArgShape::k_none:
            return no_direction && no_direction2 && call.time_step == 0;
        case VoiceArgShape::k_direction:
            return isDirection(call.direction) && no_direction2 && call.time_step == 0;
        case VoiceArgShape::k_direction_time:
            return isDirection(call.direction) && no_direction2 && isTimeStep(call.time_step);
        case VoiceArgShape::k_two_directions_time:
            return isDirection(call.direction) && isDirection(call.direction2) &&
                   call.direction != call.direction2 && isTimeStep(call.time_step);
        case VoiceArgShape::k_time:
            return no_direction && no_direction2 && isTimeStep(call.time_step);
    }
    return false;
}

std::uint8_t voiceLineRoles(VoiceLineId line) {
    std::uint8_t const capper = roleBit(PlayerRole::k_capper);
    std::uint8_t const offense = roleBit(PlayerRole::k_offense);
    std::uint8_t const defense = roleBit(PlayerRole::k_defense);
    std::uint8_t const on_flag = roleBit(PlayerRole::k_on_flag);
    switch (line) {
        case VoiceLineId::k_grab_route:
        case VoiceLineId::k_grab_exit:
        case VoiceLineId::k_grab_time:
        case VoiceLineId::k_will_capture:
        case VoiceLineId::k_clear_enemy_stand:
        case VoiceLineId::k_cover_me:
            return capper;
        case VoiceLineId::k_attack_via:
        case VoiceLineId::k_will_attack:
        case VoiceLineId::k_grab_time_query:
        case VoiceLineId::k_enemy_stand_clear:
            return offense;
        case VoiceLineId::k_roaming:
        case VoiceLineId::k_will_defend:
            return defense;
        case VoiceLineId::k_incoming_from:
        case VoiceLineId::k_will_stay_on_flag:
            return on_flag;
        case VoiceLineId::k_capper_incoming:
        case VoiceLineId::k_spot_capper:
        case VoiceLineId::k_our_stand_clear:
            return static_cast<std::uint8_t>(defense | on_flag);
        default:
            return 0;
    }
}

bool voiceCallAllowed(VoiceCall const& call, std::optional<PlayerRole> role) {
    if (!voiceCallWellFormed(call)) return false;
    std::uint8_t const roles = voiceLineRoles(call.line);
    if (roles == 0) return true;
    return role.has_value() && (roles & roleBit(*role)) != 0;
}

std::string_view voiceDirectionWord(VoiceDirection direction) {
    if (direction >= VoiceDirection::k_count) return "";
    return k_direction_words[static_cast<std::size_t>(direction)];
}

std::string voiceCallText(VoiceCall const& call) {
    VoiceLineDescription const& description = voiceLineDescription(call.line);
    std::string text{call.time_step >= 1 ? description.timed_text : description.text};
    replaceAll(text, "{d1}", voiceDirectionWord(call.direction));
    replaceAll(text, "{d2}", voiceDirectionWord(call.direction2));
    replaceAll(text, "{s}", std::to_string(call.time_step * k_voice_time_step_s));
    return text;
}

std::optional<std::int64_t> voiceGrabCallSeconds(VoiceCall const& call) {
    if (!voiceCallWellFormed(call)) return std::nullopt;
    if (call.line != VoiceLineId::k_grab_route && call.line != VoiceLineId::k_grab_exit &&
        call.line != VoiceLineId::k_grab_time)
        return std::nullopt;
    if (call.time_step < 1) return std::nullopt;
    return static_cast<std::int64_t>(call.time_step) * k_voice_time_step_s;
}

}  // namespace game
}  // namespace unbound
