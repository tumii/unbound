# PLAN-female-core-skin: CORE's grown skin on the female body

Status: ready
Pair: art-ultra (judged by how the female CORE body reads; two render leaves, no sim, wire or threading change)
Backlog source: none; the developer's request of 26-12-17, quoted in `docs/plans/PLAN-RUNWAY-female.md` (FB-7).
Concept sources: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.
Base: branch `feature/female` with `PLAN-female-merc-armour` (FB-5) and `PLAN-female-deep-armour` (FB-6) merged. Same files as those plans: run after them, never beside them.

## Goal

A female agent of the CORE faction (team 1) in `suit_model = mesh` has her own grown skin:
- the female undersuit with CORE's muscle forms fused on;
- breasts in place of the pectorals;
- the round seat and hip flare in place of the glute and hip muscles;
- on the heavy, two milky breast domes in place of the one chest dome.

Today CORE's male skin hides every female form.

## Scope

- In:
  - `core_muscle.hpp`: the gendered `coreSkinOutsideMm`, `coreSkinCellMm`, `buildCoreSkinPartMesh` and the female skin budget.
  - `anatomyBaseMeshes(suit, k_female, k_grown_muscle style)`: the female skin.
  - The female `k_grown_muscle` branch of `buildSuitMeshes(suit, gender, style, quality, pack)`, with the heavy's two breast domes.
  - `buildSuitMeshUpload`: the female CORE table.
  - The scene `tools/scene_viewer/scenes/female_d_core_skin.sh`.
- Out:
  - CORE's beard (`render/core_beard.hpp`): it keeps draping over the male chest skin. On the female it hangs from the jaw above the breasts; not measured.
  - CORE's helmet: unchanged.
  - A female muscle table beyond dropping rows (e.g. slimmer deltoids): not asked for.

## Current state (after FB-5 and FB-6)

- `src/unbound/render/core_muscle.hpp` (`//src/unbound/render:core_muscle`, 51 dependents):
  - `k_core_muscles` (31 rows). The `k_chest` rows are two pectorals (`dir (0, 0, 1)`, positions `(±0.52, 0.3)`) and two lats (`dir (±1, 0, 0)`). The `k_pelvis` rows are two glutes (`dir (0, 0, -1)`) and two hip masses (`dir (±1, 0, 0)`).
  - `coreSkinOutsideMm(suit, part_index, r, f, u)` (line 409): `smin(U, M, k_core_muscle_blend_mm)`, the chest's `U` joined with the spine ridge, the pelvis with `seatFormOutsideMm` by `k_seat_blend_mm`, the yoke with the neck form.
  - `coreMuscleReachMm` (423), `coreSkinCellMm` (428), `buildCoreSkinPartMesh` (452).
  - `k_core_skin_suit_triangle_max = 72000`.
  - The dome constants `k_core_dome_*` (lines 300–315: rings 12, segments 48, thickness 6, gap 4, standoff max 32, rim 14, turn 13°).
  - Its BUILD deps lack `:female_form`, `//unbound/common:gender` and `//unbound/modelling:female_body`. `scripts/dependency_rules.txt` has no `render:core_muscle -> render:female_form`.
- `src/unbound/render/core_muscle.cpp`:
  - `placed(suit, part_index, muscle)` reads `anatomyHost(suit, part_index)` (line 135);
  - `struct SkinSolid`, `skinSolid`, `musclesOutsideMm`, `skinOutsideMm`, and the mesh builder over `suitBody(suit)[i]` with `seatFormBounds`.
- `src/unbound/render/suit_mesh.cpp`:
  - `anatomyBaseMeshes` builds grown bases with `suitCoreBody(suit)` and `buildCoreSkinPartMesh(suit, i)` for either gender;
  - the overload's female grown branch is the male result;
  - `coreDomeShape(suit, body, index, joint, context)` (~2688) casts its sites outside `coreSkinOutsideMm(suit, i, ·)`;
  - the chest site's spokes go along `+z` through `c + (0.7 hx ρ cos θ, 0.15 hy + 0.55 hy ρ sin θ)`, `H = k_dome_chest_rise hz` (0.12).
- `renderer3d_impl.cpp`: the female pass skips `k_grown_muscle` (keeps the male indices).

## Design

