# F3 toggles the overlay and picks team 3 at once while watching

Area: shell routing / join funnel
Where: src/unbound/shell/routing.cpp (`k_debug_overlay`, `k_funnel_keys`); docs/KEYS.md (F3/F5 note)

While watching in play (`app_mode == k_playing`, funnel watching, so `funnel_input_live`) with `team_count >= 3`, one F3 press is both `ToggleDebugOverlay` (needs only no panel and play) and, continuing down the route, `PickTeam{3}` in `k_funnel_keys`. KEYS.md says F3 and F5 have disjoint gates; for F3 they overlap while watching. F5 is disjoint because fly is skipped while spectating, but there is a short window between the local watch pick and the server's spectating state.

- [ ] Decide which meaning F3 has while watching in play (end the route after the overlay, or skip the overlay while watching), and close the F5 lag window the same way.
