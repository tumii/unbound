# PLAN-grapple-aim-follow: the grapple aim help for the agent followed in first person

Status: ready
Pair: low
Backlog source: docs/issues/low-26-12-13-09-grapple-aim-help-not-in-replays.md (no backlog draft; the issue is the request)
Concept sources: none (presentation of an existing aid; no CSV row touched)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A replay or spectator camera that follows an agent in first person shows that agent's grapple aim help (the predicted hook flight, the hit orb or the red "would not attach" X) exactly as the agent saw it in live play.
Video 08's point 4 (`c4_pov`) needs it: the lesson's "with visual guidance" beat and the beside-versus-on contrast are empty without it (`PLAN-advent-08-asm.md` waits for this fix and a `c4_pov` re-shot).

## Scope

- In:
  - `PreviewOverlayCache::update` builds `grapple_aim` for the agent a spectator camera follows in first person, from that agent's replicated state and replicated aim point, instead of the ego's.
  - `main.cpp` tells the cache whom the camera follows in first person, with the crosshair's own owner rule (`crosshairOwner`, the one shared predicate).
  - The 3D renderer draws the red X for any `grapple_aim` without an orb (not only with an ego body), and starts the followed agent's aim line at that agent's drawn launcher front.
  - Close issue 26-12-13-09 (file and every link).
