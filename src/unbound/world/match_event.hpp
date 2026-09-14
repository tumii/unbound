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
};

/// \brief One announcement. Which fields carry meaning depends on `kind`.
/// \detail Server-assigned ids start at 1, so 0 reads as "none" -- with the
/// listen-server host's own ego (locally id 0) the same standing exception it
/// is everywhere.
///
///   k_round_start  subject/other = the two duelists this round
///   k_round_end    subject = the surviving duelist (0 = draw), winner_team its
///                  team (0 = nobody scored)
///   k_match_end    subject = the match winner, winner_team its team
///   k_up_next      subject = the player just promoted into a duelist slot,
///                  winner_team = the slot it took -- its cue to pick a spawn
///   k_elimination  subject = the agent knocked out of this round,
///                  other = its killer (equal to subject on a suicide)
///   k_flag_taken   subject = the grabbing agent, winner_team = the flag's own team, other = 0
///   k_flag_returned subject = the returning agent (0 = a timed return with no credited agent),
///                  winner_team = the flag's own team, other = 0
///   k_flag_captured subject = the capturing agent, winner_team = the flag's own team, other = 0
struct MatchEventData {
    MatchEventKind kind = MatchEventKind::k_round_start;
    std::uint32_t round_index = 0;
    std::uint64_t subject_agent = 0;
    std::uint64_t other_agent = 0;
    std::uint8_t winner_team = 0;
};

}  // namespace unbound
