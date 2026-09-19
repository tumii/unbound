# PLAN-minimap-symbols: the light suit is a dot; agent symbols are true to scale with a readable floor

Status: ready
High pair: no
Sequence: 7 of 12 from `polishing-and-overcharge.md` (after PLAN-flag-carrier-load).
Backlog source: docs/backlog/polishing-and-overcharge.md ("minimap: change light's symbol to dot (from triangle); scale symbol to be at least the size of an `em` (lower case letter, readable) and at maximum the actual occupancy of the ego capsule (ego radius on minimap scale)")
Concept sources: csvs/unbound - hud.csv minimap row (agents shown by class on the minimap); csvs/unbound - numbers - armors.csv (suit sizes via `suitRadiusMm`).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The light suit's triangle reads as a ring or a heading arrow at minimap size; it becomes a plain filled dot. Agent symbols stop being a fixed pixel size: they are drawn at the capsule's real footprint on the map's scale, and never smaller than one readable lowercase letter, so zooming the minimap in shows true occupancy and zooming out keeps everyone visible.

## Scope

- In: `overviewSuitGlyph` light branch (dot); a new pure radius rule `overviewAgentRadiusPx`; both consumers (`render/hud.cpp` minimap + map screens, `render/renderer.cpp` 2D bird's-eye) switch to it; the browser watch canvas in `serve` if it draws the same glyphs (grep `has_triangle`/triangle in `serve/config_server.cpp`; mirror the dot there, keep its sizing).
- Out: shots/blasts/flag pennant sizing, heading tick, team/viewer rings (thickness unchanged), ISSUES "Minimap-again leftovers" (a)-(h), the minimap's own 180 px default.

## Current state

- `render/minimap_layout.hpp`: `k_overview_suit_radius_px{3.5, 4.5, 5.5}`, `overviewSymbolScale(view)`, `overviewSuitRadiusPx(suit, symbol_scale)`, `OverviewSuitGlyph{has_triangle, triangle[3], segments, disc_radius_px, disc_grown}`, `overviewSuitGlyph(suit, radius_px, scale)` with the legibility floors `k_overview_glyph_min_px = 8.5` etc., `overviewGlyphRingPx`. `OverviewView::pixels_per_mm`.
- Consumers: `render/hud.cpp` L882 (radius) and L1380-1385 (glyph, `has_triangle` branch draws a filled triangle); `render/renderer.cpp` L207/L315.
- ISSUES "Minimap-again leftovers" (e): "the minimap stays 180 px at 1080p so every glyph is relatively half the size" — partly answered by the em floor.

## Design

Module: `render:minimap_layout` (pure), `render:hud`, `render:backend_2d`. No new edge (`minimap_layout` already reads `physics:types` for `SuitType`; add `physics/suit.hpp` include for `suitRadiusMm` if missing — same target).

- "em" (draft: "lower case letter, readable"): the x-height of the HUD font, taken as `0.5 * font_size_px`; the caller passes `ImGui::GetFontSize()`. `k_overview_em_per_font = 0.5f` lives in `minimap_layout.hpp` (typographic rule of thumb; engineering).
- `overviewAgentRadiusPx(suit, view, font_size_px) = max(k_overview_em_per_font * font_size_px / 2, suitRadiusMm(suit) * view.pixels_per_mm)`. The second term is "the actual occupancy" and is the symbol's size whenever it exceeds the floor — that is the draft's maximum: the symbol is never drawn larger than true scale except by the readable floor.
- `overviewSuitRadiusPx` and `k_overview_suit_radius_px` are deleted (no other users after the switch; confirm by grep).
- Light glyph: `OverviewSuitGlyph::has_triangle`/`triangle` are replaced by `has_dot` + `dot_radius_px = k_overview_glyph_extent * r * 0.5`; the consumers draw `AddCircleFilled`. The light branch no longer applies `k_overview_glyph_min_px` (a dot is legible at any size): `disc_radius_px = radius_px`, `disc_grown = false`. Medium and heavy keep their bars and their legibility floors (the heavy stays the largest symbol when zoomed out — class still reads).

### Public API sketch

```cpp
/// \brief Screen radius of an agent's minimap disc: the capsule's real radius at the view's scale
///   (`suitRadiusMm(suit) * view.pixels_per_mm`), but never below half a readable lowercase letter
///   (`k_overview_em_per_font * font_size_px / 2`).
/// \pre `font_size_px > 0`; `view.pixels_per_mm >= 0`.
[[nodiscard]] float overviewAgentRadiusPx(SuitType suit, OverviewView const& view,
                                          float font_size_px);

/// \brief (changed) Light: `has_dot`, `dot_radius_px = k_overview_glyph_extent * radius_px / 2`,
///   no segments, `disc_radius_px == radius_px`, `disc_grown == false` for every `radius_px > 0`.
///   Medium/heavy unchanged.
[[nodiscard]] OverviewSuitGlyph overviewSuitGlyph(SuitType suit, float radius_px, float scale);
```

## Acceptance criteria

- No triangle is drawn for a light suit in the HUD minimap, the map screens or the 2D bird's-eye.
- With `range` small enough that `suitRadiusMm * pixels_per_mm` exceeds the floor, the disc radius equals that product for each suit; whole-map view gives exactly the floor.
- `overviewSuitRadiusPx`/`k_overview_suit_radius_px` are gone; `bazel test //...` green.

## Test contract

- `overviewAgentRadiusPx`: floor class (whole map), true-scale class (zoomed), boundary where both are equal, three suits ordered light <= medium <= heavy in the true-scale class, font size scaling the floor linearly.
- `overviewSuitGlyph`: light -> dot fields as documented for tiny, default and large `radius_px`; medium/heavy existing tests untouched.
- Smoke: scene viewer `inplay_minimap_*` scenes re-shot at 720p and 1080p; art critic checks the dot and the sizes.
- Do not test: `0.5f`, pixel literals.

## Playtest steps

1. 1080p, default minimap, light suit: your symbol is a small filled dot in a ring, about the size of a lowercase letter of the HUD text. Medium: one bar; heavy: two bars.
2. Set the minimap element's `range=50` in the HUD config: symbols grow to the suits' real footprint (heavy clearly fatter than light). Wrong: same size as whole-map view. Over-corrected: symbols covering the flag stand at whole-map view.

## Sequencing

1. `overviewAgentRadiusPx` + tests.
2. Light dot in `overviewSuitGlyph` + tests.
3. Switch `hud.cpp`, `renderer.cpp` (and `serve` JS if it has a triangle); delete the old function and table.

## Open questions

(none)

## Ready checklist (planner)

- [x] API sketch has `\brief`/`\pre`.
- [x] Numbers sourced (em = half the font size, engineering, stated).
- [x] No new dependency edge.
- [x] Simulation untouched.
- [x] Criteria and tests cover the "In" lines.
- [x] Open questions empty.
- Not checked: whether the browser watch canvas draws a triangle (the plan says what to do either way).
