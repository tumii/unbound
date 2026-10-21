# PLAN-armor-9-heavy-head: the heavy's two-plate chin guard on the helmet, below the optics

Status: ready
Pair: low (one heavy-only piece on the existing grid and cast rules, one layout flag, one cast overload; presentation only; every number written down)
Backlog source:
- docs/backlog/consolidate-armor-chapter.md: D4, settled during planning as "shell plates only, no follow up, frame and hazard stripes are obsolete".
- The developer's goal: "the L part was held back multiple times already, time to get it its distinct large armor additional plates this time".
Concept sources:
- `docs/art/deep-core-armor-design-language.md` §3.6 "Shell coverage: ... Chin and lower face."
- §3.4 "A grille-like lower face".
- §3.3 "insectile": the two plates meet below the optics like mandibles.
- `docs/art/deep/deep_heavy_suit_draft_critique.md`: "an additional layer at some key parts (chins, shoulders, breast)".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The heavy's helmet carries two double-layer shell plates on standoffs over its chin and lower face. They meet at the centre line with a gap that widens upward, like mandibles, below the insect optics of PLAN-armor-1.
With the chest (PLAN-armor-6), shoulder (-7), shin and boot (-4) shells, this completes the heavy's appliqué kit.

## Scope

- In:
  - `ArmorLayout::chin_shell` (false / false / true); `armorLayoutExtends` compares it.
  - `surfaceHit` gains an overload over a signed-distance callable.
  - `buildSuitMeshes`' `k_head` armour (today always empty): with `chin_shell`, the two chin plates.
  - The `k_head` contract's envelope sentence for the armour layer.
- Out:
  - The helmet dome, crest, visor and optics (PLAN-armor-1 owns the optics).
  - Light or medium chin pieces.
  - Neck segments.
  - Hazard stripes (void).

## Current state

- `unbound/modelling/suit/anatomy.hpp`:
  - `helmetShellOutsideMm(suit, right, forward, up)`: the mesh helmet shell, the core head ellipsoid and core jaw box each grown by `inflation - plate_thickness`, joined by `smin` with the jaw's rounding;
  - `helmetEnvelopeOutsideMm` (grown by the full `inflation`).
- `buildSuitMeshes`' `k_head` clause:
  - base `buildHelmetShellMesh(suit)`, every vertex `k_primary`, with `helmetEnvelopeOutsideMm <= 0.5`;
  - armour empty; no `k_head` vertex `k_secondary`.
- After PLAN-armor-1, the optics are `suitHelmetOptics(suit)`; the heavy has 10, the lowest at about `eye_up - 34 mm`.
- After PLAN-armor-6 and -7:
  - `surfaceHit(parts, origin, direction, max_mm)`;
  - `buildShellPlate` (double layer, standoffs);
  - `k_plate_seat_gap`, `k_shell_gap`, `k_shell_layer_gap`, `k_chest_shell_layer`, `k_shell_outer_inset`, `k_shell_standoff_half_share`.
- Heavy figures: `plate_thickness` 10, `inflation` 60, `chin_up` and `jaw_half` in its `k_suit_geometry_inputs` row (`suit_geometry.hpp` l.557 on).

## Design

### Cast overload

`surfaceHit(outside, origin, direction, max_mm)`:
- the same sphere tracing and normal rule as the parts overload, on any signed function that never exceeds the Euclidean distance;
- the parts overload calls it with `min over parts of bodyPartOutsideMm`.
`helmetShellOutsideMm` qualifies: a smooth minimum of two lower bounds is a lower bound.

### Chin plates (`chin_shell`, `k_head` armour)

Body frame, the heavy's proportions `P`, `t = plate_thickness`, `g_s = k_plate_seat_gap`.
Per side `σ` (right first), a grid of 3 rows x 3 columns:
- rows at heights `y_i = y_b + (y_t - y_b) i / 2`:
  - `y_b = P.chin_up + k_chin_plate_bottom_mm`;
  - `y_t = (lowest optic centre up) - k_eye_orb_radius - k_shell_gap`, the optics of `suitHelmetOptics(suit)`.
- column `j` at `x = σ (x_in(i) + (x_out - x_in(i)) j / 2)`:
  - `x_in(i) = k_mandible_gap_mm / 2 + k_mandible_flare_mm i / 2` (the gap widens upward);
  - `x_out = k_mandible_span (P.jaw_half.right + P.inflation - t)`.
- each cast from `(x, P.helmet_forward + 1000, y_i)` along `-forward` onto `helmetShellOutsideMm(suit, ·)`;
- offset `g_s`;
- `thickness = k_chest_shell_layer`, `layer_gap = k_shell_layer_gap`, double layer, `inset k_shell_outer_inset`;
- `standoff = g_s` (onto the shell), `standoff_half = k_shell_standoff_half_share k_chest_shell_layer`;
- tones `k_primary` / `k_undersuit`.

Rows run bottom to top, so the lip strip is not used (`lip_tone = tone`).
Results are moved into the head bone's rest frame like every `k_head` vertex.

