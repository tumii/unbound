# The funnel module's interim shape

Area: shell / funnel (phase 9 aggregate)
Where: src/unbound/shell/funnel.hpp; src/unbound/shell/funnel_state.hpp; src/unbound/shell/death.hpp; src/unbound/shell/shell.cpp (saved-loadout resolution)

- [ ] (d) `applyFunnelCommand` ignores `ChooseLoadout`: `stepShell` resolves the saved loadout (`loadoutFromConfig`, `loadoutName`, now `config:loadout_config`) and calls `chooseSavedLoadout`; the funnel panel's saved rows are resolved in main's panel callback.
- [ ] (e) `FunnelContext` holds `GameMap const*` and the factory as "never null" raw pointers (GUIDELINES: raw pointer = nullable); it is built per call and could hold references. `ShellSession` encodes the net mode as three bools (`local_play`, `listen_host`, `joined_client`).
- [ ] (f) Doc nits: `publishRespawn` says "nothing happens" on a refusal that writes `spawn_pick_refused`; `spawn_exit_refused_at_ns` calls `now_ns` wall time (it is the steady clock since start); MapRelease confirms at `pending_spawn_point` unconditionally and only routing's `have_live_pick` gate keeps that from being stale; the panel-action order is named only as "the order the panels are drawn".
- [ ] (g) `funnel_test` gaps: `syncFunnelFromView` keeping `server_team` on the spectator sentinel and taking `local_agent_id` only with a body; the panel-action order; MapRelease anchor arithmetic; `publishRespawn`'s non-local slice; the drag test assumes the 6 px threshold lies between 0 and 60 px.
- [ ] (h) Plan wording to amend: `RoutingState` no longer has `spawn_exit_refused_at_ns` (it moved with its writer to `FunnelState`); the suit-rule test line "a refused suit rule ... shows the notice" contradicts today's behaviour (the notice shows only on an accepted pick); `shell -> rules` (spawn_select) is not in the plan's edge list.
