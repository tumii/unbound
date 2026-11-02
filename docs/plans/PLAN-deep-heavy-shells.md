# PLAN-deep-heavy-shells: large chevron shells with a glow underneath

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-02.md, DEEP armors, "heavy: the additional armor plates shall be much larger.", "the breast shell shall go over the full breast and be formed like on curved large chevron", "the shin shell is also one thick chevron plate that goes from the feet to over the knees", "all large shells shall have a glow in the inside side"
Concept sources: `docs/background/deep.md` "Heavy. \"More plates, more servos\": the full medium suit, every scale plate kept, plus a few large, double-layered shell plates bolted on over chest, shoulders, chin and lower face, shins and boots ... Brackets and standoffs show; the scale plates show at the shell edges ... Read order: shell, then scale mail, then mechanical detail; fewer, bigger masses." `docs/background/suit.md` "The heavy ... Its bulk comes from shape, not height." No `guidance/` row or deviation touches the shells.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

Depends on `PLAN-deep-plate-seams` (the bevel).

## Goal

The heavy should read as shell first: two big chevron masses, breast and shin, not a small rectangle and a gaiter. Each shell gets light leaking from under it, which gives the suit its read at range now that the chest shell covers the cascade's lips.

## Scope

- In: chest shell one curved chevron over the full breast. Shin shell one chevron from the foot to over the knee. On all five DEEP shells (chest, shoulder, shin, boot, chin plates): a glowing underside and a thin bevelled glowing rim line, the developer's choice.
- Out: the size of the shoulder, boot and chin shells (the draft names breast and shin; judge them after this lands); MERC's shells (they call no new field and stay unchanged); ISSUE 26-10-21-19 (b) to (d).

## Current state

- `render/suit_mesh.cpp` `chestShell`: `k_chest_shell_rows` 4 x `k_chest_shell_cols` 5, rows from 0.55 hy to -0.35 hy, columns across 0.6 hx(y), offset `g_s + 4 t + k_shell_gap`, two layers of `k_chest_shell_layer`, standoffs `3 t + k_shell_gap`.
- `shinPlates`: `k_shin_shell_from` 0.2, `k_shin_shell_to` 0.8 of `L`, `k_shin_shell_half_arc` 0.3 pi, 4 rows x 5 columns, radius `r(x) + 4 t + k_shell_gap`.
- `bootShell`, the shoulder shell and `chinShell` each fill a `ShellPlateShape` and call `buildShellPlate` with `double_layer` true.
- `armorReach`: "the shell already fills the full-inflation envelope" (ISSUE 26-10-21-19 (e)), so a shell may grow sideways and lengthwise, never further out.
- `render/plate_mesh.hpp` after `PLAN-deep-plate-seams`: `lip_edge_thickness`.
- `buildSuitMeshes` clauses that bind: torso clearance (columns, stows, orb cavities), `k_shin` thruster clearance, "No other `k_emissive` vertex".

## Design

Module touched: `render`. No new dependency edge. Both shells stay double layer, because `deep.md` asks for it and a double layer is what "thick" draws as: same `thickness` and `layer_gap`, outer layer inset as today.

`ShellPlateShape` gains two fields, used by the five DEEP shells:
- `underside_tone`, unset by default: the tone of the inner layer's inner face.
- `rim_band_mm`, 0 by default: above 0, `buildShellPlate` first refines the grid by one line `rim_band_mm` in from each of the four edges, placed by bilinear interpolation along the grid's own chords, and gives every boundary grid point an outer corner at `lip_edge_thickness`, the outer face of every cell in the boundary ring lit, the outward side faces lit. `rim_tone` is `lip_tone`. The lit side faces are a deliberate difference from a seated chevron, whose row-0 edge face stays dark so that stacked lines do not fuse from above: shells do not stack, and the lit edge joins the slant to the lit underside, so the rim reads as light leaking from under the plate.
- The two features of a shell: `underside_tone = lip_tone = k_emissive`, `rim_band_mm = k_shell_rim_band_mm`, `lip_edge_thickness = thickness - chevronLipRise(thickness)`, per shell. `chevronLipRise` is in the anonymous namespace of `suit_mesh.cpp`, where the shell builders are; it caps `k_chevron_lip_rise_mm` (`plate_mesh.hpp`) at half the plate.

