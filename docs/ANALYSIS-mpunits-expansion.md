# Analysis: expanding mp-units strong typing beyond the physics core

**This is an analysis note, not a living plan.** It is a one-shot estimate to
feed the Bazel target-cut review (standalone physics/input/render/net targets,
data separated from algorithm). It records no forward path and is not subject to
the `docs/PLAN-*` living-plan rules; nothing here is committed until the user
picks moves from it. Snapshot date: 2026-07-18.

## Where the typing actually is today

The STATUS "the Vec3 space-affine pass is still ahead" line is **stale**. The
authoritative state is already fully typed:

- `PlayerState::position` / `prev_position` are `Vec3Point<ExactLength>` (affine
  mm points), `velocity` is `Vec3<ExactSpeed>` (mm/s), `timestamp`/`last_damage`
  /`last_jet_press` are `TickPoint`, cooldowns and the dash window are
  `NanosecondI64`. `PlayerInputState::aim_target` is a `Vec3Point<ExactLength>`.
- `core/vec3.hpp` provides the affine `Vec3<Q>` / `Vec3Point<Q>` split;
  `core/units.hpp` holds the aliases and the boundary helpers
  (`toNanos`/`toMillimeters`/`tickFromNanos`/`exactLengthFromMm`).
- Movement, drag, gravity, suit tunables (mass, drag coeff), and the physics
  math in `movement.cpp`/`physics_world.cpp`/`collision.cpp` are typed —
  ~218 quantity-unwrap sites live in `physics/` alone.

So "the physics core" is not one uniform typed block. There is a **raw-`double`
millimetre sub-island still inside the typed core**, and there are genuinely
untyped modules around it.

### Typed / untyped map

| Area | State today |
|---|---|
| `physics` authoritative state (pos/vel/time/cooldowns) | **Typed** (`ExactLength`, `ExactSpeed`, `TickPoint`, `NanosecondI64`) |
| `physics` collision **shapes** (`volume.hpp` `Capsule`/`Sphere`) | **Raw `double` mm** (`radius_mm`, `segment_length_mm`) |
| `physics` suit/projectile **dimensions** (`suit.hpp`, `projectile.hpp`) | **Raw `double` mm** (`k_radius_mm`, `heightMm()`, `explosion_radius_mm`, `proximity_radius_mm`) |
| `physics` `explosion.hpp/.cpp` radii + falloff | **Raw `double` mm** |
| `physics` `PlayerDebugInfo` (`Vec3d`, `ground_height_mm`) | **Raw `double`** (debug side-channel) |
| `core/angle.hpp` view angles | **Guarded** by the quantum helpers (not mp-units, deliberately — leaf math, keeps the wire plain) |
| `world/map_data` (`GameMap`, `GroundSample`, `sampleGround`) | **Fully untyped**, m↔mm seam, **zero** mp-units dep |
| `sync/serialization` wire (de)serialize | **Boundary** — 6 `putLen/getLen/putTick/putSpeed/…` helpers localize every typed↔raw conversion |
| `net/messages` wire structs | **Plain integers** (deliberate, per GUIDELINES/angle.hpp) |
| `input/input_sampler` | Mostly untyped; angles already quantized, dash window already `NanosecondI64` |
| `audio/sound` (`play_at_ns`, `ToneSpec`) | **Raw `int64` steady-clock ns** (wall clock, not sim `TickPoint`) |
| `app/main.cpp` camera/overlay world math | **Untyped boundary** — unwraps typed pos to `render3d::Vec3` (double mm) |
| `render`, `render3d` | **Untyped by rule** (GUIDELINES: "do not push mp-units types into render code"); ~300 float/SDL/ImGui sites in render3d alone |

## Per-module verdict

