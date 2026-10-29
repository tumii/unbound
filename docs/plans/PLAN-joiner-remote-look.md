# PLAN-joiner-remote-look: a joiner sees the host's view direction and jets, and the kill-cam works

Status: draft (cluster from the 10-28 playtest; needs its own planning session, starts with a repro)
Pair: high (expected: netcode and presentation across host, client and replay)
Backlog source: docs/backlog/playtest-findings-10-28.md, bullet "as joiner, the hosts view direction and jets are not shown (fixed view direction, no jet plume) => also killcam was broken then."
Concept sources: guidance/unbound - netcode.csv (snapshots are truth), guidance/unbound - spectating.csv (kill-cam); quote in the session.
Owner of the plan: planner + developer.

## Goal (draft)

On a joined client the listen host's body looks like every other remote: its head and gun follow its view, its thrusters plume while it jets, and a death by the host plays the kill-cam from the host's eyes.

## Facts found in planning

- Only the host's body was wrong (the joiners saw each other correctly?): confirm in the session. If only the listen host is affected, suspect the host ego's input path in `server/game_host` (the ego is not a `Joiner`) not writing quantized view angles and jet state into the agent the snapshot carries.
- Joined clients derive other agents' presentation (dash, shield block) from snapshot changes (`client/game_client` `GameClient::presentation`); jets and view come from the replicated `PlayerState` (`view_yaw`, `jetting`). The minimap comment in `render/renderer3d_impl.cpp` ~606 says "a followed remote has no view yaw on the wire": check whether that is still true and whether it is the cause.
- Kill-cam (`app/killcam.hpp`, `app/local_death.hpp`): a joiner's kill-cam replays the killer's first person from the rewind buffer, so it inherits a missing view yaw.
- Related open issues: high-26-09-29-19 (side-view gun heading swings), low-26-09-07-19 (view yaw of bots in side view), low-26-09-30-05 and low-26-09-30-36 (kill-cam gaps and untested paths), high-26-10-18-00 (funnel local agent id before spawn).

## Open questions

- Repro: host + one joiner, both with bodies; does the joiner see the host's yaw frozen from spawn, or always facing one world direction? Does a dedicated server (`--serve`) show the same with two joiners?
- What exactly was broken in the kill-cam: wrong camera, frozen view, or no kill-cam at all?
- If a wire field is missing: snapshot version, kernel hash and replay invalidation together (STATUS "Non-obvious constraints").
