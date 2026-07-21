# Analysis: Bazel target-cut review

**This is an analysis note, not a living plan.** It is a one-shot snapshot of the
`src/fpsz/` Bazel dependency graph against the "standalone, swappable
physics / input / render / net; data separated from algorithm" goal (ISSUES.md
"Refactor gates" → "Bazel target-cut review"). It records no forward path and is
not subject to the `docs/PLAN-*` living-plan rules; nothing here is committed
until the user picks moves from it. Cross-references
`docs/ANALYSIS-mpunits-expansion.md` for the typing-side of the same gate.
Snapshot date: 2026-07-21.

Method: read every `BUILD.bazel` under `src/fpsz/`, then reconciled the declared
`cc_library` deps against the actual `#include` graph of the **library sources
only** (test/`*_main` sources excluded, since a test naming `game_server` from
`net/` is not a library edge). App internal file layout (`main.cpp` mid-refactor)
is ignored; only the dependency **edges** it creates are considered — those are
stable regardless of how `app/` splits internally.

## 1. Current dependency graph (library sources only)

Grouped by layer, `target → {deps}`. Leaf = no intra-`fpsz` deps.

**L0 — leaf data / neutral:**

| Target | Deps |
|---|---|
| `core` | `@mp-units` |
| `util` | — |
| `config` | — |
| `world` | — |
| `sync` (`snapshot_buffer`) | — |
| `sync:byte_delta` | — |
| `net` (transport: `channel`/`loopback`/`udp`/`websocket`) | — |
| `audio:sound` | — |

**L1 — algorithm / data-consumers (name L0 data, add behavior):**

| Target | Deps |
|---|---|
| `physics` | `core`, `world` |
| `input` | `core`, `physics`, `sdl3` |
| `render` | `physics`, `world`, `sdl3`, `@imgui` |
| `render3d:*` (terrain/entity/structure/star/camera3d/primitives/mesh/pick) | `world`, `sdl3`, shader targets — **no physics** |
| `sync:serialization` | `physics` |
| `sync:state_history` | `physics` |
| `sync:latched_input_buffer` | `physics` |
| `net:messages` | `physics`, `sync:serialization` |
| `client:snapshot_interpolator` | `core`, `physics` |
| `audio:sound_player` | `audio:sound`, `sdl3` |

**L2 — sim orchestration (run the kernel):**

| Target | Deps |
|---|---|
| `server:game_server` | `physics`, `sync:serialization`, `sync:state_history`, `world` |
| `server:game_host` | `game_server`, `core`, `net`, `net:messages`, `physics`, `sync:byte_delta`, `world` |
| `client:game_client` | `physics`, `world` |

**L3 — integration:**

| Target | Deps |
|---|---|
| `serve` | `config`, `net`, `net:messages` |
| `app:projectile_tracer` | `render3d:camera3d` |
| `app:session` | `audio:sound`, `client:game_client`, `client:snapshot_interpolator`, `core`, `net`, `net:messages`, `physics`, **`render`**, `server:game_host`, `server:game_server`, `sync*`, `world` |
| `app:main` (binary) | everything above + `config`, `input`, `serve`, `render3d:*`, `sdl3`, `@imgui` |
| `server:server` (binary) | `game_server`, `core`, `physics`, `world` |

**Good structure already in place** (do not disturb):
- `net` transport (`Channel`/sockets) is game-agnostic; the wire protocol that
  knows `WorldState` is a **separate** `net:messages` target. Clean seam.
- `sync` is already split into a dependency-free generic buffer + delta codec vs.
  the physics-aware `serialization`/`state_history`/`latched_input_buffer`.
- `server:game_server` / `client:game_client` are headless (no SDL/render) — the
  proof the same `stepWorld` runs on both ends.
- `render3d:*` is **physics-free**: `main.cpp` bridges typed sim state into the
  plain meshes/camera math the GPU targets consume. This is the model the rest
  should follow.

## 2. Violations found

### V1 — `physics` is a monolith: data and algorithm share one target (PRIMARY)

