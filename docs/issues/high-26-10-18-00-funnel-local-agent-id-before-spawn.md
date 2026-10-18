# The funnel's local agent id is 0 on a remote client that has not spawned

Area: shell, app
Where: `shell/funnel_state.hpp` `FunnelState::local_agent_id`; `shell/funnel_state.cpp` `acceptSpawnPick` (~42); `app/main.cpp` `preview_frame.viewer_id` (~1814)

`FunnelState::local_agent_id` defaults to `k_ego_agent_id` (0) and is only updated while the local player has a body (`funnel.cpp` ~207). On a `--connect` client that is connecting, picking its first spawn or waiting out a map change it is therefore 0, the listen host's own agent id. Two readers take it as the local agent:
- `acceptSpawnPick` drops the reservation of agent 0 (the host, and every unspawned joiner the host publishes with id 0, `game_host.cpp` ~195) from the refusal check, so a joiner can pick a spawn the host has reserved.
- `preview_frame.viewer_id` feeds `markerMarkVisibleTo`, so the client is shown the host's team-0 marker marks.

The colour path already reads the real id: `LocalPlayerView::agent_id` (nullopt before the first spawn, the real id after, 0 for local play and the listen host).
Done when both readers use `SessionView::local.agent_id` (or the funnel's id becomes optional with the same meaning), with a test of an unspawned remote client next to a host reservation.
