# routeEvents freezes the context main rebuilds per handler

Area: shell routing (phase 9 aggregate)
Where: src/unbound/shell/routing.cpp (`routeEvents`)

Main routes each event handler by handler and rebuilds `RouteContext` from live state after every fired handler, so later handlers see what earlier ones changed. The batch `routeEvents` (tests only) follows only the panel flags between steps and freezes the rest (`killcam_on`, `app_mode`, `funnel_input_live`, `can_request_spawn`, `have_live_pick`, `spawn_release_ready`, ...). If `stepShell` calls it as its routing step, a kill-cam skip followed by K loses the spawn-release latch, a team pick followed by a loadout digit reads a stale funnel flag, and map release/press pairs see a stale app mode.

- [ ] (a) Before `stepShell` routes through it, make `routeEvents` re-derive the context between steps as main does, or keep main's per-handler loop.
- [ ] (b) `routing.hpp` does not name the binding behind `k_keypad_loadout` (`ShellBindings::loadout`) or which binding feeds each `PlaybackKeyKind`, and `k_playback` names `live_playback` while "any playback" is defined as `replay_playback_active`.