| Module | Verdict | One-line why |
|---|---|---|
| `physics` collision volumes + suit/projectile/explosion **dimensions** (`volume.hpp`, `suit.hpp`, `projectile.hpp`, `explosion.*`) | **Recommend** | These raw `double` mm live *inside* the deterministic core and get compared/subtracted against `toMillimeters(position)` mm; a radius/diameter or mm/m slip corrupts collision silently. Stays in physics — no target coupling, no new boundary noise. Highest real gain. |
| `world/map_data` **interface** (`sampleGround` params/return, `GroundSample`) | **Recommend (scoped)** | Real m↔mm seam: `GameMap` in metres, `GroundSample::height_mm` in mm, `sampleGround(…, double x_mm, double y_mm)`. Type the *interface*; keep the stored `vector<float>` file arrays raw. Couples `world`→`core/units` one-directionally (physics already depends on both). |
| `physics` `PlayerDebugInfo` (`Vec3d`) | **Neutral** | Debug-only side-channel; feeds the render force-widget directly. Typing adds unwrap noise at the render bridge for a non-authoritative value. Do it only if the volume pass makes it free. |
| `input/input_sampler` | **Neutral** | Small surface; angles already guarded by `core/angle.hpp`, dash window already `NanosecondI64`. Little left to catch. |
| `audio/sound` timing | **Recommend against** | `play_at_ns` is steady-clock **wall time**, not the sim's affine `TickPoint` origin — `TickPoint` does not model it. Durations could be `NanosecondI64`, but the payoff is tiny and it crosses the SDL-audio float-PCM boundary. |
| `app/main.cpp` camera/overlay world-space math | **Recommend against** | This *is* the render boundary GUIDELINES protects: it unwraps typed positions into `render3d::Vec3` (double mm) and dots them against camera bases for ImGui/SDL. Typing here fights the explicit "render/camera is untyped" rule and adds unwrap noise, not safety. |
| `render`, `render3d` | **Recommend against** | Untyped by canonical rule; ~300 float/SDL/GPU/ImGui sites would each need `.numerical_value_in(...)`. Pure boundary noise, plus the header-heavy mp-units compile hit on the largest translation units. |
| `net/messages` wire structs | **Recommend against (hard)** | Typing the wire would couple the `net` target to header-heavy mp-units and break the standalone-net-target goal. `serialization.cpp`'s 6 put/get helpers already are the single, clean conversion choke point — that is the correct design, not a gap. |

## Overhead notes that cut across everything

- **Compile cost / toolchain risk.** mp-units is header-heavy and the repo is
  pinned to **clang-21** because clang-22 has an open mp-units regression
  (`.bazelrc` / STATUS). Pushing quantities into the *large* render/app
  translation units is the worst place to pay that cost, and widens exposure to
  the pin.
- **Unwrap-then-rewrap noise** is a problem the project already tracks (tests).
  Every new type that reaches a boundary (SDL/GPU/ImGui/wire) adds
  `.numerical_value_in(...)` sites. The recommended moves are chosen because
  they stay *away* from boundaries (physics-internal) or type only a *narrow*
  interface (one function signature in map_data).
- **Agent/developer friction** scales with boundary count, not declaration
  count — which is exactly why the render/wire moves score badly and the
  internal-physics move scores well.

## Interaction with the target-cut goal

- Typing the physics dimension sub-island **helps** the "data separated from
  algorithm" aim: `volume.hpp` / `projectile_kind.hpp` stay leaf POD data, just
  with `ExactLength`/`Length` fields instead of bare `double`. They already
  depend on `core`; no new edge, no cycle.
- Typing the `map_data` *interface* adds a single `world`→`core/units` edge.
  Acceptable and one-directional (physics is the only consumer), but it does end
  `world`'s current property of being a zero-mp-units standalone data target —
  a genuine trade the review should weigh. Keeping the stored file arrays raw
  preserves the load/save format as a plain-bytes island.
- Typing the **wire** (`net`/`sync` structs) **hurts** the goal outright:
  it couples `net` to mp-units. Keep wire structs plain integers; keep the
  conversion in `serialization.cpp`'s helpers.

## Overall recommendation

Do **not** do a broad "type everything" sweep. The high-leverage typing is
already done (authoritative state), and the remaining untyped modules are mostly
*boundaries* where raw floats/ints are correct by design. Two targeted moves,
plus one optional, capture nearly all remaining value:

1. **Type the physics dimension sub-island** — `volume.hpp` `Capsule`/`Sphere`,
   suit/projectile radii, explosion radii and falloff, `ground_height_mm`.
   ~40-60 declarations across ~6 headers + `.cpp` + tests. **~2-3 person-days.**
   Real bug class caught (mm/m, radius/diameter against typed positions), stays
   inside physics, no boundary noise, helps the target cut.
2. **Type the `map_data` interface** (`sampleGround` signature + `GroundSample`),
   keep the stored arrays raw. **~1-1.5 person-days.** Closes the genuine m↔mm
   seam; adds one clean `world`→`core` edge to weigh in the review.
3. *(Optional, only if #1 makes it free)* fold `PlayerDebugInfo` onto typed
   acceleration vectors. **~0.5 person-day.** Low gain, debug-only.

**Explicit challenge to the going-in prior:** the prior expected "app-layer
world-space math" to be a likely win. The code disagrees — that math (`main.cpp`
`arrow_for` / `drawDebugVectors3d`) *is* the render bridge: it unwraps typed
positions into `render3d::Vec3` double-mm and dots against camera bases for
ImGui/SDL. It is the boundary GUIDELINES deliberately keeps untyped, not a
typing candidate. The prior is **right** that render/camera stays untyped, that
the `map_data` m↔mm seam is a real win, and that the wire stays plain. Substitute
the physics-internal dimension sub-island for "app-layer world-space math" as the
top move.
