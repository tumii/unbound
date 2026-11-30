# PLAN-backside-leftovers-deep: DEEP's tube roots socketed into its ridge, the heavy's shoulder chevrons clear of the anvil

Status: ready
Pair: art-ultra (the socket and the shortened chevron wrap are judged by how they read; every rule is still asserted by numbers)
Backlog source: docs/backlog/final-backside-redesign.md, "all thruster, utility and aux arm roots shall be embedded into the back ridge, nothing shall float"; umbrella docs/plans/PLAN-backside-leftovers.md, L1.
Concept sources: none (render geometry).
Closes: ISSUE 26-11-24-11 (DEEP resting tube roots stand off its shallower ridge), ISSUE 26-11-25-06 (DEEP pauldron into the anvil).
Order: after PLAN-backside-leftovers-skin (both edit `src/unbound/render/suit_mesh.cpp`; never in parallel with it).

## Goal

On DEEP the medium-slot tube roots show their full end discs standing off the ridge, and on the heavy DEEP the shoulder chevrons' rear wings run into the anvil. The art direction says nothing floats and nothing clips. Decided with the developer: the root region of DEEP's ridge is socketed (`k_tube_rows` stay; CORE's roots read right), and the shoulder plates are trimmed to clear the anvil at rest (a carve of the anvil was measured and rejected: clearing every arm pose cuts 68 mm into it and through both arm pads).

## Scope

- In:
  - root sockets in DEEP's drawn ridge (`spineRidgeDrawnOutsideMm` with `rear_inset_mm > 0`): a rounded box around each tube root that lies where the ridge is inset, its rear on the pack's rear plane;
  - `tubeRootSockets(suit, rear_inset_mm)` in `render/spine_foot.hpp`, the sockets' boxes;
  - `k_pauldron_rear_arc_share` per suit in `render/suit_mesh.hpp`: the backward wrap of the shoulder chevrons' columns, 0.9 on the heavy;
  - the issue files and code links of 26-11-24-11 and 26-11-25-06.
- Out:
  - `k_tube_rows`, the stows, the tube paths (L3);
  - CORE's and MERC's ridges (inset 0: no socket), the light (no inset);
  - the shoulder shell (clears the anvil: 5.46 mm), the shoulder plates in poses other than rest (rest only, as every armour envelope);
  - the anvil's shape;
  - skin mapping (PLAN-backside-leftovers-skin).

## Current state

- `spineRidgeDrawnOutsideMm` (`src/unbound/render/spine_foot.hpp:41-78`, body `spine_foot.cpp:158-171`): `ridge = spineRidgeOutsideMm(suit, r, f, u, rear_inset_mm)`, the necks `C`, `carve = exhaustCarveMm(rays, (|r|, f, u)) + k_pack_cell_mm`, value `max(smin_k(ridge, smax_{2t}(C, carve)), min(ridge, max(carve, P - f, B - u)))`; returns `ridge` when the suit has no necks.
- DEEP's ridge slot: `buildDrawnSpineRidgeMesh(suit, chest_joint, I)`, `I = spineRidgeInsetMm(layout) = k_plate_seat_gap + 3·plate_thickness` (`suit_mesh.cpp:309`): light 0, medium 28, heavy 31. The inset moves the ridge's rear forward from `u_c - I/2` up (`spineRidgeRearMm`, `pack_ridge.hpp:140-158`).
- Tube roots (`unbound/modelling/suit/tube_arms.hpp` `k_tube_rows`): each right tube's `base` inside the inset-0 ridge one radius in from its flank; DEEP draws the tubes as telescoping sleeves from `base` outward (`entity_effects.cpp:1467`), so the inner end is a disc of the tube's radius at `|right| = base.right`.
- Measured, probe `generated/probe/backside-leftovers-deep-1/` (BASE ddf3091; sanity lines passed: `base.right` recomputed by the row rule on every row, the documented -0.21 anvil value): largest `spineRidgeDrawnOutsideMm` over the inner end disc's rim (72 points):

  | suit, slot | base (r, f, u), radius | `P` | rim, inset `I` | rim, inset 0 |
  |---|---|---|---|---|
  | light small | (15, -116, 1096), 14 | -139 | -0.53 | -0.53 |
  | medium small | (15, -142, 1215), 16 | -169 | -2.32 | -2.32 |
  | medium medium | (30, -153, 1476), 16 | -169 | +29.96 (67/72 out) | +5.59 |
  | heavy small | (25, -177, 1293), 18 | -213 | -3.85 | -3.85 |
  | heavy medium | (35, -195, 1638), 18 | -213 | +33.47 (66/72 out) | +7.07 |

  The small rows sit below the inset (`u_c - I/2`: medium 1226.8, heavy 1322.8), the medium rows inside it (ridge rear at their height with inset: medium -141, heavy -182; without: -169, -213). Each medium row's tube rear (`base.forward - radius`) equals `P`.
- Spine chevrons (`spineChevrons`, `suit_mesh.cpp:623`): three per DEEP suit with chevrons; the top one spans up 1391 to 1512 on the medium (the medium root at 1476 lies in it), 1491 to 1617 on the heavy (the heavy root at 1638 lies above it).
- Heavy DEEP right shoulder armour at rest (`shoulderArmour`, `suit_mesh.cpp:1121`; columns at `ψ_j = 0.4π (j − K)/K` from the cap normal toward `e_x`, backward): 21 chevron vertices inside `spineRidgeOutsideMm(heavy, ·, 31)`, least -3.63 mm, at right 274 to 277, forward -105 to -118, up 1809 to 1815 (behind the shoulder joint `J = (260, 0, 1760)`: the backward wing ends); the shell's least 5.46 mm; the medium's least 77.46 mm.
- Issue links: `unbound/modelling/suit/tube_arms.hpp:161` (`\todo ISSUE 26-11-24-11`), `src/unbound/render/pack_ridge.cpp:402` (`\todo ISSUE 26-11-25-06`).

## Design

Modules: `render` (`spine_foot`, `suit_mesh`); `modelling` only for the deleted `\todo` line. New BUILD dep `//src/unbound/render:spine_foot` -> `//unbound/modelling:tube_arms` (package edge `render:spine_foot -> modelling` already allowed, `scripts/dependency_rules.txt:959`).

**Root socket.** With `t = k_pack_shell_mm` (8), `P = L.backpack_rear`, for every slot row of `k_tube_rows[suit]` whose right tube `(x, f, u, r) = (base.right, base.forward, base.up, radius)` lies where the ridge is inset, `spineRidgeRearMm(suit, u, rear_inset_mm) > spineRidgeRearMm(suit, u, 0) + 0.5`: the box `low = (-(x + r + 2t), P, u - r - 2t)`, `high = (x + r + 2t, f + r + 2t, u + r + 2t)` (both tubes of the row, the left mirrored), its edges rounded by `2t`, carved by the columns like the ridge (`smax_{2t}(rbox, carve)`), united with the ridge by `smin_{2t}`. This united value replaces `ridge` in every term of `spineRidgeDrawnOutsideMm`. Engineering: the rear on `P` holds the tube's rear rim (also on `P`), the half width past the inner end by a radius and a rounding, the height a rounding past the tube, the front `2t` inside the drawn back (`f + r` is 5 mm behind the drawn back by the row rule). Shipped sockets: the medium-slot rows of the medium (box right ±62, forward -169..-121, up 1444..1508) and the heavy (±69, -213..-161, 1604..1672); none on the light or at inset 0.

Measured, probes `generated/probe/backside-leftovers-deep-2/` and `-3/` (BASE ddf3091; sanity: round 1's rim maxima and pauldron counts reproduced):
- rim max with the carved socket: medium 1.06 mm (9/72 points out), heavy 1.85 (10/72); uncarved 0.00 on both;
- least distance from the socket's surface points to every stow solid (and mirror): medium 6.0 mm, heavy 5.0 (`k_stow_gap - 1` = 4); no socket surface point within one cell of a column;
- the medium's top chevron has 292 vertices inside the socket box, at forward -167.9 to -149.7, all at least 1.1 mm in front of the socket's rear: its middle sinks into the socket, no coplanar faces; the heavy's top chevron 32 vertices, at least 15 mm in front of it.

**Shoulder chevrons.** Column `j`'s angle becomes `ψ_j = 0.4π s (j − K)/K` with `s = k_pauldron_rear_arc_share[suit]` where `j > K` (the backward wing) and `s = 1` otherwise; the rows' `edge_y` keep the unscaled share. Table `{1.0, 1.0, 0.9}` (light, medium, heavy). Measured, probe `generated/probe/backside-leftovers-deep-4/` (BASE c26e7e0, docs-only after ddf3091; sanity: heavy 21 inside at -3.63, medium 77.46 reproduced): heavy least `spineRidgeOutsideMm` over the chevrons at 0.95: 3.90 mm, at 0.9: 11.37, no vertex inside; the shell 5.46 at every factor; the backward wing's reach `forward` -120.8 -> -112.6. Scaling the forward wing does not help (21 inside at 0.6).

### Public API sketch

`src/unbound/render/spine_foot.hpp`:

```cpp
/// \brief The box (body frame `(right, forward, up)`, mm) of one tube-root socket before its
///   edges are rounded: `low`, `high` inclusive.
struct TubeRootSocket {
    std::array<double, 3> low{};
    std::array<double, 3> high{};
};

/// \brief The tube-root sockets of `suit`'s drawn ridge at `rear_inset_mm`, in `k_tube_rows`
///   slot order: one per slot row whose root lies where the ridge is inset.
/// \pre `suit` valid; `rear_inset_mm` as `spineRidgeRearMm` (render/pack_ridge.hpp).
/// \detail With `t = k_pack_shell_mm`, `P = L.backpack_rear`, and per row its right tube's `x =
///   base.right`, `f = base.forward`, `u = base.up`, `r = radius` (`tube_arms.hpp`): a row has a
///   socket exactly when `spineRidgeRearMm(suit, u, rear_inset_mm) > spineRidgeRearMm(suit, u,
///   0) + 0.5`; its box is `low = (-(x + r + 2t), P, u - r - 2t)`, `high = (x + r + 2t, f + r +
///   2t, u + r + 2t)`. Consequences: empty at `rear_inset_mm == 0`; on the light empty at every
///   legal inset; on the medium and the heavy at their DEEP inset (`k_plate_seat_gap + 3
///   plate_thickness`) exactly the medium-slot row's; every box is mirror symmetric (`low[0] ==
///   -high[0]`), holds the row's inner end disc (`(±x, f + r cos a, u + r sin a)`), and lies inside
///   `spineRidgeBounds(suit)`. Pure, deterministic.
[[nodiscard]] std::vector<TubeRootSocket> tubeRootSockets(suit::SuitType suit,
                                                          double rear_inset_mm);
```

`spineRidgeDrawnOutsideMm`'s `\detail` gains, before "The value is":

```
///   With the sockets of `tubeRootSockets(suit, rear_inset_mm)`, `S` is replaced everywhere below
///   by `S' = smin_{2t}(S, smax_{2t}(rbox_1, c), smax_{2t}(rbox_2, c), ...)` (folded left to
///   right; `rbox_i` the exact distance to socket `i`'s box with its edges rounded by `2t`,
///   `t = k_pack_shell_mm`); without sockets `S' = S`, and the value is the one below unchanged.
```

and its consequences gain:

```
///   - at `rear_inset_mm == 0` (and on the light at every inset) the value is the socketless one;
///   - every point of each socketed row's inner end disc rim, `(±base.right, base.forward +
///     radius cos a, base.up + radius sin a)`, has a value of at most 2 mm (measured: medium
///     1.06, heavy 1.85; the columns' carve lifts it from 0), and its centre is inside;
///   - no point behind `P` (`f < P`) is inside; no point with `exhaustCarveMm > -k_pack_cell_mm`
///     is inside; `spineRidgeDrawnBounds` still holds every inside point;
```

(the existing "at most `S`", "exactly `S` wherever `C >= S + k`" clauses read `S'` for `S`).

`buildDrawnSpineRidgeMesh` and `buildSuitMeshes`' `k_backpack` clause: unchanged wording; their clearance clauses (every vertex at least `k_stow_gap - 1 mm` from every stow solid and its mirror, outside every firable column) now hold for the socketed ridge (measured least 6.0 / 5.0 mm).

`src/unbound/render/suit_mesh.hpp`, new constant:

```cpp
/// \brief The share of `k_pauldron_half_arc` the shoulder chevrons' backward wing reaches, per
///   suit (light, medium, heavy): the heavy's 0.9 keeps the wing ends clear of its anvil at rest
///   (engineering, measured: 0.95 leaves 3.9 mm, 0.9 11.4 mm); 1 where nothing is near.
inline constexpr std::array<double, 3> k_pauldron_rear_arc_share{1.0, 1.0, 0.9};
```

`buildSuitMeshes`' `k_shoulder_joint` clause (`suit_mesh.hpp:361-381`): "column `j` at the angle `ψ_j = 0.4 π (j - K) / K`" becomes "`ψ_j = 0.4 π s_j (j - K) / K`, `s_j = k_pauldron_rear_arc_share[suit]` for `j > K` (the backward wing), else 1; the rows' heights use the unscaled `(j - K) / K`", and it gains: "On a suit with an anvil (`spineAnvil(suit)` set, render/pack_ridge.hpp, from PLAN-backside-leftovers-skin) every vertex of the right `k_shoulder_joint` armour at rest, in the body frame (vertex plus the upper arm's rest joint), has `spineRidgeOutsideMm(suit, ·, I) >= k_stow_gap - 1 mm`, `I` the DEEP inset (measured on the heavy: chevrons 11.37, shell 5.46)."

### Blast radius

| header | target | rdeps |
|---|---|---|
| `render/spine_foot.hpp` | `//src/unbound/render:spine_foot` | 50 |
| `render/suit_mesh.hpp` | `//src/unbound/render:suit_mesh` | 44 |
| `unbound/modelling/suit/tube_arms.hpp` (one `\todo` line deleted) | `//unbound/modelling:tube_arms` | 201 |

`tube_arms.hpp` is touched only to delete the issue link, in the last step, so 201 targets rebuild once. Files: `spine_foot.hpp`, `spine_foot.cpp`, `suit_mesh.hpp`, `suit_mesh.cpp`, `pack_ridge.cpp` (link line), `src/unbound/render/BUILD.bazel`, `tube_arms.hpp` (7). About 50 to 80 coder turns plus the art rounds.

### Derived data

- No baked data: suit meshes are built at start-up. No snapshot, wire or kernel change.
- `k_tube_rows` and every tube clearance figure (`measureTubePaths`, `measureTubeArmGun`, ISSUE 26-10-19-02's list) are untouched: the sockets are drawn only.
- Relation tests the new geometry must keep: DEEP ridge vertices to stows `>= 4` (least 5.0, heavy); outside every firable column (socket carved); `thrusterRoots`' "every sample's surface clears every resting tube arm" and "every root inside the ridge" read `spineRidgeOutsideMm`, not the drawn ridge: unaffected; spine chevrons' "at least `k_stow_gap - 1 mm` from every stow solid" unchanged (seated on the socketless ridge).
- PLAN-backside-leftovers-skin's stretch criterion 5 (DEEP heavy ring triangles between `F` and `T`, share with `σ1 > 2` at most 0.05, measured 0.028 without the socket) must keep holding: the socket's flat rear is ring-mapped like the stem's rear, its top `k_top`-mapped.
- `docs/PLAYTEST.md` P-ARM-65's two DEEP "Known" notes go (orchestrator).

## Acceptance criteria

1. `tubeRootSockets` returns no socket at inset 0 on every suit and on the light at every inset, and exactly the medium-slot row's on the medium and the heavy at their DEEP inset (`spine_foot_test`).
2. On the medium and heavy at the DEEP inset, every rim point of the medium-slot inner end discs (72 per disc, both sides) has `spineRidgeDrawnOutsideMm <= 2.0` and the disc centre `< 0` (`spine_foot_test`).
3. At inset 0 nothing changes: `tubeRootSockets` is empty (criterion 1), so `S' = S`; the existing `spine_foot_test`, `core_muscle` tests and `suit_mesh_test` for CORE and MERC stay green unchanged.
4. DEEP medium and heavy ridge slots: every vertex at least `k_stow_gap - 1` mm from every stow solid and its mirror, outside every firable column (`suit_mesh_test` / `pack_ridge_test`, existing clauses, run explicitly: both are `manual`).
5. Heavy DEEP: every right `k_shoulder_joint` armour vertex at rest has `spineRidgeOutsideMm(heavy, ·, 31) >= 4` (`suit_mesh_test`).
6. The two issue files and their `\todo` links are gone; `check_docs_refs.py --check`, `dependency-graph.sh --check`, `unused_deps.py --check` pass.
7. Shots (art critic): on DEEP medium and heavy with the medium stow empty, the tubes leave a socket on the ridge with at most a sliver of rim showing; the medium's top chevron reads as sitting into the socket, not cut; on the heavy DEEP, the shoulder plate's rear wing ends short of the anvil with visible air, from front, rear and level.

## Test contract

- `tubeRootSockets` (`spine_foot_test`): classes: inset 0 (empty, every suit), the light at its legal insets (empty), medium and heavy at the DEEP inset (one box, the medium row's); the box relations of the `\detail` (mirror symmetric, rear on `P`, holds the disc, inside `spineRidgeBounds`). The row condition's boundary: a row exactly where the inset begins is not tested (no shipped row lies within 0.5 mm of it). Not tested: the box's numbers.
- `spineRidgeDrawnOutsideMm`: criterion 2 on both suits; points behind `P` outside (sample the socket's rear face 1 mm behind `P`); points with `exhaustCarveMm > -k_pack_cell_mm` outside; `value(r) == value(-r)`; at inset 0 the existing consequences unchanged. Not tested: the measured 1.06 / 1.85.
- `buildSuitMeshes`: criterion 5 (heavy DEEP, right part; the left is the mirror); criterion 4 on DEEP medium and heavy; the medium's and light's shoulder armour unchanged in vertex count (only the heavy's angles change).
- Smoke: `buildSuitMeshes(k_medium, factionStyle(k_deep).mesh)`: the `k_backpack` base has a vertex within one cell of `(0, P, base.up)` of the medium-slot row (the socket's rear centre is drawn).
- Do not test: `k_pauldron_rear_arc_share`'s values, the socket's exact extents, vertex counts of the ridge.

## Playtest steps

`P-REN-141` DEEP tube-root sockets and the heavy's shoulder plates (stills: the art-critic shots below). `./play`, team DEEP, `suit_model = mesh`, 1280x720 then 1920x1080, third person.
1. Medium and heavy, loadout with a chaingun M drawn (medium stow empty), from behind and the rear quarter at 1 to 2 m. Correct: both medium-slot tubes leave a low block on the spine, its rear flush with the stow plane; no round end disc stands off the ridge. Wrong: a tube end floating in front of the ridge; a block that juts behind the stowed gun. Over-corrected: a block so wide it reads as a strap across the back.
2. Medium: the top spine chevron where it meets the block. Correct: the chevron's middle sinks into the block. Wrong: flickering where they meet, or a chevron edge floating over the block.
3. Heavy, sword and pistol, from front-above at the shoulder, from behind-right, and level from the side. Correct: the shoulder plate's rear wing ends short of the anvil's outer end with a small air gap at rest. Wrong: the plate lying in the anvil (the old crease). Then aim up and down: say whether the gap closing in some poses bothers you (rest only is promised).

Art-critic shot list (scene viewer `--at 200 --suit-model mesh --camera free --camera-frame body`): the `x_t2_medium_mediumroot` camera of `generated/sv/backside-tube-roots/extra.sh`; heavy DEEP `--slot 3 --weapons sword,shotgun,grenade_launcher_s,impaler_m --camera-at 550,-650,1638 --look-at 35,-195,1638`; the same two for team 1 (CORE unchanged); `x2_pauldron_{front,rear,level}` of `generated/sv/backside-anvil/extra.sh`; a close above-behind shot of the medium's top chevron at the socket, `--camera-at 200,-500,1600 --look-at 0,-169,1476`.

## Sequencing

1. `spine_foot`: `TubeRootSocket`, `tubeRootSockets` (header, source; BUILD dep on `//unbound/modelling:tube_arms`). Builds alone.
2. `spine_foot`: the socket union in `spineRidgeDrawnOutsideMm` and its Doxygen.
3. `suit_mesh`: `k_pauldron_rear_arc_share`, the angle change in `shoulderArmour`, the `k_shoulder_joint` clause; delete the `\todo ISSUE 26-11-25-06` line in `pack_ridge.cpp:402`.
4. Shots for the art critic (list above).
5. Last, alone: delete the `\todo ISSUE 26-11-24-11` line in `unbound/modelling/suit/tube_arms.hpp:161` (201 dependents).
6. Orchestrator: delete `docs/issues/low-26-11-24-11-deep-tube-roots-stand-off-ridge.md` and `docs/issues/low-26-11-25-06-deep-pauldron-into-anvil.md`; P-ARM-65's DEEP "Known" notes and P-REN-126's 26-11-25-06 question go.

Not in parallel with PLAN-backside-leftovers-skin (shared `suit_mesh.cpp`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric premises carry probe results (`generated/probe/backside-leftovers-deep-{1,2,3,4}/`, BASE ddf3091 / c26e7e0, sanity lines passed); derived data listed.
- [x] Playtest ID free (P-REN-141); scene shots at 200 ms; no "with tests".
- [x] No new package edge; no include cycle.
- [x] Blast radius filled in; the 201-dependent header is a step of its own; fits the size limit.
- [x] Simulation untouched.
- [x] Criteria and tests cover every "In" line.
- [x] Open questions empty.
