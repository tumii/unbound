# PLAN-move-projectile-palette-narrow-overcharge: the projectile palette in //unbound/common, returning Color; overcharge and hurt-ring leaves take values instead of a PlayerState

Status: ready
High pair: no
Backlog source: docs/backlog/move-projectile-palette-narrow-overcharge.md
Concept sources: none. This is an architecture refactor and draws no new behaviour from `csvs/`. It rests on GUIDELINES.md "Architecture" ("dependencies between modules must be warranted, most times, splitting out the data from the algorithm shall be enough") and "Data, one source of truth". The shock colour is still the shock payload's row in `unbound/common/weapon/payloads.hpp` (PLAN-night2-color-redesign, developer: "shock weapons ... become cyan/electric blue").
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The projectile palette is plain data over the `//unbound/common` weapon tables and moves there. Its functions return the tables' own `Color`, which removes the float round trips (`ProjectileHue`, `hueFromColor`, `* 255 + 0.5`). `render:overcharge_visual` and `render:hurt_ring` stop taking a whole `PlayerState` for one to three fields, so neither has a direct edge to `world` or `physics`. The three TEMPORARY rules at the end of `scripts/dependency_rules.txt` are deleted, and the ISSUES entry "Disallowed edge `render:overcharge_visual -> world`" is closed. Nothing drawn changes. The one allowed exception is the event-feed weapon tint (see Design §2), which may differ from today by at most 1 per channel.

## Scope

- In:
  1. Move `src/unbound/world/projectile_palette.hpp`, its target and `projectile_palette_test.cc` to `//unbound/common:projectile_palette` (`unbound/common/weapon/projectile_palette.hpp`). Repoint every consumer.
  2. Delete `ProjectileHue` and `hueFromColor`. `payloadHue`, `projectileHue`, `weaponHue`, `projectileDisplayHue` return `Color`, and `k_shock_hue` is a `Color`. Byte consumers read the bytes directly, SDL consumers convert through one new helper `opaqueSdlColor`, and the test-local `hueToColor` goes.
  3. `render::k_overcharge_color` becomes `Color` (equal to `k_shock_hue`). `render::k_hurt_ring_color` becomes `Color` too, so `hud.cpp`'s `drawRingMesh` takes one colour type.
  4. `overchargeBlinkOn(bool overcharged, TickPoint now)`.
  5. `hurtRingAlpha(std::optional<TickPoint> last_damage, bool alive, TickPoint now)`, `overchargeRingAlpha(bool overcharged, bool alive)`, `overchargeRingVertexAlpha(float ring_alpha, float t)`.
  6. Update `scripts/dependency_rules.txt` (delete the three TEMPORARY lines and rewrite their comment; add the edges listed in Design §5). `scripts/dependency-graph.sh --check` stays green.
  7. Header Doxygen that the tester needs: the served page's projectile colour table (`serve/config_server.hpp`, `GET /`) and the event feed's weapon tint (`ui/session_derivations.hpp`, `eventLogFrom`, whose current text names the wrong tint kind and function).
- Out (do not add):
  - Renaming the `...Hue` functions to `...Color`, or deleting `weaponHue` in favour of `weapon::color` (after this plan they are equal). This is a follow-up.
  - Moving `k_shield_blink_half_period_ns` out of `render:visuals`. `overcharge_visual.cpp` still reads it, so `render:overcharge_visual` still reaches `physics` and `world` transitively through `:visuals`. The goal is about direct edges only.
  - `TeamHue` / `team_palette.hpp` (same pattern, not asked for).
  - Any change to the colours, alphas, blink timing or ring geometry.
  - The other ISSUES items about these files, apart from those Acceptance names.

## Current state

- `src/unbound/world/projectile_palette.hpp` (target `//src/unbound/world:projectile_palette`, `visibility = public`, deps `//unbound/common:color`, `//unbound/common:weapon`) defines `struct ProjectileHue {float r, g, b; operator== default}` and `hueFromColor(Color)` (`toFloat`, alpha dropped). It also defines `payloadHue(PayloadType)`, which is the payload row's `color`, or white `{255,255,255,255}` when the row has none (`k_none`). Next come `k_shock_hue = payloadHue(k_shock)` and `projectileHue(ProjectileType)`, which is the row's `color`, or white for grenade, mine and flag. `weaponHue(WeaponType)` is `hueFromColor(weapon::color(w))`. `projectileDisplayHue(kind, payload)` returns `payloadHue(payload)` when `kind` has no colour of its own, else `projectileHue(kind)`. Everything is in `namespace unbound`. The test is `src/unbound/world/projectile_palette_test.cc` (target `:projectile_palette_test`).
- Palette consumers (include plus BUILD dep):
  - `render/visuals.hpp` (`:visuals`): `colorForProjectileKind`, `colorForProjectile`, `mineCoreColor`, each building `SDL_FColor{hue.r, hue.g, hue.b, 1.0f}`.
  - `render/overcharge_visual.hpp` (`:overcharge_visual`): `k_overcharge_color` is a `std::array<std::uint8_t, 3>` built as `k_shock_hue.x * 255.0f + 0.5f`.
  - `ui/session_derivations.cpp` (`:session_derivations`, and `:session_derivations_test`): `tintColorFor` builds `toSegmentColor(hue.r, hue.g, hue.b)`, which truncates (`static_cast<uint8_t>(clamp(c) * 255.0f)`).
  - `serve/config_server.cpp` (`:config_server` in `serve/BUILD.bazel`): `overviewProjectileRgbJs` uses `hueByteChannel`, which is `lround(clamp(c) * 255)`. `hueByteChannel` is also used by `overviewAgentColorHex` (TeamHue) and stays for that.
  - `tools/scene_viewer/scene_viewer.cpp` (~l. 540): `disc_hue` becomes a `SegmentColor` by truncation.
  - Comment only: `unbound/common/weapon/projectiles.hpp` l. 18, `tools/scene_viewer/scenes/shock_lance_a.sh` l. 3.
