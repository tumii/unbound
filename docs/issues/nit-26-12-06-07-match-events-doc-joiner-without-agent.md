# matchEvents doc says every joiner gets the events; a joiner without an agent gets none

Area: network, server
Where: `src/unbound/server/game_host.hpp` `GameHost::matchEvents()` Doxygen; `src/unbound/server/game_host.cpp` the `if (joiner.agent_id)` gate around the `k_match_event` send

The doc says "Every joiner gets the same set over its own reliable stream as k_match_event", but only joiners with an agent id are sent match events; a joiner that has sent only Hello receives none until it holds a team. `matchSummaries()` says "with or without an agent id", so the gate looks deliberate and the sentence incomplete.
Done when the doc names which joiners receive match events, or the gate is removed and a bodiless joiner receives them too.