Numbers (engineering; shares read from the draft's "full breast", "feet to over the knees", and bounded by the clauses above):
- `k_shell_rim_band_mm = 5`.
- Chest: rows 5, cols 9, so the plate follows the chest's curve. Half reach `0.9 hx(y)`, so scale plates show at its edges. Ends' height `y_e = hy - ρ / 4`. `D = k_chevron_drop_slope * reach at y_e` (0.35, the cascade's). Lower edge of the point at `-0.85 hy`.
- Chest grid: column `j`, `c = |j - 4| / 4`. `top(c) = y_e - D (1 - c)`, `bottom(c) = -0.85 hy + D c`, so at every row the centre lies `D` below the wing ends. Row `i` at `y_ij = top(c) - (top(c) - bottom(c)) i / 4`, `x_ij = (-1 + j / 4) * 0.9 hx(y_ij)`. Front casts at the offset of today.
- Shin: rows 6, cols 9, half arc `0.36 pi` (65 degrees: wider than today, narrow enough to keep off the heavy's foot pods). If the `k_shin` thruster clearance fails at the ankle, taper the half arc linearly from `0.36 pi` at row 0 to `0.3 pi` at row 5, today's arc; never carve the plate or loosen the clause. Along-coordinate from `x_top = -L / 6`, as far above `a` as the shin chevrons, to `x_b = L`. Up-pointing: `D = 0.2 L`, `c = |j - 4| / 4`, `top(c) = x_top + D c`, `x_ij = top(c) + (x_b - top(c)) i / 5`.
- Shin radius `r(x) + 4 t + k_shell_gap`, `r` clamped to `R_a` above `a`, normals radial. Posts as today, `3 t + k_shell_gap`; above `a` a post may end short of the greave, which is accepted because a post shows there by design.

Emissive draws in the player colour at the suit seam glow, as the lips do.

### Public API sketch

```cpp
// src/unbound/render/plate_mesh.hpp
/// \brief The band (mm) of a shell plate's glowing rim, seen from the front.
inline constexpr float k_shell_rim_band_mm = 5.0f;

/// \brief ... `underside_tone`: set, the tone of the inner layer's inner face, the side a shell
///   turns to the body. `rim_band_mm`: above 0, the whole outline is a lip: see `buildShellPlate`.
struct ShellPlateShape {
    // ... as after PLAN-deep-plate-seams
    std::optional<MeshTone> underside_tone;
    float rim_band_mm = 0.0f;
};

/// \brief The two layers and four standoffs of `shape`, each a closed hard-edged piece.
/// \pre as today, and `rim_band_mm >= 0`; `rim_band_mm > 0` needs `lip_edge_thickness` set and a
///   band below half of the shortest row and column chord. A violated `rim_band_mm` condition
///   returns an empty mesh.
/// \detail As today, and:
///   - with `underside_tone` set, the inner face of every inner-layer cell has that tone (6
///     vertices per cell); the count is unchanged; the outer layer and the standoffs keep theirs;
///   - with `rim_band_mm > 0`, the grid is first refined: for each of the four edges one line of
///     grid points `rim_band_mm` from the edge along the chords between neighbouring rows or
///     columns, points and normals interpolated linearly, normals renormalised, so `rows' = rows +
///     2`, `cols' = cols + 2`, and every count below holds on `rows'`, `cols'`. The outer layer
///     and the standoffs are placed on the unrefined parameters, as today. Then every boundary
///     point of the inner layer has its outer corner `lip_edge_thickness` out, and in every cell
///     that has a boundary point the outer face and every side face on the boundary have
///     `lip_tone`. Row 0 is no longer special. Nothing else has `lip_tone`. So the shell's outline
///     is one closed lit line, at most `rim_band_mm` wide, seen from the front.
///   `vertices = 36 (rows' - 1)(cols' - 1) + 36 (rows - 1)(cols - 1) [double layer] + 144
///   [standoff > 0]`.
[[nodiscard]] EntityMeshData buildShellPlate(ShellPlateShape const& shape);

// src/unbound/render/suit_mesh.hpp, buildSuitMeshes contract:
//  `k_chest` clause, shell: then with `A.chest_shell` the shell, one curved chevron over the
//    breast: 5 rows x 9 columns; column `j`, `c = |j - 4| / 4`; reach `0.9 hx(y)`; ends' height
//    `y_e = hy - ρ / 4`, `D = k_chevron_drop_slope` times the reach at `y_e`; `top(c) = y_e - D (1
//    - c)`, `bottom(c) = -0.85 hy + D c`; row `i` at `top(c) - (top(c) - bottom(c)) i / 4`; `x_j =
//    (-1 + j / 4)` times the reach at that row's height; front casts at offset `g_s + 4 t +
//    k_shell_gap`; two layers of `k_chest_shell_layer` `k_shell_layer_gap` apart, inset
//    `k_shell_outer_inset`, `standoff = 3 t + k_shell_gap`, `standoff_half =
//    k_shell_standoff_half_share t`, standoffs `k_undersuit`, the shell's glow as below.
//  `k_shin` clause, shell: one up-pointing chevron from over the knee to the foot: 6 rows x 9
//    columns; `x_top = -L / 6`, `D = L / 5`, `c = |j - 4| / 4`, `top(c) = x_top + D c`, row `i` at
//    `x_ij = top(c) + (L - top(c)) i / 5`; `φ_j = 0.36 π (-1 + j / 4)` from `f` toward `s`; `p_ij
//    = a + x_ij u + (r(x_ij) + 4 t + k_shell_gap)(cos φ_j f + sin φ_j s)`, `r` clamped to `R_a`
//    above `a`; `n_ij` that radial direction; `thickness = t`, the rest as today.
//  New clause: the shell's glow: the chest, shoulder, shin and boot shells and both chin plates
//    have `underside_tone = lip_tone = k_emissive`, `lip_edge_thickness = t - r` with `r` the
//    shell's capped bevel rise,
//    `rim_band_mm = k_shell_rim_band_mm`; so with the seated chevrons' lips these are the only
//    `k_emissive` armour vertices. Those shells' vertex counts follow `buildShellPlate`.
```

### Blast radius

| Header | Target | Dependents (`rdeps`) |
|---|---|---|
| `render/plate_mesh.hpp` | `//src/unbound/render:plate_mesh` | 30 |
| `render/suit_mesh.hpp` | `//src/unbound/render:suit_mesh` | 24 |

All in the render subtree. Expected size: `plate_mesh.{hpp,cpp}`, `plate_mesh_test.cc`, `suit_mesh.{hpp,cpp}`, `suit_mesh_test.cc`, `tests/render_sim/suit_mesh_step_world_test.cc` if it pins shell counts, one scene comment: about 8 files; one module; about 90 coder turns.

## Acceptance criteria

- The heavy's chest shell spans at least 0.85 of the chest's half width at its ends' height, its ends lie at `y_e` and its point reaches at least 0.8 `hy` below the chest's centre.
- Its outline is a chevron: at every row the centre column lies lower than the wing columns.
- The heavy's shin shell spans from above the knee joint to the shin's end `b`, its centre column's top above its wing columns' top.
- Both stay double layer and keep their four standoffs.
- On all five shell kinds the inner face and exactly the rim are emissive; the outer layer has no emissive vertex.
- Every clause of `buildSuitMeshes` holds unloosened: torso clearance, `k_shin` thruster clearance, envelope with its stated residuals.
- The light and medium meshes are unchanged, vertex for vertex; the MERC meshes too.

## Test contract

- `buildShellPlate` `underside_tone`: inner faces only, `6 (rows - 1)(cols - 1)` vertices of that tone; the count unchanged; unset gives today's mesh.
- `buildShellPlate` `rim_band_mm`: vertex count by the formula; emissive vertices exactly in the boundary ring; closed, positive volume, every triangle of positive area; a boundary point's outer corner `lip_edge_thickness` out; refined lines `rim_band_mm` from the edge on a flat grid. Boundaries: 0 equals the unrefined mesh; negative, or at or above half a chord: empty mesh; set without `lip_edge_thickness`: empty mesh.
- `buildSuitMeshes` DEEP heavy: chest and shin outline relations by shares of `hy`, `hx`, `L`, read from the suit rows, never literals; shoulder, boot and chin carry the glow; every old clearance test keeps running.
- Bent knee: not a contract; measured by the art review, not by a test.
- Smoke: `tools/scene_viewer/scenes/deep_plates_a_standing.sh generated/sv/deep-heavy-shells/standing`, then `bazel-bin/tools/scene_viewer/scene_viewer --ego-team 2 --suit heavy --suit-model mesh --camera front --distance 3000 --at 100 --size 1280x720 --out generated/sv/deep-heavy-shells/front_3m`, the same with `--camera side`, and at 1920x1080.
- Do not test: the shares' exact values, `k_shell_rim_band_mm`, the glow's brightness.

## Playtest steps

- P-REN-49 `./play`, team DEEP, heavy; third person, front at 3 m, 10 m, 50 m. Correct: the breast reads as one big curved chevron, the shins as one chevron each from foot to over the knee, scale plates showing at the shells' edges, a thin lit line around each shell. Thumbnail test: the heavy reads apart from the medium by the shells alone. Wrong: the small rectangle, plates that clip each other. Over-corrected: a shell covering the whole torso with no scale plates left.
- P-REN-50 Same suit, orbit to quarter views at 1.5 m; `glow_percent` 0, 100, 200. Correct: light leaks from under each shell into the gap. Wrong: a dark gap, a lit outer face. Over-corrected: a floodlit gap that hides the posts.
- P-REN-51 Same suit, walk, jet, ski, crouch; hold each gun class. Correct: no shell through a thigh at full knee bend worse than the chevrons before it; no shell over the sights in first person with `self_view high`. Wrong: the shin shell's tip through the thigh at every step, the chest shell through a held gun's stock.

## Sequencing

1. `plate_mesh`: `underside_tone`, tests. Builds alone.
2. `plate_mesh`: `rim_band_mm`, the refinement, tests. Builds alone.
3. `suit_mesh`: the chest chevron, contract, tests.
4. `suit_mesh`: the shin chevron, contract, tests.
5. `suit_mesh`: the glow on all five shells, contract, tests.

Runs after `PLAN-deep-plate-seams`, serially with `PLAN-core-domes-and-feet` and the pack plans (`suit_mesh.*`). Disjoint from `PLAN-funnel-panel-polish`, `PLAN-deep-optic-line`, `PLAN-thruster-tentacles`.

## Out of scope / follow-ups

- Larger shoulder, boot and chin shells, if the critic or the developer still finds them small after this lands.
- ISSUE 26-10-21-19: (a) and (e) can close on this plan's pictures; (b) to (d) stay.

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
