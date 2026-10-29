# Team lives without numbered teams end the match at once

Area: rules
Where: `src/unbound/rules/match.cpp` (`MatchCall::livesRemainingTeam`)

With `ScoringKind::k_lives` and `team_count == 0` no numbered team exists, so no team counts as "not out" and the live phase ends on its first step. No preset reaches this (TDM has two teams); a config override of `team_count = 0` with `game_mode = tdm` does.

Done when that combination is refused or normalised at configuration (like the slice-wars contract) or the lives rule defines the teamless case.