- `render/overcharge_visual.hpp/.cpp` (deps `:visuals`, `physics:types`, `world:projectile_palette`): `overchargeBlinkOn(PlayerState const&, TickPoint)` is `isOvercharged(state) && (toNanos(now) / k_shield_blink_half_period_ns) % 2 == 1`. Call sites: `hud.cpp` `drawOverchargePulse` (l. 410), `renderer.cpp` (l. 1532), `renderer3d_impl.cpp` (l. 1123, l. 1170). `k_overcharge_color` consumers: `hud.cpp` (l. 411-415, 490), `renderer.cpp` (l. 1533-1537), `entity_visual_tuning.hpp` (`k_overcharge_shell_color`, l. 49-51).
- `render/hurt_ring.hpp` (`:hurt_ring`, header-only, deps `//src/unbound/core`, `physics:types`): `hurtRingAlpha(PlayerState const&, TickPoint)` reads `vitals.last_damage` and `vitals.armor > 0`. `overchargeRingAlpha(PlayerState const&)` reads `isOvercharged` and `armor > 0`, and `overchargeRingVertexAlpha(PlayerState const&, float t)` forwards to it. The only caller is `hud.cpp` `drawHurtRing` (l. 485-512).
- `render/hud_overlay_tuning.hpp` (`:hud_overlay_tuning`, deps core, physics:types, imgui): `k_hurt_ring_color` is a `std::array<std::uint8_t, 3>` taken from `k_hitmarker_color`'s channels. `hud.cpp`'s `drawRingMesh(ImDrawList*, ImVec2, std::array<std::uint8_t, 3> const& rgb, ...)` takes it or `k_overcharge_color`.
- `physics/state.hpp`: `isOvercharged(state)` is `vitals.overcharge_remaining_ns > 0 * ns`. Alive in the ring sense is `vitals.armor > 0`. There is no `isAlive` helper, and this plan adds none.
- `scripts/dependency_rules.txt` l. 529-542: a comment block plus the rules for `render:hud`, `render:hurt_ring` and `render:overcharge_visual`. The last three lines are `render:overcharge_visual -> world`, `render:overcharge_visual -> physics` and `render:hurt_ring -> physics`, marked TEMPORARY. `scripts/dependency-graph.sh --check` is clean today (406 edges, structural assertions pass, unused deps clean, 529 targets). The graph query only selects `cc_library`/`cc_binary`, so test targets add no edges.
- ISSUES.md "Refactor / architecture": "Disallowed edge `render:overcharge_visual -> world`" (2026-09-20). ISSUES.md night2 colour leftovers (f): "`overcharge_visual_test` `DerivedFromTheSharedShockHue...` repeats the defining expression and cannot fail".
- STATUS.md l. 1416, 1464, 1483 and MAP.md "world" and render l. 311 name the old path and deps (writeback below).

## Design

### 1. The palette in //unbound/common

- `git mv src/unbound/world/projectile_palette.hpp unbound/common/weapon/projectile_palette.hpp` and `git mv src/unbound/world/projectile_palette_test.cc unbound/common/weapon/projectile_palette_test.cc`.
- `unbound/common/BUILD.bazel` gets two targets, placed after `:weapon`'s tests. `cc_library(name = "projectile_palette", hdrs = ["weapon/projectile_palette.hpp"], deps = [":color", ":weapon"])` uses the package's default visibility, which already covers `//src`, `//tests`, `//tools` and `//unbound`. The second is `cc_test(name = "projectile_palette_test", srcs = ["weapon/projectile_palette_test.cc"], deps = [":projectile_palette", gtest, gtest_main])`. Delete both targets from `src/unbound/world/BUILD.bazel`, together with their comments.
- The palette is its own target, not a header added to `:weapon`, so the consumers name exactly what they read. It lives under `weapon/` because it reads the weapon tables. Putting it next to `color.hpp` would make `:color` depend on `:weapon`.
- Namespace: `namespace unbound { inline namespace common { ... } }`, as in `color.hpp`. Unqualified callers inside `unbound` and `unbound::render`, and the qualified `unbound::projectileHue` in `scene_viewer.cpp`, keep compiling unchanged.
- Include path: `unbound/common/weapon/projectile_palette.hpp`. Keep its includes to `color.hpp`, `weapon/payloads.hpp`, `weapon/projectiles.hpp` (for `describe(ProjectileType)`, which today arrives transitively) and `weapon/weapons.hpp`, each with the package's `// for ...` comment style.
- The comment at the top of the file keeps its content: SDL-free, one palette, and the `render/visuals.hpp` and browser table consumers.