Probe `female-merc-4` (skin, budget, clearance) and probe `female-merc-6` (breast domes), at BASE `d51ba3426`, carried this code. The renders of the round-4 scene viewer show, on all three suits, the breasts, the narrow waist and the round seat in CORE's hex-skin. On the heavy they show two milky domes over the breasts.

**Gendered skin (`core_muscle.cpp`).**
- `placed(..., gender)` reads `anatomyHost(suit, gender, part_index)`. `SkinSolid` gains `Gender gender`. `skinSolid(suit, part_index, gender)` takes the host of that gender.
- For a female it keeps a muscle row only if `femaleKeeps(muscle)`: not a `k_pelvis` row, and not a `k_chest` row with `dir[2] > 0.5` (the pectorals).
- `musclesOutsideMm`: on a female `k_chest`, after the ridge union, `U = smin(U, eggFormOutsideMm(bustForm(suit), ·), bustBlendMm(suit))`.
- `skinOutsideMm`: a female pelvis joins `femaleSeatJoinOutsideMm` by `k_female_seat_blend_mm` in place of the seat form by `k_seat_blend_mm`.
- The female pelvis has no muscle, so its skin's value is exactly the female undersuit pelvis's solid, `smin(undersuitOutsideMm(suit, k_female, pelvis, ·), femaleSeatJoinOutsideMm, k_female_seat_blend_mm)`.
- `buildCoreSkinPartMesh(suit, gender, i)` is the male builder with:
  - `genderBody(suit, gender)[i]` for the drawn part;
  - `coreSkinCellMm(suit, gender, i)`;
  - on the female pelvis, `femaleSeatJoinBounds(suit)` for `seatFormBounds`;
  - on the female chest, the bounds also holding `bustBounds(suit)`.
- The male functions forward with `Gender::k_male` and stay bit-identical (`SANITY_CORE_EQUAL`, probe `female-merc-4`).
- **`suit_mesh.cpp`:**
  - `anatomyBaseMeshes`' grown path uses `genderCoreBody(suit, gender)` and `buildCoreSkinPartMesh(suit, gender, i)`;
  - the overload's female grown branch builds on the female bodies like the other two styles;
  - `coreDomeShape` casts outside `coreSkinOutsideMm(suit, context.gender, i, ·)`.
- **Breast domes** (new internal `femaleBreastDome(suit, index, part, joint)`). On the female heavy the chest site is replaced by two domes, the right one and then its mirror (`mirroredInX`), appended into the chest's `shell`.
  - **Binding** (the art critic judges the picture; these constraints are what tests hold):
    - two domes, the second the first's mirror;
    - each dome meets every chest-dome clause against the female chest skin;
    - each covers its breast: the ray along `+z` from the breast's apex `(±x_b, B.center[1] + B.radii[1], y_b)` (body frame) crosses that dome;
    - two separate closed domes, one per breast; whether they read as bridging the valley is the art critic's call. Not a test: on the heavy the probed footprint's inner edge lies only about 1.6 mm off the midline (`x_b - 0.95 B.radii[0]`).
  - **Probed starting rule** (`probes/female-merc-6`):
    - spokes along `+z` from the chest box centre's depth through `(x_b + 0.95 ρ B.radii[0] cos θ, y_b + 0.95 ρ B.radii[2] sin θ)`, with `B = bustForm(suit)`, `x_b = B.center[0] - joint.right` and `y_b = B.center[2] - joint.up` (bone frame);
    - cast outside `coreSkinOutsideMm(suit, k_female, chest, ·)`;
    - rise `H = k_dome_chest_rise hz` (0.12), as the male chest site.
  - The coder may change the spoke footprint if the art critic blocks it, while the binding constraints hold.
  - The other dome sites (shoulder, shin, boot) keep their rules on the female parts and skin.
- **Budget:** `k_female_core_skin_suit_triangle_max = 90000`, the female undersuit's figure. The decision rule fixed before probe `female-merc-4` gave a female total ≤ 90000 the budget 90000.

**Measured** (`probes/female-merc-4/output.txt`, `probes/female-merc-6/output.txt`, at the vertices with `U > 1 mm`, as the male clause; values are light / medium / heavy):

