# A loadout key bound to a top-row digit acts twice on the team and role steps

Area: shell (input routing, join funnel)
Where: `src/unbound/shell/routing.cpp` (`RouteStage::k_funnel_keys` resumes into `k_keypad_loadout` after a fired digit)

A fired funnel digit leaves the same key event to the keypad-loadout stage. With a non-default `bind_loadout_N` on a top-row digit, one press on the team or role step picks the team or role, and because `stepShell` rebuilds the `RouteContext` between steps, the following `ChooseLoadout{N}` is applied too: on a CTF role step "2" picks OFFENSE and loadout 2. The default bindings (Keypad 1-9) are not affected.

Done when a key event that fired a funnel digit does not also reach the keypad-loadout stage (or a digit bound as a loadout key is ignored by that stage while the funnel owns digits), with a routing test for a top-row `bind_loadout_N`.