`physics` is a single `cc_library` bundling **pure data** headers (`state.hpp`,
`world_state.hpp`, `constants.hpp`, `suit.hpp`, `weapon.hpp`, `volume.hpp`,
`slot.hpp`, `entity.hpp`, `events.hpp`, `projectile_kind.hpp`,
`movement_constraint.hpp`, and the constexpr projectile/suit dimension tables)
**with** the deterministic **algorithm** translation units (`collision.cpp`,
`movement.cpp`, `world_step.cpp`, `physics_world.cpp`, `projectile.cpp`,
`explosion.cpp`, `surface_contact.cpp`, `entity.cpp`).

Consequence: every consumer that only needs to **name** the data must link the
entire simulation kernel. Concretely, all of these depend on the full `physics`
target while (verified from their sources) referencing only data types, never
`stepWorld`/collision/movement:

- `render` (`render/BUILD.bazel:16`) — `renderer.hpp:9-13`, `hud.hpp:5` name
  `WorldState`/`PlayerState`/`Suit`/`Weapon`/`Explosion`/`ProjectileKind` to draw
  them.
- `input` (`input/BUILD.bazel:10`) — `input_sampler.hpp:9-10` name
  `PlayerInputState`/`Weapon` to *produce* input.
- `net:messages` (`net/BUILD.bazel:42`) — `messages.hpp:8-10` name
  `PlayerState`/`Suit`/`WorldState` for wire structs.
- `sync:serialization`, `sync:state_history`, `sync:latched_input_buffer`
  (`sync/BUILD.bazel:16,35,72`) — serialize/store `WorldState`/`PlayerInputState`.
- `client:snapshot_interpolator` (`client/BUILD.bazel:35`) — interpolates
  snapshot POD.

Why it blocks the goal: this is the Bazel-target manifestation of the house
"separate data from algorithm" rule. The rule is honored at *header* granularity
(`projectile_kind.hpp`, `movement_constraint.hpp` are genuine neutral leaves) but
**not at target granularity**, so the payoff the rule exists for — a neutral
consumer naming the data without pulling the algorithm — is unrealized. "Swap the
physics algorithm without touching render/input/net" is currently impossible: they
all rebuild/relink against it. Note `stepWorld` is even *declared* in the data
header `world_state.hpp` (defined in `world_step.cpp`), a small header-level
data/algorithm mix, though declaration alone forces no link.

### V2 — `app:session` (SDL-free sim-thread layer) depends on the whole `render` target

`app:session` deps `//src/fpsz/render` (`app/BUILD.bazel:20`) purely for one
SDL-free POD, `PhysicsTickTiming`, which lives in `render/hud.hpp:22` — see the
honest apology comment at `app/session.hpp:18`. But `render` is the 2D presentation
library that also links `sdl3` + `@imgui` (`render/BUILD.bazel`). So the headless
session layer takes a BUILD edge into presentation for a timing struct that has
nothing to do with rendering.

Why it blocks the goal: it couples the sim-thread orchestration layer to the 2D
render library; you cannot build/replace `session` without `render` (and its
imgui/SDL closure) present. Small blast radius, but it is exactly a
data-in-the-wrong-module case.

### V3 — asymmetry: `render` (2D) reaches into `physics`, `render3d` does not

Not a separate root cause — it is V1 seen from the render side — but worth
naming: the 2D `render` target reads sim types directly, while `render3d:*` is
deliberately physics-free and fed plain data by `app`. The two presentation paths
have opposite coupling shapes. Fixing V1 (a data leaf target) lets `render` match
`render3d`'s clean shape.

### Non-violations that were checked and cleared

- No lower-level library depends **up** into `app/` (grep: nothing includes
  `src/fpsz/app/` except `app` itself). The integration layer is a true sink.
- No import cycle exists. `physics → world`, `world → nothing`; every edge points
  down a layer. The mp-units move #2 (typing `map_data`'s interface) would add a
  one-directional `world → core` edge — still acyclic.
- `net` transport → nothing; the `WorldState`-aware knowledge is isolated in
  `net:messages`. Already correct.

## 3. Proposed target-cut plan (verdict + one-line why, quick wins first)