### 2. Color instead of ProjectileHue

- Delete `ProjectileHue` and `hueFromColor`. The four functions return `Color`. It is the table row's `Color` exactly, including its alpha (every row is opaque today, but the palette does not promise that). The fallback is opaque white `Color{255, 255, 255, 255}`. `weaponHue(w)` returns `weapon::color(w)` unchanged. `k_shock_hue` is `inline constexpr Color k_shock_hue = payloadHue(weapon::PayloadType::k_shock);`.
- SDL consumers: `render/visuals.hpp` gets `opaqueSdlColor(Color)` (API below). `colorForProjectileKind`, `colorForProjectile` and `mineCoreColor` return `opaqueSdlColor(<palette call>)`. The floats are the same as today (`byte / 255.0f`, alpha 1).
- Byte consumers:
  - `config_server.cpp` `overviewProjectileRgbJs` prints `static_cast<int>(c.r)`, `c.g` and `c.b` of `projectileHue(kind)`. This is byte-identical to today: `lround(float(b) / 255 * 255) == b` for every byte, because the float error is below 1e-4, far under 0.5.
  - `ui/session_derivations.cpp` `tintColorFor` `k_weapon` builds `SegmentColor{c.r, c.g, c.b}` from `weaponHue(...)`. The out-of-range branch stays white.
  - `scene_viewer.cpp` builds `disc_color` as `SegmentColor{c.r, c.g, c.b}` from `projectileHue(k_disc)`.
  - Developer decision (2026-09-30): the event-feed weapon tint and the scripted disc tint take the table bytes. Where today's truncation landed one below the byte, the channel rises by 1. This is accepted, invisible, and needs no art critic.
  - `toSegmentColor(float, float, float)` stays for the team branch.
- `render::k_overcharge_color` is `inline constexpr Color k_overcharge_color = k_shock_hue;` (developer decision 2026-09-30) and `render/overcharge_visual.hpp` drops `<array>`/`<cstdint>`. Its consumers:
  - `hud.cpp` `drawOverchargePulse`: `IM_COL32(k_overcharge_color.r, .g, .b, 90)` / `220`.
  - `renderer.cpp` overcharge border: `opaqueSdlColor(render::k_overcharge_color)`. `renderer.cpp` already includes `visuals.hpp`, so check that `render:backend_2d` has `:visuals`; it does, per the rules.
  - `entity_visual_tuning.hpp` `k_overcharge_shell_color`: `{toFloat(k_overcharge_color).r, .g, .b, k_overcharge_outline_alpha}`, which gives the same floats as today. Add `#include "unbound/common/color.hpp"` and the dep `//unbound/common:color` to `:entity_visual_tuning`.
- `render::k_hurt_ring_color` in `hud_overlay_tuning.hpp` becomes `Color{R, G, B, 255}`, where R, G and B are the same three `(k_hitmarker_color >> IM_COL32_x_SHIFT) & 0xFF` extractions, cast to `U8`. Add `#include "unbound/common/color.hpp"` and the dep `//unbound/common:color` to `:hud_overlay_tuning`. Update the comment's "RGB triple (matching render::k_overcharge_color's own shape)" to "a `Color` (matching `render::k_overcharge_color`); its alpha is unused, alpha is supplied per vertex". `hud.cpp` `drawRingMesh` takes `Color const& rgb` and reads `rgb.r`, `.g` and `.b`, ignoring `rgb.a`.

### 3. overcharge_visual

`overchargeBlinkOn(bool overcharged, TickPoint now)`: `if (!overcharged) return false;` followed by the same parity expression. The four call sites pass `isOvercharged(<state>)`: `hud.cpp` `drawOverchargePulse(... snap ...)`, `renderer.cpp` `state`, and `renderer3d_impl.cpp` `agent.state` and `s.ego`. Those files already include `physics/state.hpp` or get it through their own headers, and their targets already have `physics` edges.

The header includes `src/unbound/core/units.hpp` (TickPoint), `unbound/common/color.hpp` and `unbound/common/weapon/projectile_palette.hpp`. It no longer includes `physics/state.hpp` or `world/...`. `:overcharge_visual` deps become `:visuals`, `//src/unbound/core`, `//unbound/common:color`, `//unbound/common:projectile_palette`. Rewrite the BUILD comment above it to "(the shared blink-period constant) plus core and //unbound/common only".

Update the comments that name the old shape:
- `hud.cpp` l. 401-405 and l. 776 (`overchargeBlinkOn(snap)` becomes `overchargeBlinkOn(isOvercharged(snap), now)`).
- `renderer.hpp` l. 213-214.
- `renderer.cpp` l. 1527-1531.

### 4. hurt_ring

