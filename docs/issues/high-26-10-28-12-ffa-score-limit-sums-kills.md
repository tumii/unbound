# A teamless match's score limit counts every player's kills together

Area: rules, match
Where: `src/unbound/rules/match.cpp` (the k_kills score fold, `teamOf`, the continuous score-limit check)

In a teamless mode (`team_count == 0`, arena), `teamOf` gives 0 for every agent, so every kill adds to `team_scores[0]` and the score limit is checked against that shared total. An FFA match with `score_limit = 20` ends when all players together reach 20 kills, not when one player does; two players at 10 kills each end it, and the announced winner (the top scorer of the match table) is then decided by the damage term of `scoreFor` or is a draw.

Done when a teamless match ends as soon as one player's kills reach the score limit, and that player is the announced subject.
