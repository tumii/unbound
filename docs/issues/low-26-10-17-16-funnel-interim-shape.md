# The funnel module's interim shape

Area: shell / funnel (phase 9 aggregate)
Where: src/unbound/shell/funnel.hpp; src/unbound/shell/funnel_state.hpp (`FunnelContext::make_body`); src/unbound/shell/shell.cpp (saved-loadout resolution)

- [ ] (d) `applyFunnelCommand` ignores `ChooseLoadout`: `stepShell` resolves the saved loadout (`loadoutFromConfig`, `loadoutName`, now `config:loadout_config`) and calls `chooseSavedLoadout`; the funnel panel's saved rows are resolved in main's panel callback.
- [ ] (e) `FunnelContext::make_body` is a "never null" raw function pointer (GUIDELINES: raw pointer = nullable); whether it stays a factory at all is 26-10-17-15 (f)'s decision.
