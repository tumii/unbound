# PLAN-buckler-block-flash: the buckler dome flashes on a block, brighter on a break

Status: ready
Pair: low
Backlog source: docs/backlog/hold-buckler-balance.md ("Buckler follow up: Blocks still give no feedback (no flash, sound or hit marker).")
Concept sources: guidance/unbound - numbers - weapons.csv row "buckler, no dmg, but absorbs frontal dmg at cost of energy"; guidance/unbound - weapons - public summary.csv row "buckler, energy-based shield that can absorb some frontal damage at the cost of energy". No deviation or under-playtest file touches the buckler.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A blocked hit is invisible today: the bars move, nothing on screen does.

With this plan, the dome of a raised buckler flares up when it takes a hit and fades out over 400 ms. The block that breaks the buckler gets a brighter, shorter flash (150 ms). That flash is drawn although the buckler is already down, and it fades to nothing. Both show for every viewer in 3D (outside and first person) and 2D. The wielder sees that the block worked or that the buckler gave out, and the shooter sees that the shot was stopped or broke through.

This is part of the block feedback series decided with the developer: the dome flash for everyone (the break flash by the developer's later word), a blocked hit marker and cue for the attacker, a block sound, and all of it for joiners over the wire.

## Scope

- In:
  - a pure flash leaf `render/buckler_flash.hpp` with `bucklerFlash` over `AgentPresentation::last_buckler_block` and `bucklerBreakFlash` over `AgentPresentation::last_buckler_break`;
  - the outside dome (3D), the first-person view dome (3D) and the 2D half disc lifted by the block flash;
  - the full dome drawn at the break flash while the buckler is down;
  - `bucklerFullDomeShell` in `animation/buckler_pose.hpp`;
  - a `event buckler_block` line in `scene_trace`;
  - a scene script for the art review.
- Out:
  - the projector shell over the fist (it neither flashes nor shows at a break);
  - a break by a hit the buckler absorbs nothing of (no `BucklerBlockEvent`, no stamp: PLAN-buckler-break-stamp, "Out");
  - the hit marker, sounds and the wire. These are the sibling plans PLAN-buckler-block-marker, PLAN-buckler-block-sounds and PLAN-buckler-block-net (see "Out of scope / follow-ups");
  - any sim change.

## Current state

- The sim side:
  - `unbound/state/events.hpp` has `BucklerBlockEvent {source_owner, target_agent, absorbed, position, weapon, dropped}` and `WorldStepEvents::buckler_blocks`;
  - `unbound/state/agent_presentation.hpp` has `AgentPresentation::last_buckler_block` (`std::optional<TickPoint>`, "empty until the first, and cleared while the agent is spawn-held") and `PresentationSample::buckler_blocked`;
  - `unbound/kinematics/presentation_fold.hpp` stamps `last_buckler_block = now` on `buckler_blocked`;
  - **PLAN-buckler-break-stamp must be merged first.** It adds `AgentPresentation::last_buckler_break`, stamped on the step a `BucklerBlockEvent` with `dropped` lands and cleared on spawn hold.

  STATUS.md, weapons bullet: "each instance it absorbs raises a `BucklerBlockEvent` ... and stamps `AgentPresentation::last_buckler_block`, but nothing consumes them yet (no block feedback)".
- Who stamps:
  - local play and the listen host fold the server's events for every agent;
  - a joined client folds its predicted steps (`client/game_client.hpp` `presentation()`: "Each predict() folds its own step"). So a joiner stamps only the blocks its own prediction produces until PLAN-buckler-block-net lands;
  - `tools/scene_viewer/scene_viewer.cpp` folds every step (`presentation = unbound::foldWorldPresentation(...)`, line 1001).
- The pattern to copy: `src/unbound/render/shield_flash.hpp`.
  - It is a header-only leaf, target `//src/unbound/render:shield_flash`, with deps `//unbound/common:units`, `//unbound/state:agent` and `//unbound/state:agent_presentation`.
  - `shieldFlashAlpha(state, presentation, now)` treats a stamp later than `now` as age 0.
- Dome geometry, `src/unbound/animation/buckler_pose.hpp` (target `//src/unbound/animation:buckler_pose`, 23 dependents):
  - `bucklerDomeShell(state, now)` returns `nullopt` when `s = bucklerOpenShare(state, now)` is 0, which covers every state whose buckler is not up. Otherwise it returns `BucklerShell{center = bucklerCentreMm(state) as lengths, pole = aimDirFromViewAngles(state), radius = bucklerDomeRadius(state.spawn.suit_type), open = s}`;
  - `BucklerShell::open`'s comment says "in (0, 1]".

  So on and after the tick a block breaks the buckler, no dome is drawn today.
- The dome draws (`src/unbound/render/entity_effects.hpp`/`.cpp`, target `//src/unbound/render:entity_effects`):
  - `bucklerDomePalette(SDL_FColor effect, double open)`: four copies at `k_buckler_dome_alpha * open`;
  - `bucklerViewDomePalette(SDL_FColor effect, double open)`: tone `i` at `k_buckler_view_dome_alphas[i] * open`;
  - `bucklerViewDomeBandAlpha(palette, band)`: the ramp over those anchors;
  - `addBucklerDome(entity_renderer, state, now, effect_color)`: `addBucklerShell(..., bucklerDomePalette(effect_color, shell->open), k_glow_peak_buckler_rim / k_buckler_dome_alpha, k_glow_buckler_rim_exponent)`;
  - `addBucklerViewDome(entity_renderer, state, now, camera, effect_color)`: one `addTranslucentHemisphereBand` per band.

  Neither draw takes the presentation today. `entity_effects_test.cc` calls both palettes with two arguments (lines 1999-2032).
- Glow:
  - `render/glow.hpp`: `addTranslucentHemisphere`'s `glow` is "the emissive peak as for every add*", and `glowForAlpha`'s contract gives `nominal_alpha * glow == emissive peak`. So today's rim emissive is `k_buckler_dome_alpha * open * (k_glow_peak_buckler_rim / k_buckler_dome_alpha) = k_glow_peak_buckler_rim * open`;
  - `glow_tuning.hpp`: `k_glow_peak_buckler_rim = 0.45f` (`static_assert(... < k_bloom_threshold)`), `k_bloom_threshold = 1.0f` and `k_glow_peak_faint = 1.25f` (every `GlowLevel` above `k_none` blooms, `glow.hpp`).
- Tuning (`src/unbound/render/entity_visual_tuning.hpp`): `k_buckler_dome_alpha = 0.12f`, `k_buckler_view_dome_alphas {0.02f, 0.04f, 0.07f, 0.11f}`, `k_buckler_dome_2d_alpha = 0.18f`.
- Call sites in `src/unbound/render/renderer3d_impl.cpp`:
  - line 1569 `addBucklerViewDome(*m_entity, agent.state, frame_tick, cam, toFColor(agent.colors.effect))` (a followed agent in first person, `agent.presentation` in scope);
  - line 1612 `addBucklerDome(*m_entity, agent.state, frame_tick, effect)` (every other agent);
  - line 1677 `addBucklerDome(*m_entity, <ego or stateWithLook(ego, ...)>, frame_tick, player_effect_color)` (the ego in third person, `s.ego_presentation` in scope);
  - line 1689 `addBucklerViewDome(*m_entity, s.ego, frame_tick, cam, player_effect_color)` (the ego in first person).
- 2D: `src/unbound/render/renderer.cpp` (target `//src/unbound/render:backend_2d`) internal `drawBuckler(renderer, camera, slice, state, presentation, aim, now, effect_color)` (line 1704):
  - it returns at once when `bucklerDomeShell` is `nullopt`;
  - otherwise it draws the dome's half disc via `drawBucklerShell(renderer, camera, slice, shell, color, <feet z>)` at `k_buckler_dome_2d_alpha * dome->open`, then the projector.
- `tools/scene_viewer/scene_runner.cpp` `appendTrace`:
  - it writes event lines in the order damage, deaths, fires, explosions, despawns, melee, deployable_damage, deployable_destroyed, flag, with the format documented on `appendTrace` in `scene_runner.hpp`;
  - no block line exists;
  - weapon tokens are `weapon::name(WeaponType)` (`unbound/common/weapon/weapons.hpp`; `"buckler"`, `"chaingun_s"`).
- Scene grammar (`tools/scene_viewer/scene_script.hpp`): `melee_hold:<ms>@<ms>`, `fire_hold:<ms>@<ms>`, `<i>:` agent prefixes, `aim_at:<i>`. Existing scenes:
  - `tools/scene_viewer/scenes/buckler_b_dome.sh` (the dome per suit);
  - `shield_flash_a_t0.sh` (an agent's single `chaingun_s` round from about 4.2 m, `1:aim_at:0@0,1:switch:1@0,1:fire@500`, "lands on the ego around 505ms").
- Issue `docs/issues/nit-26-11-07-03-buckler-view-dome-leftovers.md` (view dome bands, the per-tone path) is touched but not closed by this plan.

## Design

- Modules:
  - `render`: new leaf, `entity_effects`, both backends' call sites;
  - `animation`: one geometry function in `buckler_pose.hpp`;
  - `tools/scene_viewer`: trace line, scene.

  New target edges: `entity_effects` and `backend_2d` depend on the new `:buckler_flash`. That leaf depends on `//unbound/common:units`, `//unbound/state:agent_presentation`, `:glow_tuning` and `:entity_visual_tuning` (the last two for constants and `static_assert`s). Every edge stays inside render or points down.
- Two shares in `[0, 1]`, both falling linearly from 1 at their stamp:
  - `f = bucklerFlash(presentation, now)` over `last_buckler_block`, reaching 0 at `k_buckler_flash_duration_ns`;
  - `b = bucklerBreakFlash(presentation, now)` over `last_buckler_break`, reaching 0 at `k_buckler_break_flash_duration_ns`.

  A new stamp restarts its share at 1, so a chaingun stream keeps the dome lit.
- Which dome is drawn:
  - **Buckler up** (`bucklerDomeShell` set): the dome as today, lifted by `f`. The break share is ignored. A raise within 150 ms of a break is not reachable in play, but the rule is total.
  - **Buckler down and `b > 0`**: the full dome (`bucklerFullDomeShell`: today's centre, pole and radius at `open = 1`, on the state's current look) at the break look, scaled by `b`, so it fades to nothing.
  - **Otherwise**: nothing.
- Block flash, per view (buckler up):
  - Outside (3D): alpha `std::lerp(k_buckler_dome_alpha * open, k_buckler_flash_dome_alpha, f)`; rim emissive `std::lerp(k_glow_peak_buckler_rim * open, k_glow_peak_buckler_flash_rim, f)`, passed as `glow = emissive / alpha` (`bucklerDomeGlow`). At `f == 0` both equal today's.
  - First person (3D): every tone's alpha times `1 + (k_buckler_flash_view_gain - 1) * f`. A factor keeps the ramp's shape, so the crosshair stays clear: band 0 is about 0.003 today and about 0.010 at the peak.
  - 2D: alpha `std::lerp(k_buckler_dome_2d_alpha * open, k_buckler_flash_dome_2d_alpha, f)`.

  A block lands only after the setup, so `open == 1` on a block tick.
- Break flash, per view (buckler down):
  - Outside (3D): alpha `k_buckler_break_dome_alpha * b`; rim emissive `k_glow_peak_buckler_break_rim * b`, i.e. `glow = k_glow_peak_buckler_break_rim / k_buckler_break_dome_alpha` while `b > 0`. The rim peaks at the faint glow level, which blooms: a deliberate 150 ms pop, unlike the steady dome's rim, which never blooms.
  - First person (3D): tone `i` at `k_buckler_view_dome_alphas[i] * k_buckler_break_view_gain * b`. The edge band peaks at 0.55 and the crosshair band at about 0.017.
  - 2D: the full dome's half disc at `k_buckler_break_dome_2d_alpha * b`, clipped at the feet as today; no projector.
- Numbers (engineering, tuned in playtest; all in `render/buckler_flash.hpp`):

  | Constant | Value | Reason |
  |---|---|---|
  | `k_buckler_flash_duration_ns` | 400 ms | A pulse per hit; a chaingun stream (one round per 50-67 ms) re-peaks it |
  | `k_buckler_flash_dome_alpha` | 0.4f | Above `k_buckler_dome_alpha` 0.12; the dome reads, the suit shows through |
  | `k_buckler_flash_dome_2d_alpha` | 0.5f | Above `k_buckler_dome_2d_alpha` 0.18 |
  | `k_buckler_flash_view_gain` | 3.0f | First-person edge band 0.11 → 0.33 |
  | `k_glow_peak_buckler_flash_rim` | 0.85f | Above 0.45, below `k_bloom_threshold` 1.0: brighter, never blooms |
  | `k_buckler_break_flash_duration_ns` | 150 ms | Shorter than a block's: a pop, then gone |
  | `k_buckler_break_dome_alpha` | 0.7f | Brighter than the block peak 0.4 |
  | `k_buckler_break_dome_2d_alpha` | 0.8f | Brighter than the block peak 0.5 |
  | `k_buckler_break_view_gain` | 5.0f | First-person edge band 0.55, crosshair band about 0.017 |
  | `k_glow_peak_buckler_break_rim` | `k_glow_peak_faint` (1.25f) | Above 0.85: the one rim that blooms, for 150 ms |

  `static_assert`s in the leaf:
  - `k_buckler_flash_dome_alpha > k_buckler_dome_alpha`;
  - `k_buckler_flash_dome_2d_alpha > k_buckler_dome_2d_alpha`;
  - `k_buckler_flash_view_gain >= 1`;
  - `k_glow_peak_buckler_rim < k_glow_peak_buckler_flash_rim && k_glow_peak_buckler_flash_rim < k_bloom_threshold`;
  - `k_buckler_break_flash_duration_ns < k_buckler_flash_duration_ns`;
  - `k_buckler_break_dome_alpha > k_buckler_flash_dome_alpha`;
  - `k_buckler_break_dome_2d_alpha > k_buckler_flash_dome_2d_alpha`;
  - `k_buckler_break_view_gain > k_buckler_flash_view_gain`;
  - `k_glow_peak_buckler_break_rim > k_glow_peak_buckler_flash_rim`.
- No threads, config keys, bindings, wire or map format change.

### Public API sketch

```cpp
// src/unbound/render/buckler_flash.hpp (new; header-only, namespace unbound::render)

// The buckler block flash: a raised buckler's dome flares when it absorbs a hit and fades over
// 400 ms; the block that breaks it flashes the dome brighter for 150 ms although the buckler is
// already down. Feedback for "blocked" and "broken" for the wielder and everyone who sees it.
// Pure timing leaf (state + common + two tuning leaves, no ImGui, no GPU); entity_effects (3D) and
// the 2D backend draw the dome by it.

/// How long one block's flash lasts.
inline constexpr NanosecondI64 k_buckler_flash_duration_ns = 400'000'000 * ns;
/// The outside dome's alpha at the block flash peak (3D).
inline constexpr float k_buckler_flash_dome_alpha = 0.4f;
/// The 2D half disc's alpha at the block flash peak.
inline constexpr float k_buckler_flash_dome_2d_alpha = 0.5f;
/// The factor on every first-person dome tone's alpha at the block flash peak.
inline constexpr float k_buckler_flash_view_gain = 3.0f;
/// The outside dome rim's emissive peak at the block flash peak; below k_bloom_threshold.
inline constexpr float k_glow_peak_buckler_flash_rim = 0.85f;
/// How long the break flash lasts.
inline constexpr NanosecondI64 k_buckler_break_flash_duration_ns = 150'000'000 * ns;
/// The outside dome's alpha at the break flash peak (3D).
inline constexpr float k_buckler_break_dome_alpha = 0.7f;
/// The 2D half disc's alpha at the break flash peak.
inline constexpr float k_buckler_break_dome_2d_alpha = 0.8f;
/// The factor on the first-person dome's tone alphas (k_buckler_view_dome_alphas) at the break
/// flash peak.
inline constexpr float k_buckler_break_view_gain = 5.0f;
/// The outside dome rim's emissive peak at the break flash peak: the faint glow level (blooms).
inline constexpr float k_glow_peak_buckler_break_rim = k_glow_peak_faint;

/// \brief The block flash share in [0, 1] of the agent with `presentation` at tick `now`.
/// \detail 0 when `presentation.last_buckler_block` is unset. Otherwise with
///   `age = now - *last_buckler_block`: 1 when `age <= 0` (a stamp later than `now`, a client
///   ahead of a snapshot, counts as age 0); 0 when `age >= k_buckler_flash_duration_ns`;
///   otherwise `1 - age / k_buckler_flash_duration_ns`, strictly decreasing in age. A new block
///   overwrites the stamp, so the next call restarts at 1. Reads nothing but the stamp. Pure.
[[nodiscard]] float bucklerFlash(unbound::AgentPresentation const& presentation, TickPoint now);

/// \brief The break flash share in [0, 1]: `bucklerFlash`'s rule over
///   `presentation.last_buckler_break` and `k_buckler_break_flash_duration_ns`.
/// \detail 0 when unset; 1 when `age <= 0`; 0 when `age >= k_buckler_break_flash_duration_ns`;
///   otherwise `1 - age / k_buckler_break_flash_duration_ns`. Pure.
[[nodiscard]] float bucklerBreakFlash(unbound::AgentPresentation const& presentation,
                                      TickPoint now);
```

```cpp
// src/unbound/animation/buckler_pose.hpp (new function; bucklerDomeShell is rewritten on it)

/// \brief The dome in front of `state`'s body at full setup, whether or not the buckler is up:
///   `center = bucklerCentreMm(state)` (as lengths in mm), `pole = aimDirFromViewAngles(state)`,
///   `radius = bucklerDomeRadius(state.spawn.suit_type)`, `open = 1`.
/// \pre `state.spawn.suit_type` valid.
/// \detail Equals `bucklerDomeShell(state, now)` wherever that is set and its `open` is 1; the
///   break flash draws it after the buckler fell. Reads the committed look (a caller drawing the
///   ego on the frame's look passes `stateWithLook(...)`). Pure.
[[nodiscard]] inline BucklerShell bucklerFullDomeShell(PlayerState const& state);
```

`bucklerDomeShell`'s body becomes "`nullopt` when `s` is 0, else `bucklerFullDomeShell(state)` with `open = s`". Its Doxygen is unchanged.

```cpp
// src/unbound/render/entity_effects.hpp (changed)

/// \brief The dome's palette seen from outside: four copies of `effect`'s rgb at alpha
///   `std::lerp(k_buckler_dome_alpha * open, k_buckler_flash_dome_alpha, flash)`.
/// \pre `open` and `flash` in [0, 1].
/// \detail `flash == 0` gives `k_buckler_dome_alpha * open` (the dome without a block);
///   `flash == 1` gives `k_buckler_flash_dome_alpha` for every `open`; non-decreasing in `flash`
///   and in `open`. Pure.
[[nodiscard]] std::array<SDL_FColor, 4> bucklerDomePalette(SDL_FColor effect, double open,
                                                           double flash = 0.0);

/// \brief The outside dome's per-draw glow (EntityRenderer's `glow`): `R / a`, with `a` the alpha
///   of `bucklerDomePalette(effect, open, flash)` and `R = std::lerp(k_glow_peak_buckler_rim *
///   open, k_glow_peak_buckler_flash_rim, flash)` the rim's emissive peak; 0 when `a <= 0`.
/// \pre `open` and `flash` in [0, 1].
/// \detail So `a * bucklerDomeGlow(open, flash) == R`: at `flash == 0` and `open > 0` it equals
///   `k_glow_peak_buckler_rim / k_buckler_dome_alpha` (the rim without a block); at
///   `flash == 1` the rim's emissive peak is `k_glow_peak_buckler_flash_rim`, below
///   `k_bloom_threshold`, for every `open`. Pure.
[[nodiscard]] float bucklerDomeGlow(double open, double flash);

/// \brief The broken dome's palette seen from outside: four copies of `effect`'s rgb at
///   `k_buckler_break_dome_alpha * flash`.
/// \pre `flash` in [0, 1].
/// \detail 0 alpha at `flash == 0`, `k_buckler_break_dome_alpha` at 1, linear between. Pure.
[[nodiscard]] std::array<SDL_FColor, 4> bucklerBreakPalette(SDL_FColor effect, double flash);

/// \brief The broken dome's per-draw glow: `k_glow_peak_buckler_break_rim /
///   k_buckler_break_dome_alpha` for `flash > 0`, 0 otherwise.
/// \pre `flash` in [0, 1].
/// \detail So the alpha of `bucklerBreakPalette(effect, flash)` times it is
///   `k_glow_peak_buckler_break_rim * flash`. Pure.
[[nodiscard]] float bucklerBreakGlow(double flash);

/// \brief The first-person dome's palette: tone `i` is `effect`'s rgb at
///   `k_buckler_view_dome_alphas[i] * open * (1 + (k_buckler_flash_view_gain - 1) * flash)`, the
///   ramp anchors `bucklerViewDomeBandAlpha` reads.
/// \pre `open` and `flash` in [0, 1].
/// \detail For `open > 0` the alphas strictly increase with the tone (clear at the view centre,
///   strongest toward the edges) for every `flash`; at `open == 1` and `flash == 0` the largest
///   stays below `bucklerDomePalette(effect, 1)`'s. Every alpha at `flash` equals the one at
///   `flash == 0` times `1 + (k_buckler_flash_view_gain - 1) * flash`. Pure.
[[nodiscard]] std::array<SDL_FColor, 4> bucklerViewDomePalette(SDL_FColor effect, double open,
                                                               double flash = 0.0);

/// \brief The broken first-person dome's palette: tone `i` is `effect`'s rgb at
///   `k_buckler_view_dome_alphas[i] * k_buckler_break_view_gain * flash`.
/// \pre `flash` in [0, 1].
/// \detail For `flash > 0` the alphas strictly increase with the tone, and every tone is above
///   the block flash's peak tone (`bucklerViewDomePalette(effect, 1, 1)`). Pure.
[[nodiscard]] std::array<SDL_FColor, 4> bucklerBreakViewPalette(SDL_FColor effect, double flash);

/// \brief `state`'s dome as others see it. With `D = bucklerDomeShell(state, now)`,
///   `f = bucklerFlash(presentation, now)` and `b = bucklerBreakFlash(presentation, now)`
///   (render/buckler_flash.hpp):
///   - when `D` is set: `addTranslucentHemisphere(D.center, D.pole, D.radius (mm),
///     bucklerDomePalette(effect_color, D.open, f), bucklerDomeGlow(D.open, f),
///     k_glow_buckler_rim_exponent)`. That is the half the block covers, fading in over the
///     setup, a thin unbloomed rim at its edge, flaring for `k_buckler_flash_duration_ns` after
///     a block;
///   - when `D` is `nullopt` and `b > 0`: with `F = bucklerFullDomeShell(state)`,
///     `addTranslucentHemisphere(F.center, F.pole, F.radius (mm), bucklerBreakPalette(
///     effect_color, b), bucklerBreakGlow(b), k_glow_buckler_rim_exponent)`. That is the broken
///     dome's bright pop, fading to nothing over `k_buckler_break_flash_duration_ns`;
///   - otherwise nothing.
void addBucklerDome(unbound::render3d::EntityRenderer& entity_renderer,
                    unbound::PlayerState const& state,
                    unbound::AgentPresentation const& presentation, unbound::TickPoint now,
                    SDL_FColor effect_color);

/// \brief `state`'s dome as seen from inside its own head (the ego in first person, or a spectator
///   following it in first person). With `D`, `f` and `b` as in `addBucklerDome`, for every ring
///   band `k` of the hemisphere mesh, `addTranslucentHemisphereBand(camera.position,
///   cameraBasis(camera).forward, R (mm), k, effect_color's rgb at bucklerViewDomeBandAlpha(P, k))`:
///   - when `D` is set: `R = D.radius` and `P = bucklerViewDomePalette(effect_color, D.open, f)`;
///   - when `D` is `nullopt` and `b > 0`: `R = bucklerFullDomeShell(state).radius` and
///     `P = bucklerBreakViewPalette(effect_color, b)`;
///   - otherwise nothing.
///   Unlit, no glow, a smooth ramp from clear at the crosshair to a tint toward the screen edges.
///   (Rest of the existing text unchanged.)
void addBucklerViewDome(unbound::render3d::EntityRenderer& entity_renderer,
                        unbound::PlayerState const& state,
                        unbound::AgentPresentation const& presentation, unbound::TickPoint now,
                        unbound::render3d::Camera3D const& camera, SDL_FColor effect_color);
```

`renderer.cpp` `drawBuckler` (internal) Doxygen and behaviour:
- with the dome up: its half disc at `std::lerp(k_buckler_dome_2d_alpha * open, k_buckler_flash_dome_2d_alpha, bucklerFlash(presentation, now))`, then the projector as today;
- with the buckler down and `b = bucklerBreakFlash(presentation, now) > 0`: `bucklerFullDomeShell(state)`'s half disc at `k_buckler_break_dome_2d_alpha * b`, clipped at the feet, with no projector;
- otherwise nothing.

`tools/scene_viewer/scene_runner.hpp` `appendTrace` Doxygen: the event order becomes "damage, deaths, fires, explosions, despawns, melee, deployable_damage, deployable_destroyed, flag, buckler_block". Add: "one `event buckler_block <source_owner> <target_agent> <absorbed> <weapon> <x> <y> <z> <dropped>` line per `events.buckler_blocks` entry in its order. `<weapon>` is `weapon::name(weapon)`, x/y/z are the event's `position` in mm, and `<dropped>` is 0 or 1".

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/render/buckler_flash.hpp` (new) | `//src/unbound/render:buckler_flash` | 0 (new) |
| `src/unbound/animation/buckler_pose.hpp` | `//src/unbound/animation:buckler_pose` | 23 |
| `src/unbound/render/entity_effects.hpp` | `//src/unbound/render:entity_effects` | 18 |
| `src/unbound/render/renderer.cpp` (source only) | `//src/unbound/render:backend_2d` | 10 |
| `src/unbound/render/renderer3d_impl.cpp` (source only) | `//src/unbound/render:backend_3d` | 9 |
| `tools/scene_viewer/scene_runner.hpp` (Doxygen) | `//tools/scene_viewer:scene_runner` | 16 |

No shared header. Size: 10 files:
- `buckler_flash.hpp` (new), `render/BUILD.bazel`;
- `buckler_pose.hpp`;
- `entity_effects.hpp`, `entity_effects.cpp`, `renderer3d_impl.cpp`, `renderer.cpp`;
- `scene_runner.hpp`, `scene_runner.cpp`;
- `tools/scene_viewer/scenes/buckler_c_block_flash.sh` (new).

Three modules: render, animation (one function), tools. That is at the guideline's edge. The animation touch is one geometry function that `bucklerDomeShell` is rewritten on, so the dome's geometry stays in one place instead of being copied into render. About 55 coder turns.

### Derived data

- Kernel hash, snapshot version, wire, replays: unchanged (render and trace only).
- `entity_effects_test.cc` palette tests: unchanged (the `flash` parameter defaults to 0). `buckler_pose` tests of `bucklerDomeShell`: unchanged (same results).
- The trace format gains a line kind at the end. `scene_runner_test.cc` and the `//:smoke` trace scene (`tools/scene_viewer/BUILD.bazel` line 337) have no buckler, so they produce no new line.
- STATUS.md weapons bullet ("nothing consumes them yet (no block feedback)") and P-WPN-69 ("a block shows no flash or sound yet, so watch the bars"): the orchestrator updates both at merge.

## Acceptance criteria

- `src/unbound/render/buckler_flash.hpp` exists as a header-only `cc_library` `//src/unbound/render:buckler_flash`. It has the ten constants, the nine `static_assert`s, and `bucklerFlash` and `bucklerBreakFlash` as documented.
- `bucklerFullDomeShell` exists in `buckler_pose.hpp`, and `bucklerDomeShell` is built on it. The existing `buckler_pose` tests pass unedited.
- In `entity_effects`:
  - `bucklerDomePalette` and `bucklerViewDomePalette` take a trailing `double flash = 0.0`;
  - `bucklerDomeGlow`, `bucklerBreakPalette`, `bucklerBreakGlow` and `bucklerBreakViewPalette` exist, all as documented;
  - the existing `entity_effects_test` cases pass unedited.
- `addBucklerDome` and `addBucklerViewDome` take the presentation after `state` and follow the three cases as documented. All four call sites in `renderer3d_impl.cpp` pass the drawn agent's presentation: `agent.presentation` for agents, `s.ego_presentation` for the ego.
- 2D `drawBuckler` follows the three cases as documented.
- `scene_trace` prints one `event buckler_block` line per `BucklerBlockEvent`, last among the tick's events, in the documented format.
- `tools/scene_viewer/scenes/buckler_c_block_flash.sh` exists as specified in Sequencing step 5, with 10 ms shot times set from the scene's own trace.
- In the rendered shots at 1280x720, for every suit:
  - block run, T the block tick:
    - at T+10 ms the outside dome and the 2D half disc are clearly brighter than at T−10 ms; at T+200 ms they are between the two; at T+500 ms they equal T−10 ms;
    - in first person at T+10 ms the screen edges are tinted more strongly and the image centre is still clear;
  - break run, B the break tick:
    - at B+10 ms the dome is drawn although the buckler is down, brighter than the block run's T+10 shot;
    - at B+80 ms it is fainter;
    - at B+160 ms no dome is drawn.

## Test contract

`bucklerFlash(presentation, now)`:
- Classes:
  - stamp unset → 0;
  - age 0 → 1;
  - stamp after `now` (age −1 ns, −1 s) → 1;
  - age in `(0, k_buckler_flash_duration_ns)` → `1 - age/duration`, strictly decreasing (a quarter, a half, three quarters);
  - age ≥ duration → 0.
- Boundaries: `duration - 1 ns` → > 0; `duration` → 0; `duration + 1 ns` → 0.
- A later stamp gives 1 at its own tick.
- Reads only `last_buckler_block`: setting `last_buckler_break` alone gives 0.

`bucklerBreakFlash`:
- the same classes and boundaries over `last_buckler_break` and `k_buckler_break_flash_duration_ns`;
- setting `last_buckler_block` alone gives 0;
- at the same age its share is below `bucklerFlash`'s for every age in `(0, k_buckler_break_flash_duration_ns)` (shorter flash).

`bucklerFullDomeShell(state)`:
- for a state whose buckler is up and past the setup, every suit, equals `*bucklerDomeShell(state, now)`;
- for a state whose buckler is down, `bucklerDomeShell` is `nullopt` while `bucklerFullDomeShell` gives `open == 1`, the same `radius` as the up state, and `pole == aimDirFromViewAngles(state)`.

`bucklerDomePalette(effect, open, flash)`:
- `flash == 0` equals the two-argument call for `open` in {0, 0.5, 1};
- `flash == 1` gives `k_buckler_flash_dome_alpha` for `open` in {0, 0.5, 1};
- non-decreasing in `flash`;
- rgb is `effect`'s.

`bucklerDomeGlow(open, flash)`:
- `a * glow == R` (float tolerance) over {0.25, 0.5, 1} × {0, 0.5, 1};
- at `flash == 0` it equals `k_glow_peak_buckler_rim / k_buckler_dome_alpha`;
- at `flash == 1`, `a * glow == k_glow_peak_buckler_flash_rim < k_bloom_threshold`;
- `open == 0 && flash == 0` → 0.

`bucklerBreakPalette(effect, flash)`:
- alpha `k_buckler_break_dome_alpha * flash` at {0, 0.5, 1};
- at 1 above `bucklerDomePalette(effect, 1, 1)`'s alpha;
- rgb is `effect`'s.

`bucklerBreakGlow(flash)`: 0 at 0; for `flash` in {0.5, 1}, the palette alpha times it equals `k_glow_peak_buckler_break_rim * flash`; at 1 that product is above `k_glow_peak_buckler_flash_rim`.

`bucklerViewDomePalette(effect, open, flash)`:
- `flash == 0` equals the two-argument call;
- at `flash` in {0.5, 1}, every tone equals the `flash == 0` tone times `1 + (k_buckler_flash_view_gain - 1) * flash`;
- strictly increasing in tone for `open > 0`;
- `bucklerViewDomeBandAlpha` of it is strictly increasing up to band 12.

`bucklerBreakViewPalette(effect, flash)`:
- tone `i` equals `k_buckler_view_dome_alphas[i] * k_buckler_break_view_gain * flash`;
- strictly increasing in tone for `flash > 0`;
- at 1 every tone is above the same tone of `bucklerViewDomePalette(effect, 1, 1)`.

`appendTrace`: a `WorldStepEvents` with two `BucklerBlockEvent`s (`dropped` 0 and 1) writes two `event buckler_block` lines, in order, after every other event line, with the documented fields.

Smoke scenario, through `scene_runner` (parse the light runs of `buckler_c_block_flash.sh` with the scene_script parser, step with `stepScene`, fold with `foldWorldPresentation`, trace with `appendTrace`):
- **Block run:**
  - exactly one tick has an `event buckler_block` line (shooter → ego, `chaingun_s`, dropped 0);
  - the ego's shield and armour fields are unchanged across it;
  - `bucklerFlash` of the ego's folded presentation is 1 at that tick and 0 one `k_buckler_flash_duration_ns` later.
- **Break run:**
  - the first `event buckler_block` line with dropped 1 is at tick B;
  - `bucklerBreakFlash` is 1 at B and 0 at B + `k_buckler_break_flash_duration_ns`;
  - `bucklerDomeShell` of the ego is `nullopt` at B, while `bucklerFullDomeShell` is set.

Do not test: the constants' values, exact alphas beyond the documented relations, pixels.

## Playtest steps

P-WPN-73 Buckler block and break flash. Run `./play --host` as the buckler player and a second `./play --connect 127.0.0.1` on the other team as the shooter (chaingun, then disc launcher). Use testbed, tdm, 3D, 1280x720. The buckler player plays each suit with melee Buckler.
- On the host, raise the buckler and face the shooter:
  - first person (`self_view` med): each hit brightens the tint toward the screen edges for a moment, and the crosshair area stays clear. Under chaingun fire it stays lit;
  - third person (C): the dome flares and fades within about half a second;
  - turn your back: the shield flashes as before and the dome does not.
- Stay raised under chaingun fire until the buckler breaks. On the breaking hit, the dome pops brighter than any block flash and is gone within a fifth of a second, in first and third person.
- Swap roles (the host shoots, the joiner raises). On the host, the joiner's dome flares on every blocked hit and pops when it breaks.
- 2D (`render_mode 2d` in the graphics settings, the host's view): the half disc brightens on a block and pops on the break.
- Wrong:
  - no flare;
  - the crosshair area clouded in first person;
  - the flare lingering after the hits stop;
  - a flare on hits from behind;
  - no pop on the break;
  - a pop when the buckler is lowered, drained by jetting or dropped by firing.
- Over-corrected: the block flare hides the shooter in first person; the break pop leaves a lasting bloom halo.
- Judge for the developer: are 400 ms and 150 ms the right lengths, and does the break read as distinct from a block?

(The joiner's own view of remote blocks follows with PLAN-buckler-block-net.)

## Sequencing

1. Leaf:
   - add `src/unbound/render/buckler_flash.hpp` and its `cc_library` `buckler_flash` in `src/unbound/render/BUILD.bazel`;
   - `visibility = ["//visibility:public"]`;
   - deps `//unbound/common:units`, `//unbound/state:agent_presentation`, `:glow_tuning`, `:entity_visual_tuning`.

   Builds alone, once PLAN-buckler-break-stamp is on `main` (it reads `last_buckler_break`).
2. Geometry: add `bucklerFullDomeShell` in `buckler_pose.hpp` and rewrite `bucklerDomeShell` on it. Builds alone.
3. `entity_effects`:
   - add `:buckler_flash` to `entity_effects`' deps;
   - add the `flash` parameters, `bucklerDomeGlow` and the three break functions;
   - add the presentation parameter and the three cases to `addBucklerDome` and `addBucklerViewDome`;
   - update the four `renderer3d_impl.cpp` call sites in the same commit (otherwise the tree does not build).
4. 2D: add `:buckler_flash` to `backend_2d`'s deps; implement `drawBuckler`'s three cases; update its Doxygen.
5. Scene tooling:
   - `scene_runner.cpp` `appendTrace` writes the `event buckler_block` lines after the flag lines. Include `unbound/common/weapon/weapons.hpp` and add `//unbound/common:weapon` to `scene_runner`'s deps. Update the `appendTrace` Doxygen.
   - Add `tools/scene_viewer/scenes/buckler_c_block_flash.sh`, modelled on `buckler_b_dome.sh`:
     - per suit: light `buckler,pistol,disc_launcher_s` slot 2; medium `buckler,pistol,chaingun_s,chaingun_m` slot 3; heavy `buckler,shotgun,chaingun_s,disc_launcher_m,mortar` slot 3;
     - common arguments: `--map flat --ego-team 1 --agent "suit=light,team=2,x=4240,y=0,yaw=180,weapons=sword;chaingun_s"`, views `first`, `third`, `front`, `2d` at `--size 1280x720`.
     - **Block run:** `--do "melee_hold:1000@100,1:aim_at:0@0,1:switch:1@0,1:fire@500"`, `--at T-10,T+10,T+200,T+500`. Find T by running `scene_trace` with the same arguments and reading the tick of its `event buckler_block` line (expected 500 to 510 ms: same range and round as `shield_flash_a_t0.sh`, about 505 ms).
     - **Break run:** `--do "melee_hold:7000@100,1:aim_at:0@0,1:switch:1@0,1:fire_hold:6000@500"`, `--at B-10,B+10,B+80,B+160`. Find B by running `scene_trace` and reading the tick of the first `event buckler_block` line ending in `1` (dropped). Expected roughly 1.5 s light, 2.5 s medium, 4.5 s heavy: a full pool at 2 energy per hitpoint under one `chaingun_s` round per 67 ms. The trace decides.
     - Write the resulting literal times into the script, rounded to 10 ms multiples, per suit where they differ. The header comment says what each shot shows (the acceptance criteria above) and what is wrong.
6. Render the scene, and put the shots under `generated/sv/buckler-block-flash/` for the art review.

Parallel:
- PLAN-buckler-break-stamp must be merged first.
- With PLAN-buckler-block-marker it shares only `render/BUILD.bazel` (different targets) and `renderer3d_impl.cpp` (marker: lines 681-685; this plan: 1569-1689).
- No shared file with PLAN-buckler-block-sounds.

## Out of scope / follow-ups

The block feedback series:
- **PLAN-buckler-break-stamp** (before this plan): `last_buckler_break`.
- **PLAN-buckler-block-marker**: the attacker's hit marker in buckler blue on a tick whose only hit was blocked, with the shared predicate `blockedHitFor` in `net/game_events.hpp`.
- **PLAN-buckler-block-sounds**: a positional block sound and an attacker cue (needs the marker plan's `blockedHitFor`).
- **PLAN-buckler-block-net**: `NetEventKind::k_buckler_block` (carrying `dropped`, so joiners stamp breaks too) and `HitConfirmData::blocked`. To be planned once the plans above land.
- A "buckler broke" sound for `dropped` (the sounds plan leaves it out).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers: block band 0 0.003 → 0.010, edge 0.11 → 0.33, rim 0.45·open → 0.85 < 1.0; break edge 0.55, band 0 about 0.017, rim 1.25 > 0.85, alphas 0.7 > 0.4 and 0.8 > 0.5, 150 ms < 400 ms.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none. The scenes' block and break ticks are read by the coder from `scene_trace` (step 5) instead of being assumed.
- [x] Playtest and issue IDs are free or exist (P-WPN-73 free; issue 26-11-07-03 exists); scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; no shared header; 10 files, three modules (justified above).
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
