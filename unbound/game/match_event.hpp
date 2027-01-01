/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "unbound/game/flag.hpp"

namespace unbound {

// DATA, not algorithm: the one-shot announcements a match makes about itself,
// with no dependency on the queue/round logic in GameServer that produces
// them -- so net, the server and the HUD can all name a MatchEventData without
// cycling through that logic.

/// \brief What kind of one-shot announcement a match is making about itself.
enum class MatchEventKind : std::uint8_t {
    k_round_start = 0,
    k_round_end = 1,
    k_match_end = 2,
    k_up_next = 3,
    k_elimination = 4,
    k_flag_taken = 5,
    k_flag_returned = 6,
    k_flag_captured = 7,
    k_kill = 8,
    k_player_joined = 9,
    k_player_left = 10,
    k_team_joined = 11,
    k_flag_dropped = 12,
    k_overtime = 13,
    k_map_end = 14,
    k_countdown = 15,
    k_flag_denial = 16,
};

/// \brief `MatchEventData::detail` for a k_kill whose damage cause was a melee swing that names no
///   melee-category weapon (`DeathEvent::weapon` not `weapon::isMeleeWeapon`); every melee kill
///   stepMatch announces names its weapon's byte instead. Above every `weapon::WeaponType` byte
///   (unbound/common/weapon/weapon_type.hpp), so a raw weapon and this sentinel never collide.
inline constexpr std::uint8_t k_kill_detail_melee = 250;
/// \brief `MatchEventData::detail` for a k_kill whose damage cause was environmental, and for
///   every self-kill that is neither a crater nor an own round or blast (which names its weapon
///   byte): the suicide key -- see rules/match.hpp stepMatch.
inline constexpr std::uint8_t k_kill_detail_environment = 251;
/// \brief `MatchEventData::detail` for a k_kill whose fatal damage was a crash with another agent
///   (`DamageSource::k_collision`); a self-kill never reads it.
inline constexpr std::uint8_t k_kill_detail_collision = 252;
/// \brief `MatchEventData::detail` for a k_kill where the victim killed itself by hitting a
///   surface: `killer == victim` and the death is attributed from a `DamageSource::k_environment`
///   DamageEvent. An own round or blast names its weapon byte; every other self-kill (the
///   suicide key) stays k_kill_detail_environment.
inline constexpr std::uint8_t k_kill_detail_crater = 253;
/// \brief `MatchEventData::value` of a k_kill whose fatal hit was a midair (DeathEvent::midair);
///   every other k_kill carries 0.
inline constexpr std::int32_t k_kill_value_midair = 1;

/// \brief `MatchEventData::detail` of a k_match_end or k_map_end whose `subject_agent` names the
///   winner. Any agent id is a valid winner, k_ego_agent_id (0) included. Every other k_match_end
///   or k_map_end carries detail 0 and subject 0 (a draw, a teamless match without a leader, an
///   abandoned or undecided map).
inline constexpr std::uint8_t k_verdict_detail_winner = 1;

/// \brief One announcement. Which fields carry meaning depends on `kind`.
/// \detail Server-assigned ids start at 1, but the listen-server host's own ego is id 0
/// (k_ego_agent_id). k_match_end and k_map_end tell a named winner from "none" by
/// detail == k_verdict_detail_winner, so subject 0 with that detail is the host winning. Where a
/// kind's line below gives no such rule, subject 0 reads as "none" (k_round_end's draw), the
/// host's ego being the standing exception.
/// For a zone's flag (`zone_index` set) `winner_team` of k_flag_taken, k_flag_returned,
/// k_flag_captured and k_flag_dropped is the team that owned the zone before the step the event
/// happened in, 0 for a neutral one; for k_flag_captured that is the team that loses it. "The
/// flag's own team" below is the one of every other flag.
///
///   k_round_start  subject/other = the two duelists this round
///   k_round_end    subject = the surviving duelist (0 = draw), winner_team its
///                  team (0 = nobody scored)
///   k_match_end    subject = the match winner (a teamless continuous match: the
///                  points leader; any other continuous match: 0), winner_team its
///                  team (0 = draw, or a teamless mode), detail = k_verdict_detail_winner
///                  when subject names the winner (any id, 0 included), else 0 and
///                  subject 0; detail 0 and winner_team 0 = a draw
///   k_up_next      subject = the player just promoted into a duelist slot,
///                  winner_team = the slot it took -- its cue to pick a spawn
///   k_elimination  subject = the agent knocked out of this round,
///                  other = its killer (equal to subject on a suicide)
///   k_flag_taken   subject = the grabbing agent, winner_team = the flag's own team, other = 0,
///                  value = the grabber's speed at the event tick, mm/s, detail = 0 from the
///                  stand, 1 picked up from the ground, 2 caught in the air, distance_mm = for
///                  detail 2, from where the flag was thrown to the catcher when an agent threw
///                  it, else 0
///   k_flag_returned subject = the returning agent (any id, 0 = the host's ego), winner_team = the
///                  flag's own team, other = 0, detail = 0 returned by that agent, 1 returned by
///                  the timer (subject then 0 and meaningless), 2 intercepted in the air by that
///                  agent, distance_mm = for detail 0 or 2, from the flag's place before the
///                  return to its stand, else 0
///   k_flag_captured subject = the capturing agent, winner_team = the flag's own team, other = 0
///   k_kill         subject = the victim, other = the killer (equal to subject on a suicide),
///                  winner_team = the killer's team, detail = the raw
///                  weapon::WeaponType byte of the killing weapon (the fired weapon, or the melee
///                  weapon of a swing or a held speed lance) / k_kill_detail_melee /
///                  k_kill_detail_environment / k_kill_detail_collision / k_kill_detail_crater,
///                  value = k_kill_value_midair for a midair kill, else 0, distance_mm = how far
///                  the killing round flew, muzzle to the victim, for a midair kill whose
///                  round's muzzle is known, else 0
///   k_player_joined subject = the joining agent
///   k_player_left  subject = the departing agent
///   k_team_joined  subject = the agent, winner_team = the team it joined (k_spectator_team for
///                  spectating)
///   k_flag_dropped subject = the agent the flag left (death, forced drop or throw; any id, 0
///                  included),
///                  winner_team = the flag's own team, detail = 0 dropped / 1 thrown
///   k_overtime     a continuous match's live phase entered (or changed) overtime: detail = the
///                  OvertimeKind being entered as a byte (1 sudden death, 2 flag held),
///                  round_index = the current round index, winner_team 0, subjects 0
///   k_map_end      subject = the map winner, winner_team = its team record at the
///                  event, value = its match wins this map, round_index = the current index,
///                  detail = k_verdict_detail_winner when subject names the winner (any id, 0
///                  included), else 0 and subject 0
///   k_countdown    the warmup's ready countdown: value = whole seconds left (3, 2, 1), or 0 as
///                  the live phase starts; round_index = the current index, subjects 0,
///                  winner_team 0, detail 0
///   k_flag_denial  a flag denial or clutch return (src/unbound/server/flag_denials.hpp
///                  findFlagDenials): subject = the grabber or returner, other = the enemy it
///                  denied (any id, 0 included), winner_team = the flag's own team, detail = 0
///                  denial (a grab) / 1 clutch return, value = the margin in whole ms, a multiple
///                  of 10 in [0, 450], distance_mm 0
struct MatchEventData {
    MatchEventKind kind = MatchEventKind::k_round_start;
    std::uint32_t round_index = 0;
    std::uint64_t subject_agent = 0;
    std::uint64_t other_agent = 0;
    std::uint8_t winner_team = 0;
    std::uint8_t detail = 0;
    std::int32_t value = 0;
    /// \brief A distance in mm, 0 = none. k_kill: how far the killing round flew, muzzle to the
    ///   victim, when the kill is a midair and the round's muzzle is known. k_flag_taken with
    ///   detail 2 (caught in the air): from where the flag was thrown to the catcher, when it
    ///   was thrown by an agent. k_flag_returned with detail 0 or 2: from the flag's place
    ///   before the return to its stand. Every other kind and case: 0. Never negative.
    std::int32_t distance_mm = 0;
    /// \brief The `k_flag` zone the flag of a k_flag_taken, k_flag_returned, k_flag_captured or
    ///   k_flag_dropped event captures (an index into the map's zones), or k_flag_no_zone for every
    ///   other flag and every other kind. A reader checks it against its own map's zone count.
    std::int32_t zone_index = k_flag_no_zone;
    [[nodiscard]] bool operator==(MatchEventData const&) const = default;
};

}  // namespace unbound
