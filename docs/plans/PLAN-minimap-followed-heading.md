# PLAN-minimap-followed-heading: a followed agent's minimap heading from its view yaw

Status: ready
Pair: low
Backlog source: docs/backlog/carry-remote-presentation.md (absorbs issue `nit-26-10-29-18-followed-remote-minimap-heading.md`, which this plan closes).
Concept sources: none (HUD correctness).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

When the player follows another agent (spectating), the minimap's heading tick on that agent's row points along its velocity. The code comments say "no view yaw for a remote rides the wire". That has not been true since the view yaw was replicated (`AgentLook::view_yaw`). This plan points the tick along the followed agent's view yaw, in both backends, and corrects the comments.

## Scope

- In:
  - `minimapViewerHeadingYaw` (`render/minimap_layout`);
  - its use in `Renderer3D::drawFrame` and `Renderer2D::drawFrame`;
  - the 3D FOV rays kept to the ego's own view;
  - three comments corrected;
  - closing the issue.
- Out: FOV rays for a followed agent, and any other minimap change.

## Current state

- `src/unbound/render/renderer3d_impl.cpp:657-668` sets `hud_for_layout.viewer_heading_yaw_override` to `s.look_heading_yaw` only while `playing && s.ego_has_body && !s.follow_active`, else nullopt. The comment and the ISSUE 26-10-29-18 link are at `:657-661`. `viewer_fov_deg` is set while the override has a value and the camera is not the side or fly view (`:665-668`).
- `src/unbound/render/renderer2d_impl.cpp:188` computes `ego_aims = playing && s.ego_has_body && !s.follow_active`. `:214-220` sets the override to the ego's aim yaw while `ego_aims`; the comment says "a followed remote has no aim direction to read".
- The `FrameScene` both backends read (`render/renderer_api.hpp:357-362`) has `follow_active` and `follow_state` (the followed agent's `PlayerState`, with `live.look.view_yaw` replicated).
- `HudState::viewer_heading_yaw_override` (`src/unbound/render/view_state.hpp:325-333`, target `:api`) has Doxygen saying that `nullopt` is "always true for a spectator following another agent, since no view yaw for a remote rides the wire".
- `minimapHeadingDirection` (`src/unbound/render/minimap_layout.hpp:105-121`, target `:minimap_layout`) uses the override on the viewer row, which is the follow target when following (`overview/overview.hpp:112`), as world yaw (0 = +x, toward +y).
- `yawFromQuantum(std::uint16_t)` (`unbound/common/angle.hpp:33`) is the inverse of the sim's `yawToQuantum(atan2(y, x))` (for example `physics_world.cpp:235`), so it gives that same world yaw.

## Design

New pure helper in `minimap_layout.hpp/.cpp`; the target gains the dep `//unbound/common:angle`. Both backends compute:

```cpp
std::optional<double> own = <today's override expression>;
std::optional<std::uint16_t> followed = (playing && s.follow_active)
    ? std::optional(s.follow_state.live.look.view_yaw) : std::nullopt;
hud_for_layout.viewer_heading_yaw_override = minimapViewerHeadingYaw(own, followed);
```

The 3D `viewer_fov_deg` condition tests `own.has_value()` instead of the override, so FOV rays stay on the ego's own view only. The two backend comments and the `HudState` Doxygen say the followed agent's replicated view yaw is used, and the ISSUE link goes.

### Public API sketch

`src/unbound/render/minimap_layout.hpp`:

```cpp
/// \brief The heading override for the minimap's viewer row (HudState::viewer_heading_yaw_override):
///   `own_heading_yaw` when it has a value (the ego itself is the viewer); otherwise
///   `yawFromQuantum(*followed_view_yaw)` (world yaw, as minimapHeadingDirection reads it) when
///   `followed_view_yaw` has a value (the viewer follows an agent: its replicated
///   AgentLook::view_yaw); otherwise nullopt (the row keeps its velocity heading). Pure.
[[nodiscard]] std::optional<double> minimapViewerHeadingYaw(
    std::optional<double> own_heading_yaw, std::optional<std::uint16_t> followed_view_yaw);
```

`src/unbound/render/view_state.hpp`, `viewer_heading_yaw_override`: replace "`nullopt` leaves that tick … since no view yaw for a remote rides the wire. Filled by each backend's `drawFrame` only while the local ego itself is the viewer …" with: "`nullopt` leaves that tick on the overview's own velocity-derived heading. Filled by each backend's `drawFrame` through `minimapViewerHeadingYaw`: while the local ego itself is the viewer, the 3D backend's mouselook yaw (`FrameScene::look_heading_yaw`) or the 2D backend's mouse-aim heading; while following another agent, that agent's replicated view yaw."

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/render/minimap_layout.hpp` | `//src/unbound/render:minimap_layout` | 15 |
| `src/unbound/render/view_state.hpp` | `//src/unbound/render:api` | 157 (Doxygen only) |

Size: 6 files (`minimap_layout.hpp/.cpp`, `src/unbound/render/BUILD.bazel`, `view_state.hpp`, `renderer3d_impl.cpp`, `renderer2d_impl.cpp`) plus the issue file; 1 module; about 20 to 30 coder turns.

### Derived data

None.

## Acceptance criteria

1. `minimapViewerHeadingYaw` exists as sketched; both backends set the override through it as in Design.
2. The 3D FOV rays need `own` set; with `follow_active`, `viewer_fov_deg` is nullopt.
3. The three comments no longer say a remote's view yaw is not on the wire.
4. `docs/issues/nit-26-10-29-18-followed-remote-minimap-heading.md` is deleted, and `grep -rn "26-10-29-18" src` is empty.
5. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

**`minimapViewerHeadingYaw`**
- Both set: returns own.
- Only own set: returns own.
- Only followed set: `yawFromQuantum` of it.
- Neither set: nullopt.
- Boundaries: followed 0 gives 0. Followed 16384 gives π/2, within 1e-9 of `std::numbers::pi / 2`. Followed 65535 is just below 2π.
- Through `minimapHeadingDirection`: followed 16384 gives a direction within 1e-9 of (0, 1), that is, world +y.

**Must not be tested:** the backends' frame code.

## Playtest steps

- Extend P-NET-30 (net-17), or run alone: machine A runs `./play --host` on `drop` with `bots = 4`. On B, join, die, and while dead follow a bot (the spectator follow key).
- Correct: the minimap tick on the followed bot's row points where the bot looks, also while it strafes sideways.
- Wrong: the tick points along the bot's movement while it strafes.

## Sequencing

1. Helper, BUILD dep, both backends, comments, issue file. Run `tools/run_tests.sh`, commit.

Disjoint from every queued netcode plan.

## Open questions

None.

## Ready checklist (planner)

- [x] `\brief` for the new function; no preconditions.
- [x] Numbers: angle units from `angle.hpp`.
- [x] "Current state" cited from the files read for this plan.
- [x] No premises needing a probe; the yaw convention is checked against `yawToQuantum(atan2(y, x))` in the sim.
- [x] Issue exists; no "with tests" in coder steps.
- [x] New edge `render:minimap_layout -> common:angle` (`render -> common` allowed).
- [x] Blast radius filled in; small.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
