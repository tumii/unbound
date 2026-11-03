# Agent id 0 doubles as "nobody" in subject fields

Area: render-3d, ui, rules
Where: `src/unbound/render/visuals.hpp` (the k_match_end banner reads `subject_agent == 0` as a draw or no winner); `rules/match.cpp` (`killLimitWinner(m).value_or(0)`)

`k_ego_agent_id` is 0, the local player or host. Several subject fields still use 0 for "no agent": the match-end banner can hide the ego's win. Flag events now carry an explicit origin, so only `FlagEventOrigin::k_timer` means no agent there; the other fields have no such marker.

Done when every "nobody" in a subject field has its own sentinel or flag, not 0.
