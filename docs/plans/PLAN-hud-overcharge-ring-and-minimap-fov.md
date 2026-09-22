# PLAN-hud-overcharge-ring-and-minimap-fov: a steady overcharge ring, and the viewer's FOV on the minimap

Status: ready
High pair: no
Backlog source: docs/backlog/NOW--list-of-minor-findings.md (items "make sure the overcharged effect damage ring is active for the whole duration at good brightness" and "minimap: ego view direction ... two lines ... that show the actual fov")
Concept sources: csvs/unbound - weapons - public summary.csv row ",,(shock),overcharge enemy (see melee); ..."; csvs/unbound - hud.csv (minimap is part of the HUD; no row gives numbers for either change)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Two HUD fixes from playtesting.

1. **Overcharge ring.** While the player is overcharged, the hurt ring around the crosshair stays lit in the overcharge colour at a steady, clearly visible alpha for the whole overcharge, whatever caused it (shock hit or own dash). Today it fades out 400 ms after the last damage, and a dash overcharge with no damage shows no ring at all.
2. **Minimap FOV.** On the HUD minimap, the local viewer's facing is drawn as the two edges of the camera's actual (zoom-aware) horizontal FOV, starting at the viewer ring and pointing outward. This replaces the single line from the disc centre.

## Scope

- In:
  - Hurt ring: a new overcharge alpha term that holds for the whole overcharge. The per-vertex alpha is the larger of the damage term and the overcharge term.
  - Minimap: new pure `minimapFovRays`; a new `HudState::viewer_fov_deg` filled by the 3D backend with this frame's live FOV; `drawMinimapAgent` draws the two rays when both viewer overrides are set.
- Out:
  - The compass element's FOV. It keeps `HudState::fov_deg`, the config rest value.
  - The map-select screen, the 2D backend, the 3D side view and the fly camera. None of them shows the ego's own perspective FOV, so the single heading tick stays.
  - A followed remote agent: no view yaw on the wire, so the velocity tick stays.
  - Moving the fallback tick's start to the disc rim (ISSUES "Minimap-symbols leftovers" (a)); a follow-up.
  - Any colour change: `k_overcharge_color` stays as it is.
  - The world-space suit outline and the HUD bar pulses.

## Current state

- `src/unbound/render/hurt_ring.hpp` (`:hurt_ring`, pure, deps `physics:types` + `core`):
  - `hurtRingAlpha(state)`: `k_hurt_ring_peak_alpha` (0.45) × (1 − t)² over `k_hurt_ring_duration_ns` (400 ms) since `last_damage`; 0 when `armor <= 0`.
  - `hurtRingRadialFactor`, `hurtArcWeight`, `hurtArcScreenAngle`.
  - `hurtRingUsesOverchargeColor(state) == isOvercharged(state)`.
- `src/unbound/render/hud.cpp`:
  - `drawHurtRing` (~l.441) returns early while `hurtRingAlpha == 0`.
  - Per-vertex alpha = `ring_alpha * radial * weight`.
  - Called from `drawCrosshairElement` (~l.1010) in both backends. In the 2D view there is no yaw, so weight = 1.
- `src/unbound/render/minimap_layout.hpp` (`:minimap_layout`, pure):
  - `minimapHeadingDirection(agent, viewer_heading_yaw)` returns a world unit (x, y).
  - `overviewSuitGlyph(...)` gives `.disc_radius_px`; `overviewGlyphRingPx`; `OverviewScreenPoint {x, y}`.
  - `k_overview_heading_tick_factor = 2.5`.
- `hud.cpp` minimap drawing:
  - `drawMinimapAgent` (~l.1156) scales the heading to `2.5 × radius` and hands it to `drawOverviewAgentSymbol` (~l.1672).
  - `drawOverviewAgentSymbol` draws the viewer ring at `disc_radius_px + 1.5 × scale` and the tick as a line from the centre.
  - Called for the viewer at ~l.1270 with `hud_state.viewer_heading_yaw_override`.
- `src/unbound/render/view_state.hpp` `HudState`:
  - `viewer_heading_yaw_override` (~l.248) is set in `renderer3d_impl.cpp` ~l.421 from `s.look_heading_yaw` while the ego has a body and does not follow. The 2D backend sets it from the aim direction (`renderer2d_impl.cpp` ~l.182).
  - `fov_deg` (~l.294) is the config rest FOV for the compass.