Numbers (engineering):
- `k_chin_plate_bottom_mm = 10` (just above the chin's lower edge);
- `k_mandible_gap_mm = 8`;
- `k_mandible_flare_mm = 40`;
- `k_mandible_span = 0.8`.

Envelope: the plates' outer faces stand `g_s + 2 k_chest_shell_layer + k_shell_layer_gap = 16 mm` off the shell, which lies `t` inside the head's full-inflation envelope. So they reach `16 - t = 6 mm` past it on the heavy. That is accepted, as is the heavy's shin shell. The plan measures and reports the arm-layout `k_gun_head` and `k_arm_head` residuals before and after.

### Layout

`ArmorLayout`: `+ bool chin_shell` (false, false, true). `armorLayoutExtends`: `+ !lighter.chin_shell || heavier.chin_shell`.

### Public API sketch

```cpp
// src/unbound/render/suit_mesh.hpp

/// \brief As the parts overload, on the signed function `outside` (mm, negative inside, never
///   above the Euclidean distance to its zero set), in the frame `outside` reads.
/// \pre `direction` unit; `max_mm > 0`; `outside` a lower bound as stated (otherwise a step may
///   cross the surface and the hit is unspecified).
[[nodiscard]] std::optional<SurfaceHit> surfaceHit(
    std::function<double(std::array<double, 3> const&)> const& outside,
    std::array<double, 3> const& origin, std::array<double, 3> const& direction, double max_mm);

// buildSuitMeshes' \detail, `k_head`: "base `buildHelmetShellMesh(suit)` (unchanged, every base
//   vertex `helmetEnvelopeOutsideMm <= 0.5`); armour empty unless `A.chin_shell`, then the two chin
//   plates as Design, right side first, each `buildShellPlate`; every armour vertex has
//   `helmetEnvelopeOutsideMm <= k_plate_seat_gap + 2 k_chest_shell_layer + k_shell_layer_gap -
//   plate_thickness + 0.5`, lies below the lowest optic by at least `k_eye_orb_radius`, and has
//   tone `k_primary` or `k_undersuit`; no `k_head` vertex is `k_secondary`."
//   The armour-empty list: `k_head` only without `A.chin_shell`.

// unbound/modelling/suit/armor.hpp
///   `chin_shell`: the two double-layer plates on the helmet's chin and lower face.
//    ArmorLayout: + bool chin_shell (false, false, true); armorLayoutExtends: + chin_shell.
```

## Acceptance criteria

1. Only the heavy's helmet carries the chin plates: two plates, mirror images, meeting below the optics with a gap that widens upward.
2. Every cast hits; each plate's inner grid lies `g_s` off the helmet shell at its grid points (within 0.5 mm).
3. Every chin-plate vertex lies below the lowest optic by at least an optic radius, and within the stated envelope bound.
4. The arm-layout head residuals are reported before and after; their growth is reported, not fixed.
5. Kernel hash unchanged; all gates green.

## Test contract

`surfaceHit` (callable overload):
- an analytic sphere and box hit head-on: point and normal as the parts overload's tests;
- a miss;
- the parts overload equals the callable overload on `min bodyPartOutsideMm`.

`buildSuitMeshes` `k_head`:
- the heavy's armour has `2 * buildShellPlate` vertices of the documented shape; light and medium armour is empty;
- criteria 2 and 3;
- left plate = right plate mirrored;
- tones;
- determinism.

`armorLayoutExtends`: `chin_shell`'s implication, one false case.

Smoke: `scene_viewer_smoke_test` mesh shots.

Do not test: the mandible numbers as literals; the look.

## Playtest steps

P-REN-04 (helmet sub-step). Heavy only: `bazel-bin/tools/scene_viewer/scene_viewer --suit heavy --suit-model mesh --weapons melee,none,none,none,none,none --camera front --distance 1200 --at 100 --size 1280x720 --out /tmp/unbound_sv/chin/heavy_front`. Also with `--camera side`. And a two-handed hold, with the same flags as `hands_b_two_handed_front.sh` but on the heavy: `bazel-bin/tools/scene_viewer/scene_viewer --out /tmp/unbound_sv/chin/heavy_hold --suit heavy --suit-model mesh --weapons melee,pistol,chaingun_s,chaingun_m,none,none --camera front --size 1280x720 --do "switch:3@0" --at 300`.
- Correct: two thick plates over the chin and jaw, meeting like mandibles below the optics, on dark posts. The optics stay fully visible. The helmet reads armoured rather than round.
- Wrong: plates covering optics; plates through the held gun's stock; a single slab over the whole face.
- Over-corrected: plates jutting like a beak.

## Sequencing

1. `armor.hpp`: `chin_shell` and extends. One commit.
2. `suit_mesh`: the callable `surfaceHit` overload (the parts overload delegates to it), the chin plates, Doxygen, tests. One commit; the visible change.
3. Tester pass; the residual report.

It runs after PLAN-armor-8-hips and PLAN-armor-1-eyes (it reads the optics).

Hand-over notes for the orchestrator:
- issue 26-10-18-13 (a), a lone heavy reading as a large medium, can be judged now that the kit is complete (P-REN-08 at 50 m);
- 26-10-01-02 (b)(1)'s helmet-versus-draft item is re-judged in this playtest.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (the shell constants of the earlier plans; engineering mandible numbers named).
- [x] No new dependency edge violates MAP.md; no include cycle (`suit_mesh` already reads `modelling:anatomy`).
- [x] Simulation invariants in GUIDELINES.md hold (presentation only; hash pinned unchanged).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
