# Plan: first/third-person view — yaw-driven heading

Proposed, phased. The successor to [PLAN-3d-render.md](PLAN-3d-render.md)'s
"full-plane (off-slice) movement — its own plan" deferral; starts only after
that plan's Phase 4 closes. Unlike the render plan, **this plan deliberately
opens the sim** — its ground rules replace "the sim is frozen" with "the sim
changes exactly where a phase says so, test-covered, both modes preserved."

## The idea (user's framing, 2026-07-17)

In first/third person, **the slice is determined by the ego's yaw
(mouselook)**. Today the slice is a fixed vertical plane chosen at respawn;
the ego is clamped to it and moves 1D along it. With mouselook, the movement
direction becomes the ego's *heading*, re-oriented continuously by the mouse.

Implementation honesty: once the heading rotates per-tick, the hard plane
clamp stops meaning anything — what remains is **heading-relative movement
input on top of the existing full-3D physics** (positions, velocities,
collisions are already 3D `Vec3`; only the input and the clamp are 1D today).
Momentum stays WORLD-space: turning the mouse re-aims your thrust, it does
not rotate your velocity — that is the Tribes feel and it falls out naturally
from removing the clamp rather than rotating it.

**Both modes stay supported.** The 2D renderer and the current 3D side-chase
view keep the fixed-slice sim exactly as-is (the 2D mode is permanent — see
PLAN-3d-render Phase 4). Free-heading is a new *sim-level session mode*, not
a render option.

## Design decisions (fixed unless the user overrules)

- **`view_mode = side | third | first` is CLIENT presentation, switchable
  mid-life** (user, 2026-07-17). **Z** (default bind, rebindable like the
  other keys) toggles `third ↔ first` at any time during a player's life;
  `side ↔ third/first` switches live too — no respawn, no sim involvement.
  Runtime `2d ↔ side` (a render-*backend* swap, SDL_Renderer ↔ SDL_GPU on a
  live window) *should* eventually work as well but needs backend
  teardown/re-init — deferred to its own later item, not load-bearing here.
- **Clamp authority replaces "server picks the mode"** (user, 2026-07-17).
  The slice clamp is **session** state, independent of view mode: in
  networked play the **server decides** whether the session is clamped and
  supplies the plane (the shared slice / y-coordinate); a clamped client
  clamps movement regardless of view — in `third`/`first` the camera still
  works, but **heading changes are disallowed** (movement heading stays the
  slice direction). **Default is unclamped**; then the client's view decides:
  `side` (and 2D) keep today's locally-chosen fixed slice, `third`/`first`
  get free heading.
- **Input carries the heading.** `PlayerInputState` gains `view_yaw` and
  `view_pitch`, quantized (uint16 turns — 1/65536 of a full circle) at the
  tick boundary like all input; the sim consumes the quantized value only
  (determinism doctrine: same binary + same inputs → same result;
  cross-machine bit-determinism stays a non-goal).
- **Aim stays a world point.** The sim keeps consuming `aim_world_position`;
  in `third`/`first` the app computes it as the crosshair ray (screen center
  through the view camera) intersected with terrain (`heightfield_pick`) or,
  on miss, a far point along the ray. No sim-side aiming change.
- **Movement mapping (free-heading):** W/S = accel along horizontal heading
  (cos yaw, sin yaw); A/D = strafe (heading rotated ∓90°); ski/jet unchanged.
  The existing slice-mode bindings keep their current meaning in `side` mode.
- **Camera pitch is view/aim only** — it never tilts the thrust direction
  (jets are the vertical channel, as today).

## Phases — each ships alone, gated like the render plan

**Phase 0 — input plumbing. DONE.** Quantized `view_yaw`/`view_pitch` in
`PlayerInputState` (core/angle.hpp helpers, uint16 turns), wire format v2.