| measurement | female | male |
|---|---|---|
| skin triangles | 56028 / 59080 / 69244 | 53764 / 56644 / 70228 |
| exhaust columns, plain skin: deepest | −3.07 (light pelvis) | — |
| exhaust columns, seat vertices (`femaleSeatOutsideMm <= k_female_seat_blend_mm / 4`) | 25.61 / 25.87 / 25.59 | 9.45 / 11.99 / −2.14 |
| stows: least margin past `k_stow_gap - 1 mm` | 2.48 (light chest) | 2.55 |
| orbs: margin past `k_pack_orb_gap_mm` (3 mm), every part but the light pelvis | ≥ 1.93 (medium pelvis) | — |
| orbs: the light pelvis (the female undersuit's same seat solid) | **−2.93** | — |

- The overlap limit for the seat vertices is `k_female_seat_column_overlap_mm` (27).
- The light pelvis lies 0.07 mm outside the orb's own surface: no contact, but inside the 3 mm gap. This is within the series' 10 mm first-pass tolerance and is listed.
- Reach past the female drawn part (yoke, abdomen, upper arm, forearm, thigh, shin) ≤ 8.60 mm (upper arm, light), against `coreMuscleReachMm + coreSkinCellMm` ≥ 29.36 mm (forearm, light).
- The female chest's largest distance past its drawn part is the spine ridge, as the male's (182.29 / 185.80 / 228.17, male 182.35 / 185.82 / 228.19).

Breast domes (each identical, `probes/female-merc-6`); every value is within the male chest dome's clause bounds:

| | `F_min` | `D_min` | inner `F` max | rim `F` max | centre `D` | normal turn |
|---|---|---|---|---|---|---|
| female, each breast dome | 7.40 | 8.18 | 30.16 | 8.63 | 29.94 | 8.15° |
| male chest dome | 4.91 | 5.22 | 26.90 | 11.83 | 32.72 | 7.60° |

Breast domes: exhaust columns −48.22, stows 386.73, orbs 339.31.

Female shoulder and shin domes on the female skin (`probes/female-merc-7`, BASE `d6855cb84`, whose sources equal `d51ba3426`); both meet every male clause:

| | `F_min` | `D_min` | inner `F` max | rim `F` max | centre `D` | normal turn |
|---|---|---|---|---|---|---|
| female shoulder | 2.54 | 4.23 | 9.71 | 6.28 | 14.02 | 8.09° |
| male shoulder | 2.65 | 4.31 | 11.15 | 6.72 | 14.89 | 7.90° |
| female shin | 4.47 | 4.47 | 21.89 | 5.62 | 21.89 | 9.66° |
| male shin | 4.53 | 4.53 | 23.90 | 5.80 | 23.90 | 9.66° |

**Renderer.**
- The female pass drops its `k_grown_muscle` skip: every style goes through `buildSuitMeshes(suit, k_female, style, quality, SuitPackBuild::k_skipped)`. Update the doc comment.
- Start-up (`probes/female-merc-5`, `-c opt`): the female CORE build without the pack takes 352 / 476 / 1091 ms, nearly all of it the female skin. That is about 1.9 s added, which is over the series' 1500 ms rule for eager female builds. The rule's fixed outcome records it as the start-up price; a lazy or threaded build is a follow-up.

**Scene `female_d_core_skin.sh`.**
- As `armour_core_a_views.sh` (front, side, quarter, back, stowed back, stowed side, team 1), with `--gender female`; default `out` `/tmp/unbound_sv/female/female_d_core_skin`.
- Correct:
  - on all three suits, two breasts in the rough hex-skin with a valley and no pectoral bulge above them;
  - a narrow waist; the round seat and slight hip flare under the pack;
  - the lats, deltoids, arm, thigh and calf muscles as on the male;
  - on the heavy, a milky dome over each breast, the shoulder, shin and boot domes as on the male.
- Wrong:
  - a pectoral ridge over the breasts;
  - a crease where a breast meets the skin;
  - a dome floating off a breast or bridging both;
  - a muscle through a stowed gun or an orb.

### Public API sketch

```cpp
// src/unbound/render/core_muscle.hpp

/// \brief The female CORE skin's triangle budget: a female suit's `buildCoreSkinPartMesh(suit,
///   Gender::k_female, i)` over every part with `hasAnatomy` together have at most this many
///   triangles, on every suit.
inline constexpr std::size_t k_female_core_skin_suit_triangle_max = 90000;

/// \brief `coreSkinOutsideMm(suit, part_index, ·)` on the body of `gender`. `Gender::k_male`:
///   exactly `coreSkinOutsideMm(suit, part_index, right, forward, up)`. `Gender::k_female`: the
///   same rule with `U = undersuitOutsideMm(suit, Gender::k_female, part_index, ·)`, the muscles
///   placed on `anatomyHost(suit, Gender::k_female, part_index)` and windowed by its end planes,
///   and:
///   - no `k_pelvis` row of `k_core_muscles` and no `k_chest` row facing `+z` (the pectorals: the
///     breasts take their place); every other row as the male's;
///   - on `k_chest`, `U` after the ridge union is further `smin(U, eggFormOutsideMm(bustForm(suit),
///     ·), bustBlendMm(suit))`: every point inside a breast is inside;
///   - on `k_pelvis` the seat term is `smin(·, femaleSeatJoinOutsideMm(suit, ·),
///     k_female_seat_blend_mm)`; with no pelvis muscle the value equals `smin(undersuitOutsideMm(
///     suit, Gender::k_female, part_index, ·), femaleSeatJoinOutsideMm(suit, ·),
///     k_female_seat_blend_mm)`, the female undersuit pelvis's solid;
///   - on `k_yoke` the male neck form, as the female undersuit.
///   Every point inside the female undersuit (`undersuitOutsideMm(suit, Gender::k_female,
///   part_index, ·) <= 0`) is inside. Pure.
/// \pre `suit` valid; `gender` declared; `hasAnatomy(genderCoreBody(suit, gender)[part_index].kind)`.
[[nodiscard]] double coreSkinOutsideMm(suit::SuitType suit, Gender gender, std::size_t part_index,
                                       double right, double forward, double up);

/// \brief `min(undersuitCellMm(suit, gender, part_index), k_core_skin_cell_max_mm)`.
///   `Gender::k_male` equals `coreSkinCellMm(suit, part_index)`. Pure.
/// \pre as `coreSkinOutsideMm(suit, gender, part_index, ·)`.
[[nodiscard]] double coreSkinCellMm(suit::SuitType suit, Gender gender, std::size_t part_index);

/// \brief Part `part_index`'s CORE skin on the body of `gender`, with the guarantees of
///   `buildCoreSkinPartMesh(suit, part_index)` (frame, `k_undersuit` vertices, closed, non-empty,
///   deterministic, every vertex within one cell of the surface) over `coreSkinOutsideMm(suit,
///   gender, part_index, ·)`, the bounds of `genderBody(suit, gender)[part_index]` and the muscles'
///   ellipsoids, cell `coreSkinCellMm(suit, gender, part_index)`; on the female `k_pelvis`
///   `femaleSeatJoinBounds(suit)` in place of `seatFormBounds(suit)`, on the female `k_chest` the
///   bounds also holding `bustBounds(suit)`; the ridge clauses on `k_chest` as the male's.
///   `Gender::k_male`: exactly `buildCoreSkinPartMesh(suit, part_index)`.
/// \pre as `coreSkinOutsideMm(suit, gender, part_index, ·)`.
[[nodiscard]] EntityMeshData buildCoreSkinPartMesh(suit::SuitType suit, Gender gender,
                                                   std::size_t part_index);
```

`suit_mesh.hpp`:
- `anatomyBaseMeshes`' grown sentence becomes: "Grown: `buildCoreSkinPartMesh(suit, gender, i)` per right or centre part of `genderCoreBody(suit, gender)`, with the Skin clause's tones and ring bake as `buildSuitMeshes` does them, each left part the mirrored right."
- The overload's grown clause becomes:

```cpp
///   - `Gender::k_female`, `k_grown_muscle`: the grown-muscle clauses on `genderCoreBody(suit,
///     k_female)` and `genderBody(suit, k_female)`, the skin `buildCoreSkinPartMesh(suit,
///     k_female, i)` and every site cast outside `coreSkinOutsideMm(suit, k_female, ·)`, except:
///     - the bases together have at most `k_female_core_skin_suit_triangle_max` triangles;
///     - envelope: on `k_pelvis` every skin vertex lies within `coreSkinCellMm` of the female
///       undersuit pelvis's solid (the identity above) in place of the reach clause; on `k_chest`
///       within `coreMuscleReachMm(suit, k_chest) + coreSkinCellMm` outside `smin(drawn chest,
///       eggFormOutsideMm(bustForm(suit), ·), bustBlendMm(suit))`, or within a cell of the ridge;
///     - clearance: a `k_pelvis` seat vertex (`femaleSeatOutsideMm <= k_female_seat_blend_mm / 4`)
///       lies at most `k_female_seat_column_overlap_mm` inside one checked column; on the light,
///       a `k_pelvis` skin vertex lies outside every orb (`|v - c| >= R`, measured `R + 0.07 mm`)
///       in place of `R + k_pack_orb_gap_mm`; every other clause as the male's;
///     - heavy shell: the `k_chest` shell is two domes, the right one then its mirror (the mirror
///       rule), each with the dome clauses of the chest site against `coreSkinOutsideMm(suit,
///       k_female, chest, ·)`; with `B = bustForm(suit)`, `x_b = B.center[0]`, `y_b =
///       B.center[2]` (body frame), the ray along `+z` from each breast's apex `(±x_b,
///       B.center[1] + B.radii[1], y_b)` crosses a dome; each dome closed on its own. (Shipped
///       rule, in `\detail` of the code: spokes along `+z` through `(x_b +
///       0.95 ρ B.radii[0] cos θ, y_b + 0.95 ρ B.radii[2] sin θ)`, `H = 0.12 hz`.)
```

### Blast radius

| target | dependents | change |
|---|---|---|
| `//src/unbound/render:core_muscle` (`core_muscle.hpp`) | 51 | three new overloads and a constant; the male functions unchanged |
| `//src/unbound/render:suit_mesh` | 47 | doc comment |
| `//src/unbound/render:backend_3d` | 17 | one condition |

Files:
- `core_muscle.hpp` and `core_muscle.cpp`;
- `src/unbound/render/BUILD.bazel` (`:core_muscle` gains `":female_form"`, `"//unbound/common:gender"`, `"//unbound/modelling:female_body"`);
- `scripts/dependency_rules.txt` (`render:core_muscle -> render:female_form`);
- `suit_mesh.hpp` and `suit_mesh.cpp`;
- `renderer3d_impl.cpp`;
- the scene script.

That is eight files in one module, a script and a scene. `:female_form` already depends on `:seat_form`, not on `:core_muscle`, so there is no cycle: probe `female-merc-4` built it.

### Derived data

- None in the sim; the male meshes are bit-identical.
- Start-up +1.9 s (`-c opt`), recorded above.
- `docs/status/presentation.md` line 20 ("CORE's grown skin ... still cover the forms"): the orchestrator updates it at merge.
- The planner updates P-REN-149's list in the runway.

## Acceptance criteria

1. The male skin, the male builds and the female MERC and DEEP results are unchanged (test).
2. The female skin functions and meshes meet their contracts on every suit and anatomy part (test).
3. The female CORE build meets the envelope, clearance, budget and dome clauses as stated (test).
4. A female CORE agent draws the female skin and a male one the unchanged skin. The art critic judges `female_d_core_skin.sh`.
5. `tools/run_tests.sh` and the merge-gate scripts pass.

## Test contract

**`coreSkinOutsideMm(suit, gender, i, ·)`**, every suit and anatomy part:
- Male equality with the 4-argument function at sample points (the box of the drawn part grown by 50 mm, a 7 × 7 × 7 grid).
- Female:
  - on the pelvis, equality with `smin(undersuitOutsideMm(suit, k_female, i, ·), femaleSeatJoinOutsideMm(suit, ·), k_female_seat_blend_mm)` within 1e-9;
  - on the chest, every sample point inside either breast egg (`eggFormOutsideMm <= 0`) has value `<= 0`;
  - on every part, every sample point inside the female undersuit has value `<= 0`.
- Do not test: which rows are dropped (internal), or the value at the male pectoral apexes.

**`coreSkinCellMm(suit, gender, i)`:**
- male equality;
- female equals `min(undersuitCellMm(suit, k_female, i), k_core_skin_cell_max_mm)`.

**`buildCoreSkinPartMesh(suit, gender, i)`:**
- male equality;
- female: closed, non-empty, every vertex `k_undersuit`, every vertex within `coreSkinCellMm(suit, k_female, i)` of the surface. No call-twice determinism test (GUIDELINES.md: these are state-free functions);
- the female total over a suit's anatomy parts is ≤ `k_female_core_skin_suit_triangle_max` (measured up to 69244).

**`buildSuitMeshes(suit, Gender::k_female, CORE style, quality, pack)`**, every suit:
- Bases: equal `anatomyBaseMeshes(suit, k_female, style)[i]`, which are the female skins with the Skin clause's tones.
- Armour: empty on every part.
- Shells: non-empty exactly on the heavy's chest, shoulders, shins and feet.
- Envelope and clearance, the male clause's helpers with the female exceptions:
  - seat vertices up to 27 mm into a column (measured 25.87; a bound of 25.8 must fail on the medium);
  - the light pelvis: outside the orb itself (`>= R`, margin 0.07 mm; `R + 0.1` must fail);
  - everything else at the male bounds.
- Heavy chest shell:
  - vertex count twice the male chest dome's;
  - the second half mirrors the first (the mirror rule's vertex order);
  - each half's first `1 + k_core_dome_rings k_core_dome_segments` vertices meet the chest dome clauses of `CoreDomeShellTest` against `coreSkinOutsideMm(suit, k_female, chest, ·)`;
  - the `+z` ray from each breast's apex crosses the shell; each half is closed on its own.
- Female shoulder and shin domes: the male `CoreDomeShellTest` clauses against the female skin and the female drawn ball (`probes/female-merc-7`: tightest `D_min` 4.23 against 3.4).
- With `pack == k_skipped`: as FB-5's `pack` case, CORE style.

**FB-5 tests that change.** The case "female, grown: the male result" is replaced by the above.

**Scene script.** A `SceneGenderTest` case: `female_d_core_skin.sh`'s line for one suit and view parses (gender female, team 1).

**Smoke scenario.** Run `female_d_core_skin.sh`. It writes 18 shot directories (3 suits × 6 views), which the art critic judges.

## Playtest steps

None new. The planner updates the held `P-REN-149` in the runway: CORE leaves its "Known and accepted" line. No PLAYTEST.md step is superseded.

## Sequencing

1. `core_muscle.hpp` / `.cpp`, BUILD deps, the rule line: the gendered overloads with the male ones forwarding; the constant. The male output is unchanged; the tree builds.
2. `suit_mesh.cpp` / `.hpp`: `anatomyBaseMeshes`' grown path, the overload's grown branch, `coreDomeShape`'s gender, `femaleBreastDome`.
3. `renderer3d_impl.cpp`: the female pass for every style.
4. `tools/scene_viewer/scenes/female_d_core_skin.sh`.

Each step builds and leaves the tree green.

## Out of scope / follow-ups

- Start-up: build the female tables lazily or on a worker (≈ 1.9 s of CORE skin in `-c opt`).
- CORE's beard drape over the female chest (not measured).
- The light female pelvis inside the 3 mm orb gap (0.07 mm off the orb). This is the same seat solid as the female undersuit, which FB-3b accepted.

## Open questions

None. A look call taken in the developer's absence (26-12-18), listed in the runway: on the heavy, two milky breast domes in place of the single chest dome. One dome across both breasts would hide the valley.

## Ready checklist (planner)

- [x] API sketch with `\brief`, `\pre`.
- [x] Numbers sourced (`probes/female-merc-4`, `-5`, `-6`, BASE `d51ba3426`; `-7`, BASE `d6855cb84`). Round 4's timing sanity line (one male build at 9.3 s against the expected ≤ 7.3 s) failed under load; the start-up figures come from round 5, whose sanity passed.
- [x] Current state cited from code.
- [x] Geometric premises probed (skin, clearance, budget, all cast domes). Not measured on the female: the shoulder domes' socket clearance (`k_core_dome_socket_clear_mm`). The female ball is smaller, so its dome sits lower and further from the sockets.
- [x] Playtest: none new.
- [x] Scene shot times 100 and 300 ms.
- [x] New edge `render:core_muscle -> render:female_form`, render-internal, no cycle.
- [x] Blast radius: 8 files, `core_muscle.hpp` 51 dependents.
- [x] Simulation invariants: no sim code.
- [x] Acceptance and tests cover the scope.
- [x] Open questions empty.
