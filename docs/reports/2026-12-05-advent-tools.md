# Advent tools series (2026-12-05)

Next: D5, O1

Plans, in the developer's order ("alphabetical"): PLAN-clip-edit-cards, PLAN-replay-pov-knowledge, PLAN-scene-replay-route-agent, PLAN-track-chase-pov.

## Decisions

- D1: PLAN-replay-pov-knowledge runs last, after PLAN-track-chase-pov, because its plan says it starts only after that one merges (both touch the shell's replay-camera code); the rest keeps the alphabetical order.
- D2: PLAN-clip-edit-cards and PLAN-scene-replay-route-agent run as two parallel lanes (disjoint file sets, neither bumps the snapshot version or the kernel hash).
- D3: PLAN-scene-replay-route-agent's demo and acceptance runs use `--until 100000` instead of the plan's 40000: `route_replay` itself captures after 40 s on all three routes (katabatic 94840 ms, raindance 43490, dangerous crossing 65090), and at 100 s the route agent's grab and capture times equal `route_replay`'s exactly, which is what the stop rule guards.
- D4: PLAN-replay-pov-knowledge's fix needs the knowledge stepped in app between the shell's camera step and frame assembly, so `FrameInputs` carries a type-erased callback (`knowledge_for`) into `stepShell`; I accepted it as strictly necessary under the no-runtime-polymorphism rule (app callbacks have precedent in `frame_pump.hpp`), on condition that it is built once and passed by non-owning pointer so no frame allocates.

## Open points

## Plans

### PLAN-clip-edit-cards

The clip edit list takes image clips (title cards), fades through black between clips, and sped-up silent video clips; issue 26-11-30-02 was closed on the way. One pass, no fix round: reviewer_low mergeable with nits only; no art critic (video tool, judged at P-REP-27).
MERGED 2195372 (920 unit, 19 smoke).
Update checklist: STATUS unchanged (summary still holds); status/maps.md clip edit bullet touched; issues: 26-11-30-02 closed by the branch, no new ones; PLAYTEST P-REP-27 added; KEYS unchanged (no bindings); MAP tools/clip_edit entry touched; plan deleted; worktree and branch removed; no journals.

### PLAN-scene-replay-route-agent

`scene_replay --route-agent <i>=<file>` flies a scene agent along a flag-run route through `followRoute`, so route runners and scripted agents share one recording; demo `demo_c_route_runner.sh`, and a new route smoke runs all three routes to a capture (three 100 s simulations added to `//:smoke`). One pass plus a closure-only test tightening (`-1=a` message pinned), which does not count as a fix round; reviewer mergeable with nits (a never-null raw pointer in `RouteAgentRun`, the bad-route-file messages documented only in the binary's file comment); no art critic (no new visuals; P-REP-30 checks the flight).
MERGED ca8a347 (920 unit, 20 smoke).
Update checklist: STATUS unchanged (summary still holds); status/network.md scripted replays bullet touched; issues none filed (nits only), none closed; PLAYTEST P-REP-30 added; KEYS unchanged (no bindings); MAP tools/scene_replay entry touched (route flag, demo_c, route dep, //routes:route_files); plan deleted; worktree and branch removed; no journals.

### PLAN-track-chase-pov

Camera tracks take `pov <id>` (any agent's first person) and a `chase` rig that rides an agent's newest round; the example track now plays on a new disc scene (`demo_a_disc.sh`), because a chaingun round crosses the plan's 6 m in under one tick and the plan's pose sat under the terrain. Two fix rounds, both on the example's data only (new scene and retargeted track; pose key moved to the explosion tick to remove a 3-frame snap to the spectator view); reviewer mergeable with nits (the key tick can be one tick late against the `\pre` wording); no art critic: I shot the capture outside the sandbox three times and judged the frames myself (`generated/capture/track-chase-pov-r2/`), the reviewer was not rerun on the data-only rounds.
MERGED a9c7d54 (920 unit, 20 smoke).
Update checklist: STATUS unchanged (summary still holds); status/network.md capture bullet touched (pov <id>, chase); issues none filed (nits only), none closed; PLAYTEST P-REP-28 added; KEYS unchanged (no bindings); MAP shell camera_track and scene_replay scenes touched; plan deleted; worktree and branch removed; no journals.

### PLAN-replay-pov-knowledge

In a replay file, a first-person camera (spectator follow or a track's `pov <id>`) draws enemies by that agent's side's knowledge; live views, kill-cams, highlights and every other camera still see all. Two fix rounds:
- Round 1 fixed three plan holes. The gate also caught live playback. Track `chase`/`pose` shots stayed filtered behind the camera override. A one-frame lag flashed full enemy info on the first POV frame, so the POV is now read after the camera step through a `FrameInputs::knowledge_for` callback (D4).
- Round 2 fixed a regression from round 1: live tracked tubes lost their knowledge.

Reviewer and art critic both mergeable. The critic judged three captures, including a POV switch between sides. Round 2 was not re-shot: it changed no replay rendering.
MERGED eb51e7b (920 unit, 20 smoke).
Update checklist: STATUS unchanged (summary still holds); status/presentation.md enemy-information bullet touched; issues none filed (nits only: two tautological asserts in one shell test, forward seek keeps knowledge by design), none closed; PLAYTEST P-REP-29 added (with a live tube and kill-cam check); KEYS unchanged (no bindings); MAP unchanged (no header added, moved or deleted); plan deleted; worktree and branch removed; no journals.

## Points of attention

- Plans written against a moving camera stack missed live playback. `replay_playback.active` is true for kill-cams and watching spectators, so "in a replay" needs `!live`. The planner should check `PlaybackView::live` whenever a plan says "replay".
- A track's camera override hides the spectator camera's state. Anything derived from "what the camera follows" must go through the track first (`knowledgePovAgent` now does).
- The art critic caught both shot defects in round 0 (track shots filtered, first-frame flash) that tests did not cover. A capture of a track exercises shell paths no unit test walks.
- Example data for capture tools (track-chase-pov) took two rounds of data fixes. A plan that ships an example should name a scene that is known to work.
- Pre-existing, from the art critic, not filed: in a replay first person, the HUD's "spectating" badge, score and clock stay on unless a HUD preset is used (`configs/pov.hud.cfg` exists for capture). Enemy bars and knowledge brackets in teal read as the viewer's team colour (medium confidence).