- Out:
  - A third-person follow (developer's decision: first person only, the crosshair's rule; `c4_tp` stays as it is).
  - The `c4_pov` re-shot and its `SCENES.md` still verdicts (step 3 of `PLAN-advent-08-asm.md`).
  - `buildPreviewOverlays` (the scene viewer's path) stays ego-only.
  - The X's colour and the first-person line entry (ISSUE 26-11-30-12), the aim aids' art (ISSUE 26-09-28-04).
  - Follow-up for the developer: a networked spectator (and the kill-cam from network snapshots) has no `look.aim_target` for other agents (public form), so its followed-agent aim help uses the view ray and can show an orb where the player saw an X. Sending the aim point in the public form is a wire change and a separate decision.

## Current state

- `src/unbound/app/preview_overlays.hpp`: `PreviewFrame` (one play frame's request: tick, map, constraint, `ego_has_body`, `ego`, `others`, deployables, flags, `held`, `show_path`, presentation, knowledge). `PreviewOverlayCache::update` sets `grapple_aim` iff `frame.ego_has_body`, `frame.ego.live.arm.item == ArmItem::k_grapple` and `frame.ego.live.arm.charge_ns > 0`, through the internal `buildGrappleAimPart(inputs)` (`preview_overlays.cpp`), which calls `previewGrappleAim(*world, *map, inputs.ego, inputs.held.aim_target)` and returns nullopt without `inputs.ego_has_body`. The issue's link `// ISSUE 26-12-13-09 ...` sits above `buildPreviewOverlays`' Doxygen.
- `src/unbound/preview/grapple_aim.hpp`: `previewGrappleAim(world, map, ego, held_aim_target)`; `\pre ego is in world.agents or is the ego of a preview world built by previewWorld`; nullopt unless the agent charges a grapple. Aim target = `effectiveAimTarget(ego, held_aim_target)` (`unbound/kinematics/weapon_pose.hpp`: the given point, else 1 km along the eye's view).
- `unbound/state/agent.hpp` `AgentLook::aim_target`: this tick's `PlayerControls::aim_target`, copied verbatim by the step (`physics_world.cpp:717`), so `previewGrappleAim(world, map, a, a.live.look.aim_target)` is the launch the sim made from `a`'s input (`world_step.cpp` `decidingAimTarget`).
- Replays keep it: `replay/recorder.cpp` writes `k_full | k_loadouts | k_presentation`, no `k_per_viewer`. Network snapshots (`server/game_host.cpp:87`, `k_per_viewer`) send other agents in the public form, which drops `look.aim_target` (`sync/serialization.hpp`), so a live spectator gets the view-ray fallback. `arm.charge_ns` is in both forms (`serialization.cpp:689`).
- `src/unbound/app/main.cpp` (~2311-2350): fills `PreviewFrame` from the shell's output (`ego_has_body = out.frame.ego_in_world`, `ego = snapshot`, `others = &bots`), calls `preview_cache.update(preview_frame, scene, shell.palette)`, then `scene.grapple_aim = previews.grapple_aim` (`assembleOverlays` passes it through, `world_overlays.hpp`). `scene` is the `FrameScene` of `buildAssembledScene`; main already calls `crosshairOwner(scene)` there.
- `src/unbound/app/ballistic_tilt.hpp` `crosshairOwner(scene)`: with `scene.follow_active`, the followed agent when `scene.follow_first_person`, else nullopt; without a follow, the ego when `scene.ego_has_body`, else nullopt.
- Replay follow: `shell/cameras.cpp` (~514) follows the replay's viewer with `FollowView::k_first` unless `replay_follow_third`; the followed agent is one of `bots` (`shell/frame_assembly.cpp` `followed`, `scene.follow_state = *followed`; "never set while the ego has a body", `renderer_api.hpp`). A camera track's `pov` key returns no shot, so the follow camera stays in first person; any other shot sets `follow_first_person = false` (`shell/shell.cpp` ~836).
- `src/unbound/render/renderer3d_impl.cpp`:
  - ~697, inside the `!clean_picture && !overlays_hidden && playing` block: the X is drawn only `if (s.ego_has_body && s.grapple_aim.has_value() && !s.grapple_aim->orb.has_value() && path_mm.size() >= 2)`.
  - ~2147: the aim line starts at `path_mm[0]`, moved to `render::grappleLauncherFront(s.ego, s.ego_presentation, ego_aim, frame_tick, ego_motion)` when `s.ego_has_body && s.ego.live.arm.item == ArmItem::k_grapple`. `subject` (`render::firstPersonSubject`), `agentAim(s, agent)`, `agentMotion(s, subject, agent)` and `isFollowedSubject(subject, s, agent)` are in scope; the followed agent is drawn from its `s.agents` entry (`RenderAgent::state`, `::presentation`).
- `src/unbound/render/renderer_api.hpp` ~504: `grapple_aim`'s comment says "while the ego charges a grapple".
- Issue links: `src/unbound/app/preview_overlays.hpp:85`, `tools/capture/advent/08/SCENES.md:364`, `docs/PLAYTEST.md` P-REP-80 (~2078).

## Design

The cache gets one new input, the first-person follow target; with it set, the grapple aim help is that agent's, built by the same internal helper with the agent's replicated aim point standing in for the held one.
No sim, wire, thread or map change; no new dependency edge.

1. `PreviewFrame` gains `std::optional<std::uint64_t> first_person_follow` (default nullopt: today's behaviour, so the bench in `tools/bench/client_frame_work.hpp` and every existing test are unchanged).
2. `PreviewOverlayCache::update`: with `first_person_follow` set, the subject is the first agent of `previewWorld(frame).agents` with that id; `grapple_aim` is built iff such an agent exists and charges a grapple (`live.arm.item == k_grapple`, `live.arm.charge_ns > 0`), as `buildGrappleAimPart` with `ego = subject`, `ego_has_body = true`, `held.aim_target = subject.live.look.aim_target`. The ego's own charge then never shows. Without it: unchanged. `beam`, `lasered_agent`, the path and the counters ignore the field. Refactor `buildGrappleAimPart` in the `.cpp` to take `(WorldState const&, GameMap const&, PlayerState const& subject, std::optional<Vec3Point<ExactLength>> aim_target)` so both paths share it.
3. `main.cpp`, where it fills `preview_frame`: `if (scene.follow_active) preview_frame.first_person_follow = unbound::app::crosshairOwner(scene);` (crosshairOwner gives the followed id in first person and nullopt in third person while a follow is active).
4. Renderer, `renderer3d_impl.cpp`:
   - The X: drop `s.ego_has_body &&` from its condition (the producer already decides whose help exists).
   - The line start: when `subject == render::FirstPersonSubject::k_followed`, the `s.agents` entry `a` with `isFollowedSubject(subject, s, a.state)` exists and `a.state.live.arm.item == ArmItem::k_grapple`: `start_mm = render::grappleLauncherFront(a.state, a.presentation, agentAim(s, a.state), frame_tick, agentMotion(s, subject, a.state))` (the hand the followed agent's own rope uses); else the ego rule as today; else `path_mm[0]`.
   - `renderer_api.hpp`'s `grapple_aim` comment: "while the ego, or the agent a spectator camera follows in first person, charges a grapple".
5. Delete `docs/issues/low-26-12-13-09-grapple-aim-help-not-in-replays.md` and its links: the `// ISSUE 26-12-13-09 ...` comment in `preview_overlays.hpp`; in `SCENES.md:364` the cell text `no aim help (fallback 1, ISSUE 26-12-13-09)` becomes `no aim help (fallback 1)` (still true of the clips on disk until the re-shot); in `PLAYTEST.md` P-REP-80 delete ` (no aim line shows in replays, ISSUE 26-12-13-09)`.

A live (networked) spectator following another player gets the view-ray aim point (public form, no `aim_target`), so its help can differ from the player's own; replays and local sessions carry the exact point. That this matters is measured: in the s4 recording at 300 and 600 ms the replicated point gives `k_miss` while the view-ray fallback gives `k_attached` (`probes/replay-grapple-aim-1/`), so the replicated point is required, never the fallback, whenever it is present. The networked-spectator gap is a follow-up (below). Spectators already see the followed player's crosshair tilt the same way (`crosshairOwner`); no new information is exposed beyond the follow camera's view.

### Public API sketch

```cpp
struct PreviewFrame {
    // ... existing fields unchanged ...
    /// The agent a spectator camera follows in first person this frame, or nullopt for none:
    ///   main.cpp passes `crosshairOwner(scene)` (app/ballistic_tilt.hpp) while
    ///   `scene.follow_active`, nullopt otherwise. When set, `grapple_aim` is this agent's instead
    ///   of the ego's (PreviewOverlayCache, `grapple_aim`).
    std::optional<std::uint64_t> first_person_follow;
};
```

`PreviewOverlayCache`'s class `\detail`, the `grapple_aim` bullet, replaced by:

```cpp
///   - `grapple_aim`, every call:
///     - `frame.first_person_follow` empty: as `buildPreviewOverlays` computes it for
///       {world = previewWorld(frame), ego, ego_has_body, held} (shown iff ego_has_body and the
///       ego charges a grapple).
///     - `frame.first_person_follow` set: with `f` the first agent of
///       `previewWorld(frame).agents` whose `spawn.agent_id` equals it, `buildPreviewOverlays`'
///       `grapple_aim` for {world = previewWorld(frame), ego = f, ego_has_body = true, held =
///       default controls with `aim_target = f.live.look.aim_target`} (so its `previewGrappleAim`
///       aims at `effectiveAimTarget(f, f.live.look.aim_target)`, the point the sim launches
///       toward); empty when no agent has that id or `f` is not charging a grapple
///       (`live.arm.item != ArmItem::k_grapple` or `live.arm.charge_ns <= 0`). Independent of
///       `frame.ego_has_body`, the ego's own arm and `frame.held`.
///   `first_person_follow` changes nothing else: beam, lasered agent, path, `pathBuilds()` and
///   `laserCasts()` are as with it empty.
```

`buildPreviewOverlays`: Doxygen unchanged; only the `// ISSUE 26-12-13-09` comment above it goes.

### Blast radius

| Header / file | Target | rdeps |
|---|---|---|
| `app/preview_overlays.hpp` | `//src/unbound/app:preview_overlays` | 26 |
| `app/main.cpp` | `//src/unbound/app:main` (binary) | 9 |
| `render/renderer3d_impl.cpp` | `//src/unbound/render:backend_3d` | 17 |
| `render/renderer_api.hpp` (comment only) | `//src/unbound/render:api` | 281 |

`renderer_api.hpp` is included by most of the tree; its one-line comment edit is the last step of its own, so every earlier step builds against an unchanged header.
Size: 5 source files plus the issue file, `SCENES.md` and `PLAYTEST.md`; modules app and render; about 30 coder turns.

### Derived data

None: no sim state, snapshot version, kernel hash, map, layout or hold table changes.
The `c4_pov` clip and `SCENES.md`'s still verdicts for it go stale only in the sense that the re-shot will now show the aim help; that re-shot is `PLAN-advent-08-asm.md` step 3, out of scope.

## Acceptance criteria

- `PreviewFrame::first_person_follow` exists with the Doxygen above; `PreviewOverlayCache`'s `\detail` carries the replaced `grapple_aim` bullet.
- `preview_overlays_test` passes with cases for every class of the test contract below.
- `main.cpp` sets `preview_frame.first_person_follow` from `crosshairOwner(scene)` only while `scene.follow_active`, and from nowhere else.
- In `renderer3d_impl.cpp` the X's condition no longer reads `s.ego_has_body`; the aim line's start uses `grappleLauncherFront` of the followed agent's `s.agents` entry under the rule of Design 4.
- `docs/issues/low-26-12-13-09-grapple-aim-help-not-in-replays.md` is deleted and `grep -rn '26-12-13-09' src tools docs/PLAYTEST.md` finds nothing; `python3 scripts/check_docs_refs.py --check` passes.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.
- Premise, measured (probe `probes/replay-grapple-aim-1/`, BASE `05f18af`): in the s4 recording (`grapple.sh`'s scene, followed agent 0), `previewGrappleAim(world, map, a, a.live.look.aim_target)` gives `k_miss` at recording 300 and 600 ms (the X) and `k_attached` at 1100, 1500 and 1990 ms (the orb), with the arm item grapple and `charge_ns > 0` at every one of them and `aim_target` replicated; at 2600 ms the hook is attached (phase 2, matching SCENES.md's attach at 2510) and the preview is empty. So the issue's done-when (X at raw 600, line into the orb at raw 1500, with no speed change before recording 2600) follows from this plan; it is judged on the re-shot `c4_pov` in `PLAN-advent-08-asm.md` step 3.

## Test contract

`PreviewOverlayCache::update` (tester, `src/unbound/app/preview_overlays_test.cc`, public header only). Build worlds where an agent charges a grapple by setting `live.arm.item = ArmItem::k_grapple` and `live.arm.charge_ns > 0` on a state the existing tests' helpers produce.

- Follow set, the followed agent (in `others`) charges a grapple, ego without body: `grapple_aim` equals `buildPreviewOverlays(inputs).grapple_aim` for inputs {world = previewWorld(frame), map, constraint, ego = followed, ego_has_body = true, held.aim_target = followed.live.look.aim_target}. Once with `aim_target` set, once empty (the view-ray fallback).
- Follow set, the followed agent charges; the ego has a body and also charges with a different aim: the result is the followed agent's (compare as above), not the ego's.
- Follow set, the followed agent does not charge (item not grapple; item grapple with `charge_ns == 0`), the ego with body charges: `grapple_aim` empty.
- Follow set to an id no agent has: `grapple_aim` empty.
- Follow empty: `grapple_aim` as today (the existing "answers what buildPreviewOverlays would" relation keeps holding).
- Follow set vs empty on one frame: `beam`, `lasered_agent`, `tubes`, `pathBuilds()` and `laserCasts()` are equal.
- Do not test: path point counts, orb radius values, the colour literal, which outcome a hand-built world gives beyond the equality relation.
- Smoke (by relation, not render): a frame whose `others` holds the followed agent charging, with `first_person_follow` its id and `ego_has_body = false`, gives a `grapple_aim` with at least two path points whose `path_mm.front()` is `previewGrappleAim(...)->origin` in mm.

The renderer edits and the `main.cpp` wiring have no unit seam; the reviewer checks them against Design 3-4, and P-REP-83 and the asm plan's re-shot check them on screen.

## Playtest steps

- P-REP-83 Grapple aim help in a first-person replay follow (`./play`, local session on ubd_tutorial, light suit with the grapple arm; record a replay; then `./play --replay <file>`, following yourself in first person):
  - Correct: while the arm key is held the same red aim line shows as it did live, starting at the drawn launcher; aimed at a wall or an orb that holds, the line is solid and ends in an orb; aimed at nothing the hook can hold, the line is translucent with a red X at its end. In a third-person follow no line shows.
  - Wrong: no line in the first-person follow; the line starts away from the launcher (at the body's centre or the eye) and jumps when the hook leaves; an X and an orb at once.

Supersedes: the parenthetical of P-REP-80 about the missing aim line (deleted by the coder with the issue link; the orchestrator rewrites P-REP-80 after the asm plan's re-shot).

## Sequencing

1. `preview_overlays.hpp/.cpp`: the `PreviewFrame` field, the `update` rule and its Doxygen, the shared helper; delete the issue comment. Builds alone (the field defaults to today's behaviour).
2. `main.cpp`: set `first_person_follow`.
3. `renderer3d_impl.cpp`: the X condition and the followed line start.
4. Issue closure: delete the issue file; edit `SCENES.md:364` and P-REP-80 in `PLAYTEST.md` as in Design 5.
5. `renderer_api.hpp`: the comment of `grapple_aim` (Design 4).

Disjoint from the advent 08 plans' files except `SCENES.md` and `PLAYTEST.md` (one line each); it must land before `PLAN-advent-08-asm.md`'s re-shot.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result with a passed sanity line; derived data is listed (`replay-grapple-aim-1`, BASE `05f18af`: attach phase at 2600 and the F-badge charge span reproduce SCENES.md; the trace line is present).
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist (P-REP-81 and -82 are taken by the coda and asm plans); no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