| # | Move | Verdict | Effort | One-line why |
|---|---|---|---|---|
| 1 | **Extract `physics:data` leaf target** — header-only `cc_library` (deps `core`, `world`) holding the pure-data headers; `physics` (algorithm `.cpp`) depends on it. | **Recommend (primary)** | ~0.5–1 day | Realizes "data separated from algorithm" at target granularity; unblocks moves 2–3. No code moves, only header/target reassignment + `stepWorld` decl relocation. |
| 2 | **Repoint data-only consumers** `render`, `input`, `net:messages`, `sync:serialization/state_history/latched_input_buffer`, `client:snapshot_interpolator` from `//src/fpsz/physics` → `//src/fpsz/physics:data`. | **Recommend** | ~0.5 day | Removes the simulation-algorithm link from every presentation/wire/input target — the actual "standalone, swappable" win. Mechanical once #1 exists; each is verified to name only data. |
| 3 | **Move `PhysicsTickTiming` to a neutral leaf header** (own tiny `cc_library`, or fold into `physics:data`); repoint `app:session` off `//src/fpsz/render`. | **Recommend** | ~0.5 day | Decouples the SDL-free sim-thread layer from the 2D render/imgui/SDL closure (fixes V2). Self-contained, no dependency on #1. |
| 4 | **Relocate `stepWorld` declaration** out of the data header `world_state.hpp` into an algorithm header (e.g. a `world_step.hpp`). | **Optional polish** | ~0.25 day | Removes the last header-level data/algorithm mix so `physics:data` declares no algorithm entry points. Cosmetic; do only alongside #1. |
| 5 | **Split `render` into `render:data` (visuals.hpp palettes) + `render` (SDL/imgui draw)** so `render3d`/HUD retunes share visual data without the SDL link. | **Consider (defer)** | ~0.5 day | `visuals.hpp` is already the single source both paths consume; a leaf split would formalize it. Low urgency — no current consumer is blocked. |

Sequencing: **1 → 2** are one coherent change (the split is pointless without
repointing consumers). **3** is independent and the cheapest standalone win.
**4** rides along with **1**. **5** is speculative; leave it for when a second
data-only consumer of `visuals.hpp` appears.

Cross-reference: the mp-units analysis's move #1 (type the physics dimension
sub-island) lands **inside** the proposed `physics:data` leaf — `volume.hpp`,
suit/projectile radii, explosion falloff are exactly the POD headers this target
would own. The two refactors are complementary and touch the same files; if both
are greenlit, do the target split (#1 here) first so the typed dimensions land in
a clean leaf.

## 4. Explicit non-goals (do NOT "fix" these)

- **`app:main` / `app:session` depending on everything.** `app` is the
  integration layer; pulling physics + render + net + config + serve together is
  its job. Breadth here is correct, not a violation.
- **`server:game_server` / `client:game_client` depending on `physics`
  (algorithm).** They *run* `stepWorld` — they must link the algorithm, not just
  the data. Leave them on the full `physics` target after the split.
- **`render3d`'s physics-free shape.** It is fed plain data by `app` on purpose;
  do not "simplify" by letting it include physics — that is the anti-pattern the
  whole review is trying to remove from `render` (2D).
- **`net:messages` / `sync` structs staying plain integers (no mp-units).**
  Per `docs/ANALYSIS-mpunits-expansion.md`: typing the wire would couple `net` to
  header-heavy mp-units and break the standalone-net goal. The single conversion
  choke point in `serialization.cpp` is the correct design, not a gap.
- **`net` transport vs `net:messages` being two targets.** Deliberate: transport
  stays game-agnostic. Do not merge.
- **`sync`'s four sub-targets.** The dependency-free `snapshot_buffer`/`byte_delta`
  vs physics-aware `serialization`/`state_history`/`latched_input_buffer` split is
  already the right cut; keep it.
- **`world` currently having zero mp-units / zero fpsz deps.** Attractive as a
  pure-data island, but mp-units move #2 may intentionally add a `world → core`
  edge for the `sampleGround` m↔mm seam. That is a weighed trade, not a
  regression — don't "protect" world's zero-dep status reflexively.
