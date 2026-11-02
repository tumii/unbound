# PLAN-deep-plate-seams: one glowing line where a plate laps the next

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-02.md, DEEP armors, "armor plate glow is always a double line -> only the inner line (where one plate goes over the other) shall glow"
Concept sources: `docs/background/deep.md` "Scale mail (the signature). Small, angular, cheap plates, staggered so each laps over the next", "Emissives sit in small status slits". No `guidance/` row or deviation touches the lips.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A lit chevron shows two lines from above: the band on its face and the strip on its step, with an unlit bar between. The glow should be one line at the seam, reading as light from between two plates. The developer chose a bevel: the top edge of a lit plate slants, the slant is the lit line, so it starts at the seam and still reads in a level view, where a step alone is edge-on.

## Scope

- In: every lit seated chevron (`seatedChevron` with `lit`: chest, abdomen, pelvis, tassets, thighs, upper arms, pauldrons) draws one bevelled lit line. `buildShellPlate` gains the bevel; the band and the strip split go.
- Out: `buildChevron`, the shin stack, already one line on its top face; MERC, which has no lips; the heavy's shells (`PLAN-deep-heavy-shells` reuses the bevel); ISSUE 26-10-24-00 items (c) to (g).

## Current state

- `render/plate_mesh.hpp` `ShellPlateShape`: `lip_tone`, `lip_share`, `lip_outer_face`; `buildShellPlate`: the row-0 edge face split at `lip_share`; with `lip_outer_face` the outer face of every row-0 cell lit.
- `render/suit_mesh.cpp`: `k_chevron_lip_band_mm = 6`, `k_chevron_lip_edge_share = 0.3`; `seatedPlate(points, rows, cols, thickness, lip_tone, lip_outer_face)`; `seatedChevron` rows: row 0 at drop 0, row 1 at drop `band`. Only `seatedPlate` sets the two lip fields.
- `generated/sv/armor-6-chest/r2/extra/heavy/strap_front/100.png` shows the double line.
- Glow is the `k_emissive` tone at `k_glow_peak_suit_seam`.
- ISSUE 26-10-24-00 (a), the dashed line from above, has this cause. ISSUE 26-10-24-00 (b) may improve; do not close it by assumption.

## Design

Module touched: `render`. No new dependency edge.

- In the row-0 cells of the inner layer the plate tapers: a row-0 grid point's outer corner lies `lip_edge_thickness` out, not `thickness`. A row-1 corner keeps `thickness`. So the outer face of a row-0 cell is a slant from just over the seam to the plate's face, `band` tall as seen from the front, and from above it is one strip.
- That whole slant and the thin row-0 edge face under it are `lip_tone`. No face is split, so `lip_share` and the split go, and `lip_outer_face` goes.
- A plate with no `lip_edge_thickness` keeps the full thickness and lights only its row-0 edge face when `lip_tone` differs, as `lip_share == 1` does today.
- Vertex count falls for a lit plate (no split).
- `lip_edge_thickness` for a lit chevron: `k_chevron_lip_edge_mm = 0.5` (engineering: thin enough to be no second line, thick enough that no triangle degenerates, so every side quad keeps a real normal). `k_chevron_lip_band_mm` stays: the line's height head-on is unchanged.
- An unlit chevron keeps its square edge: the first chevron of a cascade marks no seam.

### Public API sketch

```cpp
// src/unbound/render/plate_mesh.hpp
/// \brief ... `lip_tone`: the lip's tone (a chevron's seam). `lip_edge_thickness`: unset, the lip
///   is the row-0 edge face alone; set, the inner layer tapers to this thickness at row 0 and the
///   lip is the row-0 edge face and the outer face of every row-0 cell, a slant reading as one line
///   at the seam from the front and from above.
struct ShellPlateShape {
    std::vector<std::array<float, 3>> inner;
    std::vector<std::array<float, 3>> normal;
    int rows = 0;
    int cols = 0;
    float thickness = 0.0f;
    float layer_gap = 0.0f;
    float inset = k_shell_outer_inset;
    float standoff = 0.0f;
    float standoff_half = 0.0f;
    MeshTone tone = MeshTone::k_primary;
    MeshTone standoff_tone = MeshTone::k_undersuit;
    bool double_layer = true;
    MeshTone lip_tone = MeshTone::k_primary;
    std::optional<float> lip_edge_thickness;
};

/// \brief The two layers and four standoffs of `shape`, each a closed hard-edged piece.
/// \pre `rows >= 2`, `cols >= 2`, `inner.size() == normal.size() == rows * cols`, normals unit;
///   `thickness > 0`, `layer_gap >= 0`, `0 <= inset < 0.5`, `standoff >= 0`, `standoff_half > 0`;
///   when set, `0 < lip_edge_thickness <= thickness`. Returns an empty mesh when a size,
///   `thickness`, `standoff_half` or `lip_edge_thickness` condition is violated; a violated
///   `layer_gap`, `inset`, `standoff` or normal condition gives an unspecified mesh.
/// \detail As today, with this lip: a row-0 grid point of the inner layer has its outer corner
///   `lip_edge_thickness` along its normal when that is set, `thickness` otherwise; every other
///   grid point `thickness`. The side face through the row-0 edge of every inner-layer cell of row
///   0 has `lip_tone`, and with `lip_edge_thickness` set so has the outer face of every cell of
///   row 0. Nothing else has `lip_tone`. Every lit corner lies at or below row 1 along the grid,
///   so lit vertices lie between rows 0 and 1. `vertices = 36 (rows - 1)(cols - 1) L + 144
///   [standoff > 0]`, `L = 2` for a double layer, 1 otherwise. Every face stays non-degenerate:
///   each triangle's area is positive when the grid's own cells are. With `double_layer` the
///   outer layer is built as today, on `thickness`. Deterministic.
[[nodiscard]] EntityMeshData buildShellPlate(ShellPlateShape const& shape);

