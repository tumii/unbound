# PLAN-buckler-block-marker: a blocked hit marker for the attacker

Status: ready
Pair: normal
Backlog source: docs/backlog/hold-buckler-balance.md ("Buckler follow up: Blocks still give no feedback (no flash, sound or hit marker).")
Concept sources: guidance/unbound - numbers - weapons.csv row "buckler, no dmg, but absorbs frontal dmg at cost of energy". No guidance row describes hit markers. No deviation or under-playtest file touches either.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Today a shot that lands on a raised buckler shows the shooter nothing, so it looks like a miss. With this plan, a tick whose only hit on another agent was absorbed whole by a buckler draws the usual hit-marker X in the buckler's blue instead of red. The shooter learns "on target, but blocked" and can flank or switch to melee, which bypasses the buckler. Decided with the developer as part of the block feedback series. This plan covers local play and the listen host. Joiners get it with PLAN-buckler-block-net, which reuses this plan's predicate.

## Scope

- In:
  - the shared predicate `blockedHitFor` in `net/game_events.hpp`;
  - `HitConfirmation::blocked` and `SceneState::hit_marker_blocked`;
  - `publishHitConfirmation` publishing blocked hits;
  - `hitMarkerColor` with `drawHitMarker` taking a colour, in both backends;
  - the one line in `app/main.cpp`.
- Out:
  - sounds (PLAN-buckler-block-sounds);
  - the joiner's marker and the wire (`HitConfirmData`, `k_hit_confirm`, `client_session.cpp`: PLAN-buckler-block-net). A joiner keeps getting no marker for a blocked hit until then;
  - the marker's shape, size, duration or position (unchanged);
  - kill feed, stats, scoreboard.

## Current state

- Hit-marker data path (local play and host):
  - `src/unbound/session/session_sounds.hpp`/`.cpp` `publishHitConfirmation(events, local_agent_id, now_ns, session_view)` loops `events.damage` and calls `session_view->setHit(HitConfirmation{true, now_ns})` at the first event with `isLocalConfirmedHit(e, local_agent_id)`. That rule is source is the local agent, target is another agent, `amount > 0`. Otherwise it calls nothing;
  - callers: `session/local_session.cpp:715` and `session/host_session.cpp:424`, both with `k_ego_agent_id`.
- Joined client: `session/client_session.cpp:805` calls `session_view.setHit(HitConfirmation{true, nowNs()})` on each `k_hit_confirm`. The host sends one per tick from `hitConfirmFor` (`server/game_host.cpp:1408`).
- `src/unbound/render/session_types.hpp` `struct HitConfirmation { bool available; std::int64_t hit_at_ns; }`. Its Doxygen still says "A networked CLIENT ... never publishes there", which the client code above contradicts. The header is in `//src/unbound/render:api` with `renderer_api.hpp`.
- `src/unbound/render/renderer_api.hpp` `SceneState::show_hit_marker` (line 489). `app/main.cpp:1956` sets it to `playing && view->hit.available && frame.epoch_now_ns - view->hit.hit_at_ns < k_hitmarker_duration_ns`.
- Drawing:
  - `src/unbound/render/hud_common.hpp`/`.cpp` `drawHitMarker(float center_x, float center_y)` draws four lines in `k_hitmarker_color`;
  - callers: `renderer3d_impl.cpp:683` and `:685`, `renderer2d_impl.cpp:239`;
  - `src/unbound/render/hud_overlay_tuning.hpp`: `k_hitmarker_color = IM_COL32(235, 60, 40, 235)` and `k_hitmarker_duration_ns = 500 ms`;
  - `hud_common` has deps `@imgui` and others but not `//unbound/common:weapon`. It has a test target `hud_common_test`.
- Buckler colour: `unbound/common/weapon/weapons.hpp` row `k_buckler` `.color = Color{120, 140, 255, 255}`. `weapon::color(WeaponType)` is `constexpr` (line 867) and already used in render (`hud_bar_values.cpp:173`).
- `src/unbound/net/game_events.hpp` `hitConfirmFor(events, agent_id)`: a confirmed hit is a `DamageEvent` with `source_owner == agent_id`, `target_agent != agent_id` and `amount > 0`. Target `//src/unbound/net:game_events` already depends on `//unbound/state:events`, which holds `BucklerBlockEvent` and `WorldStepEvents::buckler_blocks` (`source_owner`, `target_agent`, ...). A hit the buckler absorbs whole raises a `BucklerBlockEvent` and no `DamageEvent`. A partial block raises both, with `amount > 0` (`events.hpp` Doxygen).
- `session_sounds` already depends on `//src/unbound/net:game_events`.