The functions take the values the draft names. The vertex function takes the ring alpha the caller already computed, which mirrors `hurtRingVertexAlpha(damage_alpha, arc_weight, t)`.
- The header drops `physics/state.hpp` and adds `<optional>`. Deps: `//src/unbound/core` only.
- Rewrite the file comment's "deps physics:types + core only" to "deps core only" and the BUILD comment's "physics:types + core only" to "core only".
- `overchargeRingAlpha(bool overcharged, bool alive)` is an AND of the two, so swapping the two bools at a call site cannot change the result.
- `hud.cpp` `drawHurtRing`:
  ```cpp
  bool const alive = snap.vitals.armor > 0;
  float const overcharge_alpha = render::overchargeRingAlpha(isOvercharged(snap), alive);
  if (overcharge_alpha > 0.0f) { ... [&](float t, double) { return render::overchargeRingVertexAlpha(overcharge_alpha, t); } ... }
  float const ring_alpha = render::hurtRingAlpha(snap.vitals.last_damage, alive, now);
  ```
  Update `drawHurtRing`'s own `\detail` to the new calls.

### 5. Dependency edges

Rules file changes. Each is made in the step that creates or removes the edge; see Sequencing.
- Delete `render:overcharge_visual -> world`, `render:overcharge_visual -> physics` and `render:hurt_ring -> physics`.
- Add `render:overcharge_visual -> common` (the palette and color), `render:hud_overlay_tuning -> common` (color) and `render:entity_visual_tuning -> common` (color).
- Keep: `render:hud -> render:hud_overlay_tuning`, `render:hud -> render:hurt_ring`, `render:hud -> render:overcharge_visual`, `render:backend_2d -> render:overcharge_visual`, `render:entity_visual_tuning -> render:overcharge_visual`, `render:overcharge_visual -> render:visuals`.
- Replace the block comment (l. 529-533) with: "The overcharge blink and the HUD rings (PLAN-overcharge-visuals, PLAN-hurt-ring, both 2026-09-20). Both leaves take values, not a PlayerState, and read the shock colour from //unbound/common:projectile_palette (PLAN-move-projectile-palette-narrow-overcharge)." Put the three new `-> common` lines in this block.
- The `world -> common` comment (l. 379) becomes "world uses common's suit definitions" (after the move, `world` depends only on `//unbound/common:suit`).
- Existing rules already cover the edges that stay or move: `render:visuals -> common`, `serve -> common`, `ui -> common`, `tools/scene_viewer -> common`, `render:hud -> common`, `render:backend_2d -> common`, `render:backend_3d -> common`. `serve -> world`, `ui -> world`, `render:visuals -> world` and `tools/scene_viewer -> world` stay for their other world targets. Do not delete them.
- No cycle: `//unbound/common` still reaches nothing in `//src` (`check_structural_deps.sh` assertion 6), and `:projectile_palette` depends only on `:color` and `:weapon`.

### Public API sketch

`unbound/common/weapon/projectile_palette.hpp` (namespace `unbound`, inline namespace `common`):

```cpp
/// \brief The colour of a grenade or mine carrying `payload`: the payload row's `color` in
///   `weapon/payloads.hpp` exactly (alpha included), opaque white `Color{255, 255, 255, 255}` for a
///   payload without one (`k_none`).
[[nodiscard]] constexpr Color payloadHue(weapon::PayloadType payload);

/// \brief The colour that means "shock / overcharge" everywhere a shock effect is drawn: a
///   grenade/mine carrying the shock payload, the shock blast flash, the overcharged-suit
///   indicator and its HUD pulse and ring, the shock lance. Equal to `payloadHue(k_shock)`, never
///   a second literal (PLAN-night2-color-redesign).
inline constexpr Color k_shock_hue = payloadHue(weapon::PayloadType::k_shock);

/// \brief `kind`'s own colour: its row's `color` in `weapon/projectiles.hpp` exactly, opaque white
///   `Color{255, 255, 255, 255}` for a body without a colour of its own (a grenade, a mine, the
///   flag: the payload or team decides).
[[nodiscard]] constexpr Color projectileHue(weapon::ProjectileType kind);

/// \brief `w`'s colour: exactly `weapon::color(w)` (its projectile's colour mixed with a tinting
///   payload's, or the payload's own for a body without one).
[[nodiscard]] constexpr Color weaponHue(weapon::WeaponType w);

/// \brief The colour a projectile of `kind` carrying `payload` is drawn with: `payloadHue(payload)`
///   when `kind` has no colour of its own (a grenade, a mine), else `projectileHue(kind)`.
///   `payload` is ignored for every body with a colour of its own.
[[nodiscard]] constexpr Color projectileDisplayHue(weapon::ProjectileType kind,
                                                   weapon::PayloadType payload);
```

`src/unbound/render/visuals.hpp` (namespace `unbound`), new; the three existing functions keep their signatures:

```cpp
/// \brief `color` as an opaque SDL colour: each of r, g, b is `byte / 255.0f` (the same value
///   `toFloat(color)` gives), alpha is 1 whatever `color.a` is.
[[nodiscard]] constexpr SDL_FColor opaqueSdlColor(Color color);

/// \brief ... (unchanged text, path now `unbound/common/weapon/projectile_palette.hpp`):
///   `opaqueSdlColor(projectileHue(kind))`.
inline constexpr SDL_FColor colorForProjectileKind(weapon::ProjectileType kind);
/// \brief ... `opaqueSdlColor(weaponHue(fired_by))`.
inline constexpr SDL_FColor colorForProjectile(weapon::WeaponType fired_by);
/// \brief ... `opaqueSdlColor(payloadHue(payload))`.
[[nodiscard]] constexpr SDL_FColor mineCoreColor(weapon::PayloadType payload);
```

`src/unbound/render/overcharge_visual.hpp` (namespace `unbound::render`):

```cpp
/// \brief The overcharge indicator colour (suit blink, HUD pulse, HUD overcharge ring): exactly
///   `k_shock_hue` (`unbound/common/weapon/projectile_palette.hpp`), never a second literal.
inline constexpr Color k_overcharge_color = k_shock_hue;

/// \brief Whether the overcharge indicator is lit at tick `now` for an agent whose overcharge
///   state is `overcharged` (callers pass `isOvercharged(state)`, physics/state.hpp).
/// \detail False whenever `overcharged` is false, for every `now`. When true: true iff `now`
///   falls in an ODD half-period of `k_shield_blink_half_period_ns` (render/visuals.hpp), i.e.
///   `(toNanos(now) / k_shield_blink_half_period_ns) % 2 == 1`; so false at `now == 0`, false one
///   nanosecond before the first half-period boundary, true from the boundary on. The HUD shield
///   bar's regen pulse lights the complementary EVEN half-periods, so the two are never lit on
///   the same tick. (Keep the existing paragraph on the deployable shell and on
///   PLAN-night9-shield-flash's non-blinking suit border.) Deterministic from the sim clock,
///   never wall time. Pure.
[[nodiscard]] bool overchargeBlinkOn(bool overcharged, unbound::TickPoint now);
```

`src/unbound/render/hurt_ring.hpp` (namespace `unbound::render`); the other declarations are unchanged:

```cpp
/// \brief The hurt ring's overall alpha at tick `now` for an agent last damaged at `last_damage`
///   (callers pass `vitals.last_damage`) that is `alive` (callers pass `vitals.armor > 0`): 0 when
///   `last_damage` is nullopt, when `!alive`, or when `now - *last_damage >=
///   k_hurt_ring_duration_ns`; otherwise `k_hurt_ring_peak_alpha * (1 - t)^2`, `t = age /
///   k_hurt_ring_duration_ns` (peak at age 0, strictly decreasing in age, 0 at t == 1). A
///   `last_damage` later than `now` counts as age 0.
/// \detail (keep the existing quadratic-vs-linear paragraph verbatim.)
[[nodiscard]] inline float hurtRingAlpha(std::optional<TickPoint> last_damage, bool alive,
                                         TickPoint now);

/// \brief The overcharge ring's steady alpha: `k_overcharge_ring_alpha` when `overcharged` and
///   `alive` are both true (callers pass `isOvercharged(state)` and `vitals.armor > 0`), else 0.
/// \detail Constant for the whole overcharge, independent of the time left, of the last damage
///   and of what caused the overcharge. Symmetric in its two arguments. Pure.
[[nodiscard]] constexpr float overchargeRingAlpha(bool overcharged, bool alive);

