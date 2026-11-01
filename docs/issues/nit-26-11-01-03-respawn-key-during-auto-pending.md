# Respawn key can publish on the old team while AUTO is pending

Area: shell, spawn funnel
Where: `src/unbound/shell/funnel.cpp` `requestAutoTeam`

`requestAutoTeam` keeps `funnel.team`. After AUTO from a reopened team panel, `auto_pending` holds SELECT TEAM active with the old team, and the respawn key can publish on that team before the answer arrives. That disagrees with the `ChooseLoadout` and `map_active` gates. Medium confidence, from reading the code.

Done when the respawn key waits for the answer, or the window is accepted.