## Design

- Modules: `net` (predicate), `render` (types, colour, both backends), `session` (publish), `app` (one line). No new module edge. One new target edge: `//src/unbound/render:hud_common` → `//unbound/common:weapon` (render already depends on it elsewhere).
- Precedence: one marker per tick. A confirmed hit on any other agent outranks a block in the same tick (red X); a tick whose only hits on others were blocked gives the blue X. A partial block reaches the body with `amount > 0`, so it is a confirmed hit (red). A block of one's own splash (`source_owner == target_agent`) earns nothing.
- The predicate lives in `net/game_events.hpp` next to `hitConfirmFor`, so the host's `k_hit_confirm` (PLAN-buckler-block-net) and the local paths share it.
- Colour: the buckler weapon row's rgb at the red marker's alpha, `IM_COL32(120, 140, 255, 235)`. It is derived in code from `weapon::color(k_buckler)` and the alpha of `k_hitmarker_color`, never restated as a literal.
- No threads change (`publishHitConfirmation` runs where it runs today), no config, no binding, no wire.

### Public API sketch

```cpp
// src/unbound/net/game_events.hpp (new function, after hitConfirmFor)

/// \brief The blocked hit `agent_id` earns in `events`: a BucklerBlockEvent with
///   source_owner == agent_id and target_agent != agent_id, on a tick that confirms no hit.
/// \detail nullopt when hitConfirmFor(events, agent_id) is set (a confirmed hit outranks a block
///   in the same tick) or when `events.buckler_blocks` holds no such event; otherwise the
///   target_agent of the first such event in `events.buckler_blocks` order. One per tick however
///   many blocks. A zero-amount DamageEvent (a forced flag drop) confirms no hit, so it does not
///   suppress the block. Pure.
[[nodiscard]] std::optional<std::uint64_t> blockedHitFor(WorldStepEvents const& events,
                                                         std::uint64_t agent_id);
```

```cpp
// src/unbound/render/session_types.hpp (changed struct and Doxygen)

/// \brief The local player's last hit confirmation, for the render thread's hit-marker overlay:
///   their own shot damaged another agent, or (`blocked`) another agent's raised buckler absorbed
///   it whole.
/// \detail `hit_at_ns` follows nowNs()'s steady_clock convention (session/session_feed.hpp);
///   `available` distinguishes "never yet" from an honest 0ns sample, same as NetworkPing. The
///   authoritative paths (local play, listen host) publish it per tick from WorldStepEvents
///   (publishHitConfirmation, session/session_sounds.hpp). A joined client publishes it on each
///   k_hit_confirm, with `blocked` false.
struct HitConfirmation {
    bool available = false;
    std::int64_t hit_at_ns = 0;
    /// The confirmation was a blocked hit (`blockedHitFor`): the marker draws in
    /// `render::hitMarkerColor(true)`.
    bool blocked = false;
};
```

```cpp
// src/unbound/render/renderer_api.hpp, SceneState, right after show_hit_marker

    // The hit marker draws in render::hitMarkerColor(true): the confirmed hit was blocked
    // (HitConfirmation::blocked). Read only while show_hit_marker.
    bool hit_marker_blocked = false;
```

```cpp
// src/unbound/render/hud_common.hpp (changed; add #include <imgui.h>)

/// \brief The hit marker's colour: `k_hitmarker_color` when `blocked` is false; when true, the
///   rgb of `weapon::color(weapon::WeaponType::k_buckler)` at `k_hitmarker_color`'s alpha.
/// \detail The two colours differ. Pure.
[[nodiscard]] ImU32 hitMarkerColor(bool blocked);

/// \brief Draws the hit-confirmation X over the aim point (screen center in mouselook, else the
///   mouse cursor) in `color`.
/// \pre An ImGui frame is open.
void drawHitMarker(float center_x, float center_y, ImU32 color);
```