/// \brief The overcharge ring's alpha at `t`, the fraction of the way from its inner edge
///   (`border - width`, t == 0) to the border (t == 1): `ring_alpha * sin(pi/2 * t)`. 0 at
///   `t == 0`, `ring_alpha` at `t == 1`, strictly increasing between when `ring_alpha > 0`; 0 for
///   `t < 0` or `t > 1`; 0 everywhere when `ring_alpha == 0`.
/// \pre `ring_alpha >= 0` (callers pass `overchargeRingAlpha(...)`).
[[nodiscard]] inline float overchargeRingVertexAlpha(float ring_alpha, float t);
```

`src/unbound/render/hud_overlay_tuning.hpp` (namespace `unbound::render`):

```cpp
// The hurt ring's plain-damage colour: k_hitmarker_color's own r, g, b (never a separate
// literal), alpha 255 and unused -- the ring's alpha is supplied per vertex.
constexpr Color k_hurt_ring_color{...};
```

`src/unbound/ui/session_derivations.hpp` `eventLogFrom`: in the sentence on segment colours, replace the tint clause with the actual behaviour:
> otherwise resolved from `ui::TextSegment::tint`: for `k_weapon`, `weaponHue(tint_value)`'s r, g, b bytes exactly (`unbound/common/weapon/projectile_palette.hpp`; `tint_value` is the raw `weapon::WeaponType` byte, white `{255, 255, 255}` for a byte `>= weapon::WeaponType::k_count`); for `k_team`, `teamHue(tint_value)` (white for a `tint_value` `teamHue` does not know); for `k_none`, `nullopt`, the line's own tone colour.

`src/unbound/serve/config_server.hpp`, endpoint list, `GET /` entry:
> `GET  /   the config UI page (embedded HTML/JS). The page carries the watch view's projectile colour table as the literal text "const overviewProjectileRgb = [" followed by one "[r, g, b]" row per weapon::ProjectileType byte from 0 to k_count - 1 in ascending order, rows joined by ", ", each channel a decimal 0-255 equal to that kind's projectileHue(kind) byte (unbound/common/weapon/projectile_palette.hpp), then "];".`

## Acceptance criteria

1. `unbound/common/weapon/projectile_palette.hpp` and `unbound/common/weapon/projectile_palette_test.cc` exist, and `//unbound/common:projectile_palette` and `:projectile_palette_test` build and pass. `src/unbound/world/projectile_palette*` and both world targets are gone.
2. `grep -rnE "ProjectileHue|hueFromColor|hueToColor|world/projectile_palette|world:projectile_palette" src unbound tools tests scripts` prints nothing.
3. `render/overcharge_visual.hpp` and `render/hurt_ring.hpp` include nothing under `src/unbound/physics/` or `src/unbound/world/`. `:overcharge_visual` deps are exactly `:visuals`, `//src/unbound/core`, `//unbound/common:color` and `//unbound/common:projectile_palette`, and `:hurt_ring` deps are exactly `//src/unbound/core`.
4. The three TEMPORARY lines and the TEMPORARY comment are gone from `scripts/dependency_rules.txt`, and the three `-> common` lines of Design §5 are present. `scripts/dependency-graph.sh --check` prints clean for all three stages.
5. `tools/run_tests.sh` is green. `python3 scripts/unused_deps.py --check` is clean.
6. `overchargeBlinkOn`, `hurtRingAlpha`, `overchargeRingAlpha` and `overchargeRingVertexAlpha` have exactly the signatures in the API sketch. Every caller passes `isOvercharged(...)` / `vitals.last_damage` / `vitals.armor > 0` and no caller re-derives either predicate differently.
7. `k_overcharge_color` and `k_hurt_ring_color` are `Color`. No `* 255` or `/ 255` conversion of a palette colour remains outside `color.hpp`'s `toFloat` and `visuals.hpp`'s `opaqueSdlColor`. `grep -rn "255.0f + 0.5f" src/unbound/render` shows no palette colour.
8. Nothing drawn changes. The before/after scene renders of Sequencing step 0/6 are byte-identical (`cmp`) for `color_b_grenade_payloads`, `color_c_overcharge`, `color_d_mines` and `hurt_ring_b_shock_behind`, at the scripts' own sizes. The served page's `overviewProjectileRgb` row text is byte-identical to `main`'s. The only permitted difference anywhere is an event-feed weapon tint channel +1 (Design §2).
9. `ui/session_derivations.hpp` and `serve/config_server.hpp` carry the Doxygen text of the API sketch.

## Test contract

The tester works from the final headers. The coder rewrites the existing suites that stop compiling (`projectile_palette_test`, `overcharge_visual_test`, `hurt_ring_test`, `visuals_test`, `entity_visual_tuning_test`, `session_derivations_test`) and lists them in the handover. The tester audits those against the headers before adding its own tests.

- `payloadHue`: every `PayloadType` byte in `[0, k_count)`. A row with a colour returns that `describe(p).color` exactly. `k_none` (the no-colour class) returns opaque white. The three arm-throw payloads (`armThrowPayloads()`) are pairwise distinct.
- `k_shock_hue`: equals `payloadHue(k_shock)`. Rail slug's `projectileHue` differs from it.
- `projectileHue`: every `ProjectileType` byte. A row with a colour returns the row's colour. Grenade, mine and flag, the kinds with no colour, return opaque white.
- `weaponHue`: for every `WeaponType` byte in `[0, k_count)`, it equals `weapon::color(w)`.
- `projectileDisplayHue`: for every kind without a colour, crossed with every payload, it equals `payloadHue(payload)`. For every kind with a colour, crossed with every payload, it equals `projectileHue(kind)`. Iterate the table and do not list kinds by hand.
- Keep the rail-vs-mortar relation: rail's relative luminance exceeds mortar's by at least 0.1, computed from `toFloat`. That 0.1 is the documented contract of PLAN-night2.
- `opaqueSdlColor`: a colour with alpha 0 and one with alpha 255 both give `a == 1`. r, g and b equal `toFloat(c)`'s, for byte classes 0, 255 and one in between. `colorForProjectileKind(k) == opaqueSdlColor(projectileHue(k))` for every kind. `colorForProjectile(w) == opaqueSdlColor(weaponHue(w))` for every weapon. `mineCoreColor(p) == opaqueSdlColor(payloadHue(p))` for every arm-throw payload.
- `k_overcharge_color == k_shock_hue`. This replaces `DerivedFromTheSharedShockHueRatherThanASecondLiteral`. `k_overcharge_shell_color`'s r, g and b equal `toFloat(k_overcharge_color)`'s, and its alpha is `k_overcharge_outline_alpha`.
- `k_hurt_ring_color`'s r, g and b equal `k_hitmarker_color`'s channels (via `IM_COL32_*_SHIFT`).
- `overchargeBlinkOn`:
  - `overcharged == false`: false at 0, at odd and even multiples of the half-period, mid-window, and at a large timestamp.
  - `overcharged == true`: false at 0, false at half-period - 1 ns, true at 1 and 3 half-periods and mid-odd-window, false at 2 half-periods. At `k * half_period` and `(k + 1) * half_period` for a large odd `k` (~3e9) it is true and false.
  - Across 100 consecutive `k_physics_tick_ns` ticks it is never true while `(toNanos(now) / half_period) % 2 == 0`.
