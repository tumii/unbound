#pragma once

#include <cstdint>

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
};

/// \brief `MatchEventData::detail` for a k_kill whose damage cause was a melee swing that names no
///   melee-category weapon (`DeathEvent::weapon` not `weapon::isMeleeWeapon`); every melee kill
///   stepMatch announces names its weapon's byte instead. Above every `weapon::WeaponType` byte
///   (unbound/common/weapon/weapon_type.hpp), so a raw weapon and this sentinel never collide.
inline constexpr std::uint8_t k_kill_detail_melee = 250;
/// \brief `MatchEventData::detail` for a k_kill whose damage cause was environmental (including
///   every self-kill, regardless of its actual cause -- see rules/match.hpp stepMatch).
inline constexpr std::uint8_t k_kill_detail_environment = 251;
/// \brief `MatchEventData::detail` for a k_kill whose fatal damage was a crash with another agent
///   (`DamageSource::k_collision`); a self-kill still reads k_kill_detail_environment.
inline constexpr std::uint8_t k_kill_detail_collision = 252;
/// \brief `MatchEventData::value` of a k_kill whose fatal hit was a midair (DeathEvent::midair);
///   every other k_kill carries 0.
inline constexpr std::int32_t k_kill_value_midair = 1;

/// \brief One announcement. Which fields carry meaning depends on `kind`.
/// \detail Server-assigned ids start at 1, so 0 reads as "none" -- with the
/// listen-server host's own ego (locally id 0) the same standing exception it
/// is everywhere.
///
///   k_round_start  subject/other = the two duelists this round
///   k_round_end    subject = the surviving duelist (0 = draw), winner_team its
///                  team (0 = nobody scored)
///   k_match_end    subject = the match winner (a teamless continuous match: the
///                  top scorer; any other continuous match: 0), winner_team its
///                  team (0 = draw, or a teamless mode); subject 0 and
///                  winner_team 0 = a draw
///   k_up_next      subject = the player just promoted into a duelist slot,
///                  winner_team = the slot it took -- its cue to pick a spawn
///   k_elimination  subject = the agent knocked out of this round,
///                  other = its killer (equal to subject on a suicide)
///   k_flag_taken   subject = the grabbing agent, winner_team = the flag's own team, other = 0,
///                  value = the grabber's speed at the event tick, mm/s, detail = 0 from the
///                  stand, 1 picked up from the ground, 2 caught in the air
///   k_flag_returned subject = the returning agent (any id, 0 = the host's ego), winner_team = the
///                  flag's own team, other = 0, detail = 0 returned by that agent, 1 returned by
///                  the timer (subject then 0 and meaningless), 2 intercepted in the air by that
///                  agent
///   k_flag_captured subject = the capturing agent, winner_team = the flag's own team, other = 0
///   k_kill         subject = the victim, other = the killer (equal to subject on a suicide),
///                  winner_team = the killer's team, detail = the raw
///                  weapon::WeaponType byte of the killing weapon (the fired weapon, or the melee
///                  weapon of a swing or a held speed lance) / k_kill_detail_melee /
///                  k_kill_detail_environment / k_kill_detail_collision, value =
///                  k_kill_value_midair for a midair kill, else 0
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
///   k_map_end      subject = the map winner (0 = none), winner_team = its team record at the
///                  event, value = its match wins this map, round_index = the current index
///   k_countdown    the warmup's ready countdown: value = whole seconds left (3, 2, 1), or 0 as
///                  the live phase starts; round_index = the current index, subjects 0,
///                  winner_team 0, detail 0
struct MatchEventData {
    MatchEventKind kind = MatchEventKind::k_round_start;
    std::uint32_t round_index = 0;
    std::uint64_t subject_agent = 0;
    std::uint64_t other_agent = 0;
    std::uint8_t winner_team = 0;
    std::uint8_t detail = 0;
    std::int32_t value = 0;
    [[nodiscard]] bool operator==(MatchEventData const&) const = default;
};

}  // namespace unbound
