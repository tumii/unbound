# Arena tie at the kill limit goes to sudden death

Area: rules, server
Where: `src/unbound/rules/match.cpp` (`advanceClock`, the teamless `k_kills` score-limit end; `killLimitWinner`), `src/unbound/server/game_server.cpp` (`tick`, the teamless k_match_end subject); CTF's timed sudden death in `rules/overtime.hpp` is the existing precedent

Decided by the developer: when two or more players reach `score_limit` in the same step with equal top tallies, the match does not end; it goes to sudden death among them. Today it ends and the summary names the damage-weighted top scorer, who can be one of the tied players or someone below the limit.

Done when a tied top tally at the limit starts sudden death (rule, banner and what ends it settled in a plan; e.g. the next kill by a tied player wins), and the match ends only with one named winner.
