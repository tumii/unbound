# PLAN-launch-view-on-join: the configured view applies once a joined session allows it

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-12-16.md ("First time joining results in external camera (even if 1st should be default) => needs to press C")
Concept sources: none (client presentation).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A player whose `view_mode` is `first` (the shipped default) or `third` gets that view on joining a server, without pressing C. Today a joining client stays in the side (slice chase) view on every server that allows the slice view.

## Scope

- In: a pending launch view in `CameraState` applied by `beginCameraFrame` as soon as the session gives a free heading; the startup block in `app/main.cpp` replaced by that rule; the stale `view_mode` comment in `config/game_config.hpp`.
- Out: any change to the forced-mouselook policy (`shell/view_policy.hpp`), the spectator cameras, the side view itself.

## Current state

- `app/main.cpp` (about lines 1370-1394): before the frame loop, `view_mode = first|third` enters mouselook only when `renderer->supportsMouselook()` and `shell::sessionFreeHeading(shell.cameras, shell_session)`; its comment: "A joining client may not know the session's clamp yet ...; it stays in side view and the player presses the toggle once connected."
- `shell/cameras.cpp` `sessionFreeHeading`: a joined client is free only once `state.client_session_unclamped` (copied from `view.session.unclamped` at the top of `beginCameraFrame`) is true.
- `beginCameraFrame` enters mouselook later only when `app::forcesMouselook(policy)` holds: networked, unclamped and `!view.session.slice_view_allowed` (`shell/view_policy.hpp`).
- `makeCameraState`: `last_mouselook_view = config.view_mode == "first" ? 0 : launch_port`.
- Probe `probes/funnel-camera-fov-1/` (BASE `e553d1e7d`): a `k_joined_client` shell with `view_mode = first`, an unclamped session and a body after 1 s ends in `view=side` (`last_mouselook_view=0`) when the slice view is allowed (J1), and in `view=first` when it is forbidden (J2). This is the reported bug.
- `config/game_config.hpp` `view_mode` comment still says third/first "additionally require render_mode = 3d AND local (non-networked) play", which J2 already contradicts.

## Design

Module `//src/unbound/shell:cameras` (cameras.hpp, cameras.cpp), `app/main.cpp`, one comment in `config/game_config.hpp`. No new edge.

- `CameraState` gains `bool launch_view_pending = false;`. `makeCameraState` sets it to `config.view_mode == "first" || config.view_mode == "third"`.
- `beginCameraFrame`, right after `client_session_unclamped` is copied and before the forced-mouselook check:
  - `state.view_mode != k_side` -> `launch_view_pending = false` (the view is already a mouselook view).
  - else, when `launch_view_pending && !state.spectating && !state.pending_backend_swap && sessionFreeHeading(state, session)`: clear `launch_view_pending`; if `context.supports_mouselook` return `enterMouselook(state, state.last_mouselook_view, context, session, ids, requests)`; otherwise print `[view] view_mode = first/third needs render_mode = 3d -- staying in side view` and fall through. No hot swap: a 2D build stays 2D, as today.
- `applyCameraCommands`: any `ToggleView`, `SelectView` or `SideView` clears `launch_view_pending` (the player's own choice wins).
- `app/main.cpp`: delete the startup block; the shell's first frame applies the same rule (local play and a listen host are free from frame 1; a client once the session announcement arrives).
- `config/game_config.hpp` `view_mode` comment: "third"/"first" need `render_mode = 3d`; in a joined session they apply once the server announces a free heading; a clamped session stays in the side view.

### Public API sketch

```cpp
struct CameraState {
    // ... existing fields ...
    /// The configured launch view (view_mode "first" or "third") has not been applied yet:
    /// beginCameraFrame enters it once the session gives a free heading.
    bool launch_view_pending = false;
};

/// makeCameraState \detail addition:
///   launch_view_pending is true when config.view_mode is "first" or "third".

/// beginCameraFrame \detail addition (before the forced-mouselook rule):
///   A view other than k_side clears launch_view_pending. In k_side, with launch_view_pending,
///   not spectating, no pending backend swap and sessionFreeHeading(state, session) (for a
///   joined client: view.session.unclamped of this frame): launch_view_pending clears; with
///   context.supports_mouselook it returns enterMouselook(last_mouselook_view) (k_first for
///   "first", the first enabled third port for "third"); without it the view stays k_side and
///   nothing is swapped. Otherwise the flag stays set for a later frame.

/// applyCameraCommands \detail addition:
///   A ToggleView, SelectView or SideView command clears launch_view_pending.
```

### Blast radius

`//src/unbound/shell:cameras`: 28 dependents. `config/game_config.hpp` is in `//src/unbound/config:config` (140 dependents): a comment-only edit, its own last step. Changed files: cameras.hpp, cameras.cpp, app/main.cpp, game_config.hpp. About 25 coder turns.

### Derived data

None.

## Acceptance criteria

- A `k_joined_client` shell with `view_mode = first`, `view.session.unclamped = true`, `slice_view_allowed = true` is in `ViewMode::k_first` from the first frame that sees the unclamped session (J1 of the probe flips from side to first).
- The same with `view_mode = third` ends in `k_third` with the first enabled port.
- `view_mode = side` stays `k_side`.
- A clamped session (`unclamped = false`) stays `k_side`; when a later view unclamps it, the launch view applies then.
- A C press (ToggleView) before the session unclamps cancels the pending launch view.
- `supports_mouselook = false` (2D build) never swaps backends and stays `k_side`.
- Local play with `view_mode = first` starts in first person as before (now on frame 1 instead of before it).
- `app/main.cpp` no longer calls `enterMouselook` at startup.

## Test contract

`beginCameraFrame` / `stepShell`:
- Classes: view_mode first / third / side; session clamped then unclamped; spectating (no change until it ends); `supports_mouselook` false; a ToggleView/SelectView/SideView before the unclamp; a forced session (slice view forbidden; result first, pending cleared).
- Smoke: the probe's J1 scenario (joined client, `view_mode = first`, unclamped, slice view allowed, bodiless 1 s then a body) ends in `k_first`, and the constraint request `enterMouselook` issues is absent for a joined client (it publishes none).
- Do not test: the printed line's wording.

## Playtest steps

None: the stepShell tests cover the flow. P-NET steps that join a server already start from first person.

## Sequencing

1. `cameras.hpp/.cpp`: field, `makeCameraState`, `beginCameraFrame`, `applyCameraCommands`, Doxygen. Build `//src/unbound/shell/...`.
2. `app/main.cpp`: delete the startup block. Build `//src/unbound/app:main`.
3. `config/game_config.hpp`: the `view_mode` comment. Build `//...`.

Parallel with `PLAN-respawn-arrival-fallback` (disjoint files). Not in parallel with `PLAN-frame-pacing-vsync` (both touch `app/main.cpp`).

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch Doxygen complete.
- [x] No new numbers.
- [x] Current state cited from code and probe J1/J2.
- [x] Probe carried (BASE `e553d1e7d`, sanity held).
- [x] No playtest step.
- [x] No new dependency edge.
- [x] Blast radius filled in; the 140-dependent header edit is its own last step.
- [x] Simulation untouched.
- [x] Criteria cover the scope; open questions empty.