```cpp
// src/unbound/session/session_sounds.hpp (changed Doxygen and behaviour)

/// \brief Publishes the hit marker of this tick for `local_agent_id`: at the first DamageEvent
///   of `events.damage` for which isLocalConfirmedHit(event, local_agent_id) holds, one
///   `session_view->setHit(HitConfirmation{true, now_ns, false})`; otherwise, when
///   `blockedHitFor(events, local_agent_id)` (net/game_events.hpp) is set, one
///   `session_view->setHit(HitConfirmation{true, now_ns, true})`. With neither, nothing is called
///   (the builder keeps its last HitConfirmation, which the render thread ages out by its time).
/// \pre session_view is non-null.
void publishHitConfirmation(WorldStepEvents const& events, std::uint64_t local_agent_id,
                            std::int64_t now_ns, SessionViewBuilder* session_view);
```

`app/main.cpp`, right after the `scene.show_hit_marker = ...` statement: `scene.hit_marker_blocked = view->hit.blocked;`. Both backends call `render::drawHitMarker(x, y, render::hitMarkerColor(s.hit_marker_blocked))` where they call `drawHitMarker(x, y)` today.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/render/session_types.hpp`, `renderer_api.hpp` | `//src/unbound/render:api` | 181 |
| `src/unbound/net/game_events.hpp` | `//src/unbound/net:game_events` | 58 |
| `src/unbound/render/hud_common.hpp` | `//src/unbound/render:hud_common` | 14 |
| `src/unbound/session/session_sounds.hpp` | `//src/unbound/session:session_sounds` | 11 |

`render:api` is the widest (181 of 1263 targets). Its two edits are one additive field each, with defaults, and go alone in step 1, so later steps rebuild only their subtrees.

Size: 12 files:
- `game_events.hpp`, `game_events.cpp`;
- `session_types.hpp`, `renderer_api.hpp`;
- `hud_common.hpp`, `hud_common.cpp`, `render/BUILD.bazel`;
- `renderer3d_impl.cpp`, `renderer2d_impl.cpp`;
- `session_sounds.hpp`, `session_sounds.cpp`;
- `app/main.cpp`.

That is four modules, over the three-module guideline. The marker's data crosses net (predicate), session (publisher), render (types and drawing) and app (the frame glue) by architecture. Each touch is a field, a line or one short function, about 40 coder turns in total. Splitting it would leave a published `blocked` bit that nothing draws.

### Derived data

- Kernel hash, snapshot version, wire, replays: unchanged.
- Existing tests that build `HitConfirmation{true, 123}` (`session/session_sounds_test.cc:470`) still compile (trailing defaulted field). Tests calling `drawHitMarker(x, y)`: none (grep: only the three backend calls).
- STATUS.md (hit marker, buckler bullet) and P-WPN-69: the orchestrator updates both at merge.

## Acceptance criteria

- `blockedHitFor` exists in `net/game_events.hpp` with the Doxygen above, and behaves as documented.
- `HitConfirmation` has `blocked` (default false) with the new Doxygen. `SceneState` has `hit_marker_blocked` right after `show_hit_marker`.
- `publishHitConfirmation` publishes `blocked` false for a confirmed hit and true for a blocked-only tick, and nothing for a tick with neither.
- `hitMarkerColor(false) == k_hitmarker_color`. `hitMarkerColor(true)` has the rgb of `weapon::color(k_buckler)` and the alpha of `k_hitmarker_color`, with no colour literal in `hud_common.cpp`.
- `drawHitMarker` takes a colour. Every call (3D at both positions, 2D) passes `hitMarkerColor(s.hit_marker_blocked)`.
- `app/main.cpp` sets `scene.hit_marker_blocked = view->hit.blocked` next to `show_hit_marker`.
- The marker's position, size and duration are unchanged at 1280x720 and 1920x1080 (no geometry edit in the diff).

## Test contract

`blockedHitFor(events, agent_id)`:
- Classes:
  - no `buckler_blocks` → nullopt;
  - one block with `source_owner == agent_id`, other target → that target;
  - own splash (`source_owner == target_agent == agent_id`) → nullopt;
  - a block by another agent → nullopt;
  - a block plus a confirmed hit by `agent_id` in the same events (any target) → nullopt;
  - a block plus a zero-amount `DamageEvent` from `agent_id` (flag drop) → the target;
  - a block plus a confirmed hit by a different agent → the target;
  - two blocks on different targets → the first's target.