**Phase 1 — free-heading sim mode. DONE.** `MovementConstraint`
(physics/movement_constraint.hpp): clamped-to-plane (default, byte-identical
old behavior) or unclamped (accel from view_yaw, W/S + A/D strafe,
omnidirectional ski, no plane clamp, momentum world-space); `move_forward/
back` inputs bound to W/S; replay-tested in both modes. Unclamped reachable
only from tests until Phase 2.

**Phase 2 — third-person camera + mouselook (local play).** Relative mouse
mode while playing (cursor-based aiming retires in this mode); camera behind
ego along −heading with height/dolly (reuses chase-camera machinery), pitch
from mouse; center crosshair (HUD); aim point = crosshair ray → terrain/far
point. Live `side ↔ third` switching (no respawn; camera may snap, any
smoothing presentation-only). Smoothing, if any, presentation-only.
*Constraint plumbing (approved 2026-07-18 after implementation analysis):*
the live toggle needs a small sanctioned seam through the session layer —
`GameServer::setConstraint()` (one-line mutator), a latest-wins
`SnapshotBuffer<MovementConstraint>` channel into `runPhysicsThread` applied
each loop (the established `RespawnRequest` pattern), `makeWorld`/respawn
preserving the current constraint, and a sticky constraint override on
`GameClient` re-applied after every `applySnapshot`/replay — the last point
deliberately pre-pays part of Phase 4's landmine, because local play runs the
predicted-client path and would otherwise silently re-clamp every snapshot.
**Playtest gate: the Tribes feel** — ski/jet rhythm with mouselook steering.

**Phase 3 — first person + Z toggle.** Eye-height camera (from the suit
capsule top, minus a k_ offset), hide the ego capsule/trail/nameplate in this
mode, verify shot origin vs eye so projectiles don't visibly spawn offset.
**Z** (default bind, via the config bindings system) toggles `first ↔ third`
mid-life. Playtest gate.

**Phase 4 — networked unclamped sessions. DONE.** The server owns the session
clamp (`server_clamp = none | y0`, default `none`/unclamped) and announces it
via `k_session_info` (its own message — a snapshot still omits
`WorldState::constraint`), at join and on the roster cadence so late joiners and
reconnects converge. The client feeds it to `GameClient::setConstraintOverride`
(re-applied after every `applySnapshot`, so a snapshot can't silently re-clamp)
and gates its third/first toggles on it: a clamped session locks the heading
(toggles blocked with a printed reason), an unclamped one lets each client's view
decide. Unclamped networked respawn keeps the picked point (direction click =
initial heading); a side/2D client on an unclamped server keeps its
slice-direction heading with no hard plane clamp. Bots keep their default
no-input step in either mode. Two-machine playtest gate remains for the user.

**Later / out of scope:** camera-terrain collision (ISSUES.md entry —
becomes acute in third person), weapon viewmodels/arms, per-agent mixed
modes, strafe-jet balance tuning (user hand-tunes constants as always).

## Risks

- **Feel regression is the whole game.** Phases 2/3 gate on playtests; every
  smoothing/lag term stays presentation-only so the sim never depends on it.
- **Aim semantics change** in third/first (crosshair ray, not cursor point):
  document in-plan, expect an adjustment period; `side` mode remains for
  direct comparison.
- **Replay/netcode compatibility:** Phase 0 changes the input wire format —
  version-bump the protocol constant and regenerate any pinned test vectors.
- Ground-hug/ski math near steep slopes with free heading may surface tuning
  gaps the 1D slice hid; log to ISSUES.md rather than balance-tune mid-plan.

## Touch list

Phase 2/3: `app/main.cpp`, `render/hud.*` (crosshair), `config/game_config.*`,
plus the sanctioned session seam (session.{hpp,cpp}, `GameServer::
setConstraint`, `GameClient` sticky constraint — see Phase 2 note). Phase 4:
`server/game_host.*`, `net`/protocol version, `app/session.cpp`.
