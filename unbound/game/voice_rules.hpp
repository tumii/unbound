/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "unbound/game/player_role.hpp"
#include "unbound/game/voice_line.hpp"

namespace unbound {
inline namespace game {

/// \brief Whether `call`'s arguments match its line's shape. Pure.
/// \detail false when call.line >= k_count. Else, by voiceLineDescription(call.line).shape:
///   k_none: direction and direction2 k_none, time_step 0.
///   k_direction: direction in k_front..k_east, direction2 k_none, time_step 0.
///   k_direction_time: direction in k_front..k_east, direction2 k_none, time_step in
///     0..k_voice_time_steps.
///   k_two_directions_time: direction and direction2 in k_front..k_east and different,
///     time_step in 0..k_voice_time_steps.
///   k_time: direction and direction2 k_none, time_step in 0..k_voice_time_steps.
///   A direction byte >= VoiceDirection::k_count is never in k_front..k_east.
///   Audience and placement are not looked at.
[[nodiscard]] bool voiceCallWellFormed(VoiceCall const& call);

/// \brief The roles that may say `line`, as a bit set with bit (1 << PlayerRole value); 0 for a
///   line every player may say. Pure.
/// \pre line < VoiceLineId::k_count.
/// \detail capper: k_grab_route, k_grab_exit, k_grab_time, k_will_capture, k_clear_enemy_stand,
/// k_cover_me.
///   offense: k_attack_via, k_will_attack, k_grab_time_query, k_enemy_stand_clear.
///   defense: k_roaming, k_will_defend. on flag: k_incoming_from, k_will_stay_on_flag.
///   defense and on flag: k_capper_incoming, k_spot_capper, k_our_stand_clear. No line carries
///   the k_flex bit. Every other line: 0.
[[nodiscard]] std::uint8_t voiceLineRoles(VoiceLineId line);

/// \brief Whether a speaker playing `role` may say `call`: voiceCallWellFormed(call), and
///   either voiceLineRoles(call.line) == 0 or `role` is set and its bit is in it. Pure.
/// \detail `role` is GameServer::agentRole's value: nullopt in a mode without roles, so a role
///   line is refused there; k_flex never matches. The server's acceptsVoiceCall and the client
///   menu both call this; neither restates it.
[[nodiscard]] bool voiceCallAllowed(VoiceCall const& call, std::optional<PlayerRole> role);

/// \brief The word of a direction: "front", "back", "left", "right", "west", "east"; "" for
///   k_none and for any value >= k_count. Pure.
[[nodiscard]] std::string_view voiceDirectionWord(VoiceDirection direction);

/// \brief The chat text of `call`: its line's `timed_text` when time_step >= 1, else its `text`,
///   with `{d1}` replaced by voiceDirectionWord(direction), `{d2}` by
///   voiceDirectionWord(direction2) and `{s}` by the decimal of time_step * k_voice_time_step_s.
///   A k_none line gives its text unchanged.
/// \pre voiceCallWellFormed(call).
/// \detail Examples (direction, direction2, time_step):
///   {k_grab_route, front, back, 4} -> "Grabbing, back to front, in 20s";
///   {k_grab_route, front, back, 0} -> "Grabbing, back to front";
///   {k_grab_exit, west, none, 2} -> "Grabbing, exit west, in 10s";
///   {k_grab_exit, west, none, 0} -> "Grabbing, exit west";
///   {k_attack_via, east} -> "Attacking via east";
///   {k_capper_incoming, step 9} -> "Enemy capper incoming in 45 seconds!";
///   {k_capper_incoming, step 0} -> "Enemy capper incoming!";
///   {k_grab_time, step 4} -> "Grabbing in 20s";
///   {k_grab_time, step 0} -> "Grabbing!".
[[nodiscard]] std::string voiceCallText(VoiceCall const& call);

/// \brief The seconds until the flag grab `call` announces: time_step * k_voice_time_step_s
///   when voiceCallWellFormed(call), call.line is k_grab_route, k_grab_exit or k_grab_time and
///   time_step >= 1; nullopt for every other call (another line, time_step 0, a malformed call,
///   a line byte >= k_count). Audience and placement are not looked at. Pure.
/// \detail The one rule for "a timed grab call": the shell's offense voice timers and the
///   server's grab-call record both read it.
[[nodiscard]] std::optional<std::int64_t> voiceGrabCallSeconds(VoiceCall const& call);

}  // namespace game
}  // namespace unbound