- Boundary: a `DamageEvent` from `agent_id` with `amount == 1` suppresses; `amount == 0` does not.

`publishHitConfirmation` (with a `SessionViewBuilder` and its published view):
- a confirmed hit → `{true, now_ns, false}`;
- a blocked-only tick → `{true, now_ns, true}`;
- both → `{true, now_ns, false}`;
- neither → the previously set `HitConfirmation` is unchanged.

`hitMarkerColor`:
- `false` equals `k_hitmarker_color`;
- `true`'s r, g, b equal `weapon::color(k_buckler)`'s, and its alpha equals `k_hitmarker_color`'s;
- the two differ.

Smoke scenario. Run `stepWorld` with the setup of `buckler_block_smoke_test.cc`'s `APistolDirectHitFacingIsPaidInEnergyAndAwayReachesTheShield`: B fires one pistol round at a raised, facing A after the setup. Then call `publishHitConfirmation(events of the impact tick, B's id, now, &builder)`. Expected:
- the published hit has `blocked` true;
- the same round into A's back publishes `blocked` false;
- with A's buckler down it publishes `blocked` false.

Do not test: the colour's literal values, the marker's pixels, `main.cpp`.

## Playtest steps

P-HUD-37 Blocked hit marker. Run `./play --host` as the shooter (weapon 1 disc launcher, side arm pistol) and a second `./play --connect 127.0.0.1` on the other team as the buckler player (melee Buckler). Use testbed, tdm, 3D, at 1280x720 and again at 1920x1080.
- The joiner raises the buckler and faces the host. Each disc or pistol round the host lands on it shows the X in blue (the buckler's colour), at the usual place and for the usual half second.
- The joiner turns their back or lowers the buckler: the X is red again.
- Hold the joiner under fire until the buckler breaks: the breaking hit shows red, since part of it reached the shield.
- Wrong: no X on a blocked hit; a red X on a blocked hit; a blue X on a hit from behind.
- Over-corrected: a blue X when the shot missed entirely.

(The joiner's own marker on blocked hits follows with PLAN-buckler-block-net.)

## Sequencing

1. Shared render types, alone:
   - add `HitConfirmation::blocked` with its Doxygen in `session_types.hpp`;
   - add `SceneState::hit_marker_blocked` in `renderer_api.hpp`.

   Builds alone (defaulted fields).
2. Add `blockedHitFor` in `net/game_events.hpp`/`.cpp`. Builds alone.
3. `hud_common`:
   - add `//unbound/common:weapon` to `hud_common`'s deps in `src/unbound/render/BUILD.bazel`;
   - add `hitMarkerColor` and `drawHitMarker`'s colour parameter;
   - update the three calls in `renderer3d_impl.cpp` and `renderer2d_impl.cpp` in the same commit.
4. `session_sounds.cpp` `publishHitConfirmation` per its new Doxygen. Include `src/unbound/net/game_events.hpp` if not already included.
5. `app/main.cpp`: the `hit_marker_blocked` line.

Parallel: disjoint from PLAN-buckler-block-flash except `render/BUILD.bazel` (different targets) and `renderer3d_impl.cpp` (this plan: lines 681-685; flash: 1569-1689). PLAN-buckler-block-sounds needs step 2 merged (it calls `blockedHitFor`).

## Out of scope / follow-ups

- **PLAN-buckler-block-sounds** (next): the attacker's blocked cue reads `blockedHitFor`.
- **PLAN-buckler-block-net**: `HitConfirmData::blocked` on `k_hit_confirm`. The host sends `{blockedHitFor target, midair false, blocked true}` on a blocked-only tick, and `client_session.cpp` publishes `HitConfirmation{true, now, confirm.blocked}`.
- `isLocalConfirmedHit` (session) and `hitConfirmFor` (net) state the same rule twice. Folding `publishHitConfirmation` onto `hitConfirmFor` is a separate cleanup for the developer.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (buckler row colour, `k_hitmarker_color` alpha) and every criterion was recomputed from them.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none (event predicate and a colour).
- [x] Playtest and issue IDs are free or exist (P-HUD-37 free); no scene; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the `render:api` edits are step 1 alone; 12 files, four modules (justified above).
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
