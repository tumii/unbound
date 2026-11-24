# Command executor docs: ChangeMap parenthetical and CallVote list

Area: session
Where: `src/unbound/session/host_commands.hpp` (ChangeMapCommand paragraph), `src/unbound/session/local_commands.hpp` (CallVoteCommand bullet)

(a) In `host_commands.hpp` the parenthetical "(also when the mode equals the running one)" now follows the no-mode branch ("or without one when the overlay changed `mode_rules.team_count`") and reads as if it applied there; a line break also splits "[<log_tag>]" / "map changed to <stem>".
(b) In `local_commands.hpp` the CallVoteCommand bullet lists "ChangeMap, Kick, Spectate, MoveTeam or SetRuleSetting"; `VoteProposal` also holds SetMode, Restart, KickBan and Mute.
Done when both doc comments state the current behaviour.
