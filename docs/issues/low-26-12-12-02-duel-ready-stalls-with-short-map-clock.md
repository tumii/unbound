# Duel: both players ready, no countdown, with a short map clock

Severity: low. Area: modes (duel, match rules).

On the loopback harness (duel, `match_limit 0`, `map_time_limit_s 3`, `warmup_s 30`), both duelists sent `/ready` and no ready countdown started for 15 s. Suspected: the map clock runs out during warmup and sets `map_deciding`, which then blocks the ready countdown (`src/unbound/rules/match.hpp`, the map-clock branch of the match step). Unconfirmed.

Next step: a `rules/match` unit case — warmup with an expired map clock, both ready — stating whether the countdown starts.
