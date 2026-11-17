# messages.cpp reads k_player_role_count through match_stats.hpp

Severity: nit
Area: net

`src/unbound/net/messages.cpp` (`decodeMatchSummary`, role range check) uses `k_player_role_count` from `unbound/game/player_role.hpp` without including it, and `//src/unbound/net:messages` does not depend on `//unbound/game:player_role`; the name arrives only through `unbound/state/match_stats.hpp`.
If `match_stats.hpp` ever stops including the leaf, this file breaks.

Fix: include `unbound/game/player_role.hpp` in `messages.cpp` and add the dep, ideally with the next plan that touches the role wire (the role pick request).