- `overchargeRingAlpha`: the truth table `(true, true)` gives `k_overcharge_ring_alpha`, and the three other combinations give 0. Swapping the arguments gives the same value.
- `overchargeRingVertexAlpha`, with `ring_alpha` in {`overchargeRingAlpha(true, true)`, 0} (for example):
  - About 0 at t = 0, and equal to `ring_alpha` at t = 1.
  - Strictly increasing over t = 0, 0.1, ..., 1 when `ring_alpha > 0`.
  - 0 at t = -0.01 and t = 1.01.
  - 0 at t = 0, 0.5 and 1 when `ring_alpha == 0`.
  - Scales linearly: `f(2a, t) == 2 * f(a, t)` within float tolerance for 0 < t < 1.
  - A negative `ring_alpha` violates `\pre`; its result is undefined and must not be tested.
- `hurtRingAlpha`:
  - nullopt gives 0, whatever `alive` is.
  - `alive == false` with fresh damage gives 0.
  - Age 0 gives `k_hurt_ring_peak_alpha`.
  - `last_damage` later than `now` gives the peak.
  - Age == duration gives 0, and age > duration gives 0.
  - Two mid ages: the later one is strictly smaller.
  - At a quarter of the duration it is below 0.75 × peak (the documented quadratic).
- Event feed (`eventLogFrom`): for every `WeaponType` byte, a kill line's weapon segment colour equals `weaponHue(w)`'s r, g and b bytes exactly. A tint byte `>= k_count` gives white.
- Served page (smoke, through the app's own entry point `ConfigServer`, using `config_server_test`'s `withPanel` / `httpRequest` pattern): `GET /` contains `const overviewProjectileRgb = [` followed by exactly `k_count` rows `[r, g, b]` in ascending kind order, each equal to `projectileHue(kind)`'s bytes, then `];`. Build the expected string from `projectileHue` and do not write any literal. Skip the test like its neighbours when loopback TCP is unavailable.
- Do not test:
  - RGB literals of any row.
  - The values of `k_overcharge_ring_alpha`, `k_hurt_ring_peak_alpha`, `k_hurt_ring_duration_ns` or `k_shield_blink_half_period_ns`.
  - That the old `PlayerState`-field independence holds. The type now makes it impossible, so delete `ResultDependsOnlyOnOverchargeAndTimestampNotOnAnyOtherField`, `OverchargeRingAlphaTest.IndependentOfLastDamage` and `BoundaryBetweenZeroAndOneNanosecondRemaining`. The last belongs to `isOvercharged`, which physics tests cover.
  - Private helpers in `hud.cpp` / `config_server.cpp`.

## Playtest steps

Nothing new to confirm. The scene comparisons in Acceptance 8 replace the art critic. There is one optional sanity check for the orchestrator to copy into PLAYTEST.md:
- Run `./play`, pick the light suit and dash (double-tap jet with a direction held; KEYS.md). For 0.6 s the HUD crosshair shows the cyan overcharge ring inside the border and the arm row pulses cyan. The suit border blinks cyan in the 2D view. It is wrong if any of these shows in a different colour (yellow or white), or not at all.
- Take a hit: the red hurt ring still flashes outside the border, brighter toward the attacker.

## Sequencing

Every step leaves `bazel build //...`, `tools/run_tests.sh` and `scripts/dependency-graph.sh --check` green. Rules lines change in the same step as the BUILD edge they allow or forbid. Steps 3 and 4 both touch `hud.cpp` and `dependency_rules.txt`, so run them in order, not in parallel. This plan conflicts with any concurrent plan editing `render/hud.cpp`, `render/visuals.hpp`, `render/renderer.cpp`, `render/renderer3d_impl.cpp`, `serve/config_server.cpp` or `scripts/dependency_rules.txt`.