- `renderer3d_impl.cpp` ~l.375: `double const fov_deg = render::advanceFovTransition(&m_fov, ...)` is this frame's live horizontal FOV. It is computed earlier in the same frame than the HUD build at ~l.421.
- ISSUES: "Overcharge-visuals leftovers" (d) (the ring 1 px at 25 m concerns the suit outline, not this HUD ring); "Minimap-symbols leftovers" (a) (tadpole tick). Neither is closed by this plan. (a) is only reduced for the 3D viewer, whose tick is replaced.

## Design

Modules: `render` only. `:hurt_ring` and `:minimap_layout` (pure leaves) plus `:hud`, `:api` (`view_state.hpp`) and `:backend_3d`. No new BUILD edges: `:hud` already depends on both leaves.

### Overcharge ring

- `k_overcharge_ring_alpha = 0.6f` in `hurt_ring.hpp`.
  - Source: engineering choice. It is above the damage peak 0.45 so the steady state reads as its own cue, and below 1 so the crosshair region is not hidden.
  - Playtest judges "good brightness". The single constant is the knob.
- `overchargeRingAlpha(state)` = `k_overcharge_ring_alpha` while `isOvercharged(state) && state.armor > 0`, else 0.
  - Constant over the overcharge: no fade and no dependence on `last_damage`.
  - It covers every overcharge source because it reads only `isOvercharged`. After PLAN-dash-energy-and-magazine-swap, a dash overcharges for the suit's `dashOverchargeNs()` (up to 3.2 s on the heavy).
- `hurtRingVertexAlpha(damage_alpha, arc_weight, overcharge_alpha, radial_factor)` = `clamp(max(damage_alpha * arc_weight, overcharge_alpha) * radial_factor, 0, 1)`.
  - The overcharge term is uniform around the circle. Directional damage during overcharge still brightens its arc when `damage_alpha * arc_weight` exceeds the floor.
- `drawHurtRing`:
  - Early-return only when both `hurtRingAlpha(snap)` and `overchargeRingAlpha(snap)` are 0.
  - Per vertex, use `hurtRingVertexAlpha`.
  - The colour choice is unchanged (`hurtRingUsesOverchargeColor`). While overcharged the whole ring, damage arc included, is `k_overcharge_color`, as today.

### Minimap FOV

- `HudState::viewer_fov_deg` (`std::optional<double>`, `view_state.hpp`, next to `viewer_heading_yaw_override`).
  - `renderer3d_impl.cpp` sets it to this frame's `fov_deg` (the `advanceFovTransition` result) when two things hold together:
    - the condition that sets `viewer_heading_yaw_override` (playing, ego has a body, not following);
    - the camera is the ego's own perspective view: `s.view_mode != ViewMode::k_side && !s.fly_active`, the same pair `aim_hud` uses at ~l.413.
  - Otherwise `nullopt`. In the side camera or the fly camera, the ego's FOV is not what is on screen, so the minimap keeps its single tick there.
  - The 2D backend never sets it.
- `minimapFovRays(heading_x, heading_y, horizontal_fov_deg, inner_radius_px, outer_radius_px)` in `minimap_layout.hpp/.cpp`, pure.
  - Returns two segments as screen offsets from the disc centre (screen y down, the same world→screen flip `overviewToScreen` uses).
  - `[0]` is the left edge, the heading rotated by +fov/2 in world yaw (counter-clockwise seen from above, toward world +y for heading +x). `[1]` is the right edge, rotated by −fov/2.
  - Each segment runs from `inner_radius_px` to `outer_radius_px` along its edge direction.
- `k_overview_fov_ray_length_factor = 2.5f` in `minimap_layout.hpp`.
  - Engineering choice: the same length as today's tick, `k_overview_heading_tick_factor`, but measured from the viewer ring outward.
  - Ray length = `k_overview_fov_ray_length_factor * radius`.