// src/unbound/render/suit_mesh.hpp, buildSuitMeshes contract, the seated chevron clause:
///   - seated chevrons: ... row 0 its top edge at offset `o + 2 t`, row 1 the lip band `b =
///     min(6 mm, h / 3)` further along the chevron at offset `o + 2 t (1 - b / h)`, row 2 `h`
///     further at offset `o`; thickness `t`, lit or unlit: a lit plate tapers to
///     `k_chevron_lip_edge_mm` at row 0, its lip (row 0's outer face and edge face) `k_emissive`, one
///     line at the seam, `36 * 2 * 2K` vertices with `24 K` of them `k_emissive`; an unlit plate is
///     all `k_primary`, `36 * 2 * 2K` vertices. ...
// The `k_chest` clause's "`lip_outer_face`", "`lip_share`" and "within `b + 0.3 t`" sentences
// become: every lit vertex lies within `b` below row 0's inner point at its column, in height.
```

### Blast radius

| Header | Target | Dependents (`rdeps`) |
|---|---|---|
| `render/plate_mesh.hpp` | `//src/unbound/render:plate_mesh` | 30 |
| `render/suit_mesh.hpp` | `//src/unbound/render:suit_mesh` | 24 |

All in the render subtree. Expected size: `plate_mesh.{hpp,cpp}`, `plate_mesh_test.cc`, `suit_mesh.{hpp,cpp}`, `suit_mesh_test.cc`, the scene comment in `tools/scene_viewer/scenes/deep_plates_g_chest_closeup.sh`: 7 files; one module; about 50 coder turns.

## Acceptance criteria

- `ShellPlateShape` has no `lip_share` and no `lip_outer_face`.
- On every DEEP suit every lit seated chevron has `24 K` emissive vertices, all of them between its rows 0 and 1.
- On a lit chevron no vertex of the plate's face below row 1 is emissive.
- On a lit plate the row-0 outer corner stands `lip_edge_thickness` over the inner point, the row-1 corner `thickness`.
- Every clearance and envelope clause of `buildSuitMeshes` holds unloosened, on every suit.
- The MERC meshes are unchanged, vertex for vertex.

## Test contract

- `buildShellPlate`: `lip_edge_thickness` unset, `lip_tone == tone`: every vertex `tone`. Unset, `lip_tone` differs: exactly the row-0 edge faces lit, `6 (cols - 1)` vertices. Set: exactly the row-0 edge and outer faces lit, `12 (cols - 1)` vertices; the outer corners by the documented distance; closed, positive volume, every triangle of positive area. `lip_edge_thickness` equal to `thickness`: geometry equals the unset case. Boundaries: `lip_edge_thickness` 0, negative, above `thickness`: empty mesh.
- `buildShellPlate` vertex count on single and double layers, with and without standoffs, by the documented formula.
- `buildSuitMeshes` DEEP style, each suit: per lit chevron the emissive count and position relation above. The strap plates stay all `k_primary`.
- Smoke: `tools/scene_viewer/scenes/deep_plates_g_chest_closeup.sh generated/sv/deep-plate-seams/closeup` and `tools/scene_viewer/scenes/deep_plates_b_lineup.sh generated/sv/deep-plate-seams/lineup`.
- Do not test: `k_chevron_lip_edge_mm`'s value, the band's mm, pixel appearance.

## Playtest steps

- P-REN-48 `./play`, team DEEP, heavy then medium then light; third person. Orbit from level to steeply above at 1.5 m, then 5 m. Correct: each lit chevron shows one line along the seam under the plate above, unbroken, at every height of the camera. Wrong: two parallel lines from above; a line vanishing in a level view. Over-corrected: a thick bar across each plate. Also check at 50 m that lines do not blink more than before (ISSUE 26-10-24-00 (b)).

## Sequencing

1. `plate_mesh`: add `lip_edge_thickness`, keep `lip_share` and `lip_outer_face` for now; tests of the new field.
2. `suit_mesh.cpp`, contract and test: `seatedPlate` takes `std::optional<float>`, `seatedChevron` passes `k_chevron_lip_edge_mm` when `lit`.
3. `plate_mesh`: remove `lip_share`, `lip_outer_face`, the split and their tests.

Must land before `PLAN-deep-heavy-shells` and `PLAN-pack-ridge-armour`, which use the bevel. Disjoint from `PLAN-funnel-panel-polish`, `PLAN-deep-optic-line`, `PLAN-thruster-tentacles`.

## Out of scope / follow-ups

- ISSUE 26-10-24-00 (a) can close on the critic's word; (b) to (g) stay.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