0. **Baseline (no commit).** On the untouched base commit, run `bazel build //tools/scene_viewer`. Then run `tools/scene_viewer/scenes/{color_b_grenade_payloads,color_c_overcharge,color_d_mines,hurt_ring_b_shock_behind}.sh /tmp/unbound_sv/palette-before/<scene>` twice, into `.../run1` and `.../run2`. `cmp` the two runs. If they already differ, the scene viewer is not bit-deterministic here: say so in the handover and fall back to the art critic for Acceptance 8.
1. **Move.** `git mv` the header and test (Design §1). Add both targets to `unbound/common/BUILD.bazel` and delete them from `src/unbound/world/BUILD.bazel`. Wrap the header in `inline namespace common`, keeping `ProjectileHue` for now. Repoint the includes and the BUILD deps (`//src/unbound/world:projectile_palette` becomes `//unbound/common:projectile_palette`) in `render:visuals`, `render:overcharge_visual`, `ui:session_derivations`, `ui:session_derivations_test`, `serve` (`config_server`), `tools/scene_viewer`. Update the path in the comments: `projectiles.hpp` l. 18, `visuals.hpp`, `overcharge_visual.hpp`, `config_server.cpp` (l. 1758, 2496), `session_derivations.cpp` l. 75, `scene_viewer.cpp` l. 531, `scenes/shock_lance_a.sh` l. 3, and the render BUILD comment l. 726-727. In the rules, add `render:overcharge_visual -> common`, delete `render:overcharge_visual -> world`, and fix the `world -> common` comment. Build, test, check.
2. **Color.** One step, because the type change breaks every consumer at once. `render::k_overcharge_color` would silently compile to wrong values (`U8 * 255.0f`) if left behind, so it changes here too.
   - Delete `ProjectileHue` and `hueFromColor`, and switch the four functions and `k_shock_hue` to `Color`.
   - Add `opaqueSdlColor` and use it in `visuals.hpp`'s three functions. Include `unbound/common/color.hpp` in `visuals.hpp` and add `//unbound/common:color` to `:visuals`; the rule `render:visuals -> common` already exists.
   - Update `config_server.cpp`, `session_derivations.cpp` and `scene_viewer.cpp` (Design §2).
   - Make `k_overcharge_color` and `k_hurt_ring_color` `Color`, and update `drawRingMesh`, `drawOverchargePulse`, `renderer.cpp`'s border and `entity_visual_tuning.hpp`.
   - Add the `//unbound/common:color` deps to `:overcharge_visual`, `:hud_overlay_tuning` and `:entity_visual_tuning`.
   - Add the rules `render:hud_overlay_tuning -> common` and `render:entity_visual_tuning -> common`.
   - Write the Doxygen for `session_derivations.hpp` and `config_server.hpp`.
   - Rewrite `projectile_palette_test`, `visuals_test`, `entity_visual_tuning_test`, `session_derivations_test` and `overcharge_visual_test`'s colour test to follow the new API (relations as in the Test contract).
   - Build, test, check.
3. **overchargeBlinkOn(bool).** Change the header and `.cpp`, the four call sites and the comments (Design §3). Drop `//src/unbound/physics:types` from `:overcharge_visual` and add `//src/unbound/core`. Rewrite `overcharge_visual_test`, drop its now unused deps, and keep `:visuals` for the half-period constant. Delete the rule `render:overcharge_visual -> physics`. Build, test, check.
4. **hurt_ring values.** Change the three functions, `hud.cpp` `drawHurtRing` and its `\detail`, and the file comment and BUILD comment. Drop `physics:types` from `:hurt_ring`. Rewrite `hurt_ring_test`, dropping `physics:types` and `//unbound/game:shock` from its deps when they are no longer included. Delete the rule `render:hurt_ring -> physics` and rewrite the block comment (Design §5). Build, test, check.
5. **Gate.** Run `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check`, then the Acceptance 2, 3 and 7 greps.
6. **After renders (no commit).** Run `bazel build //tools/scene_viewer` and the four scenes into `/tmp/unbound_sv/palette-after/<scene>`, then `cmp -r` against `palette-before/<scene>/run1`. Report the result in the handover, naming any differing file.

## Docs writeback (orchestrator, on merge)

- ISSUES.md: close "Disallowed edge `render:overcharge_visual -> world`" (this plan's merge commit). In the night2 colour leftovers, mark (f) closed: the test is now the relation `k_overcharge_color == k_shock_hue`.
- MAP.md:
  - "world": drop the `projectile_palette.hpp` clause.
  - "`unbound/common`": add `weapon/projectile_palette.hpp` (`:projectile_palette`: the projectile colour per payload, kind and weapon as `Color`; `render/visuals.hpp`, the HUD feed and the browser table read it).
  - render l. 311: `overcharge_visual.hpp` is on `:visuals`, core and `//unbound/common`; `overchargeBlinkOn(bool, TickPoint)`; `hurt_ring.hpp` is core only.
- STATUS.md l. 1416, 1464, 1483: update the palette path and the function shapes.

## Out of scope / follow-ups

- `weaponHue` now equals `weapon::color`. Delete it and rename the remaining `...Hue` functions to `...Color` (one sweep over about 10 call sites).
- Move `k_shield_blink_half_period_ns` to a dependency-free leaf, so that `render:overcharge_visual` stops reaching `physics` and `world` transitively through `:visuals`.
- `TeamHue` is the same float-triple pattern over a hand table. It could become a `Color` table in `//unbound/common` once teams have a common home.

## Open questions

None. Decided with the developer on 2026-09-30: the functions return `Color`; the event-feed and scene-viewer tints take the table bytes directly (at most +1 per channel); `k_overcharge_color` is a `Color` and `k_hurt_ring_color` follows it.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source. There are no new numbers. 0.1 luminance is PLAN-night2's contract, and 255 / alpha 1 are the documented conversions.
- [x] No new dependency edge violates MAP.md; no include cycle. The new edges are `render:{overcharge_visual, hud_overlay_tuning, entity_visual_tuning} -> common`, and common is the leaf.
- [x] Simulation invariants hold. Nothing in the sim changes; render reads the same fields.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