- `drawMinimapAgent(draw_list, view, agent, scale, viewer_heading_yaw, viewer_fov_deg)` gains the FOV argument. The viewer call passes `hud_state.viewer_fov_deg`; the non-viewer calls pass `nullopt`.
  - When `agent.is_viewer` and both optionals are set and the heading is non-zero:
    - `glyph = overviewSuitGlyph(agent.suit, radius, scale)`.
    - `inner = glyph.disc_radius_px + 1.5f * scale + overviewGlyphRingPx(glyph, k_overview_viewer_ring_px, scale)`, just outside the viewer ring's line.
    - `outer = inner + k_overview_fov_ray_length_factor * radius`.
    - `fov = std::clamp(*viewer_fov_deg, 1.0, 179.0)`.
    - Draw both rays with `AddLine`, white, thickness `1.5f * scale` (today's tick style).
    - Pass heading (0, 0) to `drawOverviewAgentSymbol` so no centre tick is drawn.
  - Otherwise, today's path is unchanged.
- `drawOverviewAgentSymbol`'s signature and behaviour are unchanged. The map-select screen is unaffected.

### Public API sketch

```cpp
// src/unbound/render/hurt_ring.hpp

/// The overcharge ring's steady alpha (before the radial shape): engineering choice, above the
/// damage flash's `k_hurt_ring_peak_alpha` so a held overcharge reads as its own state.
inline constexpr float k_overcharge_ring_alpha = 0.6f;

/// \brief The overcharge part of the ring for `state`: `k_overcharge_ring_alpha` while
///   `isOvercharged(state)` and `state.armor > 0`, else 0.
/// \detail Constant for the whole overcharge -- independent of `last_damage`, of the time left
///   and of what caused the overcharge (a shock hit or the agent's own dash). Pure.
[[nodiscard]] constexpr float overchargeRingAlpha(unbound::PlayerState const& state);

/// \brief One ring vertex's alpha: `clamp(max(damage_alpha * arc_weight, overcharge_alpha) *
///   radial_factor, 0, 1)`.
/// \detail The damage flash keeps its bearing arc (`arc_weight`, 1 without a view yaw); the
///   overcharge term is uniform around the circle, so while overcharged the ring never drops
///   below `overcharge_alpha * radial_factor` anywhere. Both terms share the radial shape
///   (`hurtRingRadialFactor`), so the ring still has no hard edge at either radius.
/// \pre every argument >= 0.
[[nodiscard]] constexpr float hurtRingVertexAlpha(float damage_alpha, float arc_weight,
                                                  float overcharge_alpha, float radial_factor);
```

```cpp
// src/unbound/render/minimap_layout.hpp

/// Length of each minimap FOV ray, in multiples of the agent's disc radius, measured outward from
/// the viewer ring -- engineering choice, today's heading-tick length.
inline constexpr float k_overview_fov_ray_length_factor = 2.5f;

/// \brief One edge of the viewer's field of view on the minimap, in screen offsets from the disc
///   centre (screen y down).
struct MinimapFovRay {
    OverviewScreenPoint from;
    OverviewScreenPoint to;
};

/// \brief The two edges of a `horizontal_fov_deg` wide field of view centred on the world-space
///   facing (`heading_x`, `heading_y`), as screen offsets from the disc centre. Pure.
/// \detail `[0]` is the left edge: the facing rotated by +fov/2 in world yaw (render/camera3d.hpp:
///   increasing yaw turns from world +x toward world +y); `[1]` the right edge, rotated by -fov/2.
///   Each ray starts `inner_radius_px` from the centre and ends `outer_radius_px` from it along its
///   edge. World (x, y) maps to screen (x, -y), the same flip `overviewToScreen` applies, so the
///   bisector of the two rays is the facing's own screen direction and the angle between them is
///   the fov.
/// \pre (`heading_x`, `heading_y`) has unit length; 0 < `horizontal_fov_deg` < 180;
///   0 <= `inner_radius_px` < `outer_radius_px`.
[[nodiscard]] std::array<MinimapFovRay, 2> minimapFovRays(double heading_x, double heading_y,
                                                          double horizontal_fov_deg,
                                                          float inner_radius_px,
                                                          float outer_radius_px);
```

```cpp
// src/unbound/render/view_state.hpp, in HudState

/// \brief The local viewer's live horizontal field of view in degrees (this frame's FOV glide,
///   zoom included), for the minimap's FOV rays on the viewer's own row. Set by the 3D backend
///   only while `viewer_heading_yaw_override` is set AND the camera is the ego's own perspective
///   view (not the side view, not the fly camera); `nullopt` otherwise and always in the 2D
///   backend -- the minimap then keeps its single heading tick.
std::optional<double> viewer_fov_deg;
```

## Acceptance criteria

1. While `isOvercharged(snap)` and `armor > 0`, `drawHurtRing` draws on every frame of the overcharge, with or without recent damage. At every vertex the alpha is at least `k_overcharge_ring_alpha * radial_factor`.
2. When not overcharged, the ring behaves exactly as before: damage fade and bearing arc.
3. The overcharge ring ends on the first frame `isOvercharged` is false. There is no linger.
4. In the 3D backend, with the ego alive and not following, the minimap viewer shows two white rays and no centre tick. The rays start just outside the viewer ring, the angle between them equals the current (zoomed) horizontal FOV, and their bisector is the camera's facing.
5. The minimap symbol is unchanged (single tick) in these cases: the 2D backend, the 3D side view (`ViewMode::k_side`), the fly camera, a followed remote, and the map-select screen.
6. Criteria 1 and 4 hold at 1280×720 and 1920×1080, for each of the three suits: the ring radii scale with the viewport height, and the ray inner radius follows each suit's glyph disc.
7. `bazel test //...` is green. No new BUILD edge; `scripts/dependency-graph.sh --check` passes.

## Test contract

- `overchargeRingAlpha` (`hurt_ring_test.cc`), classes:
  - Not overcharged → 0.
  - Overcharged and `armor > 0` → `k_overcharge_ring_alpha`: at the first overcharged tick, mid-way, and at the last positive nanosecond (1 ns remaining).
  - Overcharged and `armor <= 0` → 0.
  - The result is independent of `last_damage` (unset, fresh, old).
  - Boundary: `overcharge_remaining_ns` 0 versus 1 ns.
- `hurtRingVertexAlpha`:
  - Damage dominates → `damage * weight * radial`.
  - Overcharge dominates → `overcharge * radial`.
  - `radial_factor` 0 → 0.
  - Clamp: inputs whose product exceeds 1 → 1.
  - Equality of the two terms gives the same value from either side.
  - Arguments < 0 are undefined (\pre); do not test.
- `minimapFovRays` (`minimap_layout_test.cc`):
  - For headings along +x, +y and a diagonal, and FOVs of 60, 90 and 110:
    - Each `from` has length `inner` and each `to` has length `outer`.
    - The angle between the two ray directions equals the FOV.
    - Their bisector, un-flipped (screen y → −y), equals the heading.
    - `[0]` lies counter-clockwise of the heading in world terms. Checked via the world-space cross product sign of heading × ray0 > 0.
  - Boundary: `inner == 0` is allowed (rays start at the centre).
  - Violations (non-unit heading, FOV ≤ 0 or ≥ 180, inner ≥ outer) are undefined; do not test.
- Smoke (`scene_viewer`, the art critic's pictures):
  - (a) A light suit hit by a shock grenade: frames at 100 ms and 900 ms after the hit show the cyan ring at similar brightness. A medium dashing (`move:f:60@480,dash@500`) shows it too, with no damage.
  - (b) The HUD minimap in first person at FOV 90 and after a zoom to 45 shows a visibly narrower wedge.
  - Both at 720p and 1080p.
- Must not be tested: the literal 0.6, the ray-length factor, pixel positions in screenshots, ImGui draw calls.

## Playtest steps

1. **Overcharge ring** (`./play`, testbed, first person). Throw a shock grenade at your own feet, or take a shock-lance hit from a bot, then separately dash once with a light and once with a heavy.
   - Correct: a steady cyan ring around the crosshair for the whole overcharge (~1 s shock; ~0.6 s light dash; ~3.2 s heavy dash). It disappears exactly when the energy bar starts refilling. A normal red damage flash still fades and points at its source when not overcharged.
   - Wrong: the ring fades within half a second, or does not appear after a dash.
   - Over-corrected: the ring is so bright it hides targets inside it. Tune only `k_overcharge_ring_alpha`.
2. **Minimap FOV** (3D, first and third person, default FOV 90, then hold Middle Mouse, `bind_fov_hold_in`, which zooms to `fov_min_deg`; Z toggles first/third person).
   - Correct: two thin white lines from just outside your ring outward, opening like the view cone. They turn with the mouse and narrow while zoomed.
   - In the 2D side view (X, `bind_toggle_slice_view`), the old single tick remains.
   - Wrong: the lines start at the disc centre, or the wedge is mirrored (left edge on the right).

## Sequencing

Each step builds and tests green on its own.

1. `hurt_ring.hpp`: add `k_overcharge_ring_alpha`, `overchargeRingAlpha` and `hurtRingVertexAlpha`, with tests.
2. `hud.cpp` `drawHurtRing`: early return and per-vertex alpha through the new functions. Update its Doxygen.
3. `minimap_layout.hpp/.cpp`: `k_overview_fov_ray_length_factor`, `MinimapFovRay` and `minimapFovRays`, with tests.
4. `view_state.hpp`: `HudState::viewer_fov_deg`. Set it in `renderer3d_impl.cpp` next to `viewer_heading_yaw_override`.
5. `hud.cpp` `drawMinimapAgent`: new argument and the ray drawing. Update both call sites and the `drawOverviewAgentSymbol` doc sentence about the HUD minimap's tick source.
6. `scene_viewer` pictures for the art critic (smoke (a) and (b)).

Run after PLAN-dash-energy-and-magazine-swap (the dash durations the ring shows). No file overlap with the other plans of the night.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (0.6 and 2.5 are stated engineering choices with a playtest knob; FOV from the live glide).
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants hold (render only; reads `PlayerState`, never writes).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
