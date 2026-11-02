# PLAN-core-domes-and-feet: larger eye domes, milky shells, skin on the feet

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-02.md, CORE armor: "eye domes must be larger (see artwork), their distance to the nose also increased", "foot textures were not adapted -> should read like the rest of the skin", "the translucent armor domes shall not have a ring but rather be themselves a milky glowing player color"
Concept sources: `docs/art/core/core_medium_suit_draft.png`; `docs/background/core.md` "Helmet. Two orb-like visor domes", "Surfaces. Slick, almost wet and glistening. Hardly a sharp edge", "Heavy. Grows translucent shells over the muscle-like armour". No `guidance/` row or deviation touches these.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

CORE's face should read at a distance as the concept art does: two big orbs set wide apart. The heavy's shells become glowing grown forms in the player's colour instead of outlined ellipses, and the feet stop being the one part that is not skin.

## Scope

- In: `k_twin_domes` eyes larger and further from the mirror plane. The dome shells draw in the emissive tone, milky, with no rim band. The CORE boot wears the rough skin and shades smooth, on every suit.
- Out: the head's triangle count (ISSUE 26-11-01-08); tentacle toes as in the art; the boot's shape; the chin tentacle ring (ISSUE 26-11-02-08 (c)); any change to DEEP or MERC; the backpack and thrusters (`PLAN-thruster-tentacles`, `PLAN-pack-ridge-cut`, `PLAN-pack-ridge-armour`).

## Current state

- `render/helmet_style_mesh.hpp`: `k_core_dome_right_share = 0.5`, `k_core_dome_radius_share = 0.36`, `k_core_dome_proud_share = 0.5`; `coreHelmetDomes`; the clearance clause of `buildHelmetStyleMeshes` ("every vertex of `optics` within `head_reach` of `head_center`", at least `k_stow_gap - 1 mm` from every stow solid).
- The band's and shell's constants: `k_core_dome_rim_width_mm` and `k_core_dome_rim_lift_mm` (`render/core_muscle.hpp`), `k_core_dome_rim_glow_share` and `k_core_dome_alpha` (`render/entity_visual_tuning.hpp`).
- `render/dome_shell_mesh.hpp`: `buildDomeShell`, `buildDomeRimBand`, `DomeShellShape::tone`, `rim_tone`.
- `render/suit_mesh.cpp` `buildSuitMeshes`, the `grown && k_heavy` block: the armour of seven parts is the band, the shell is `k_primary`.
- `render/entity_effects.hpp`: `SuitMeshDraw::translucent`, `glow_share`; `suitMeshDraws`; `addSuitBody`, `addDebris` (band glow by `k_core_dome_rim_glow_share`).
- `render/suit_mesh.cpp` `footMesh`: `buildFacetedLoft(rings, k_boot_segments, k_primary)`. `scaleMailCovers(k_foot)` is false (`armor.hpp`, 371 dependents, not edited here).
- The palette's emissive entry is the player colour: `suitMeshPalette(armor, identity, effect)`, emissive `identity_color`, which is `body_color`, what `eyeOrbColor` shades for the optics.
- Issues: ISSUE 26-11-02-08 (domes). This plan makes its (b) arcs and (e) rim gap moot; the orchestrator rewrites the file on landing.

## Design

Module touched: `render` only. No new dependency edge.

Eyes (engineering, from the art: each orb's radius is about half the head's half width, set near the head's sides):
- `k_core_dome_radius_share = 0.48`, `k_core_dome_right_share = 0.68`; `k_core_dome_proud_share` stays.
- If the `head_reach` clause or the chin-dome gap clause fails at these values, lower `k_core_dome_proud_share` first, to no less than 0.4, then `k_core_dome_radius_share`, to no less than 0.44. Never loosen a clause.

Shells:
- `shape.tone = shape.rim_tone = MeshTone::k_emissive`; armour stays empty on every grown part, so the band is gone. `buildDomeRimBand`, `k_core_dome_rim_width_mm`, `k_core_dome_rim_lift_mm` and their tests are deleted, not left unused.
- Emissive takes the palette's player colour, so "player colour" needs no new palette entry.
- `k_core_dome_alpha = 0.7f`, `k_core_dome_glow_share = 0.25f` (renamed from `k_core_dome_rim_glow_share`). Engineering: both faces of a closed shell blend, so the muscles still read faintly, and a surface a hand wide must not bloom like a seam. The art critic may retune these two; they are not contract.
- `SuitMeshDraw::glow_share` now applies to the translucent draw: `k_core_dome_glow_share` for a shell draw, 1 for every other draw. `addDebris` likewise; its `band` branch goes.

Feet:
- A new `footSkinMesh(center, half)` beside `footMesh`: the same rings through `buildLoft(rings, k_loft_segments, MeshTone::k_undersuit)`, smooth.
- With `style.armour == k_grown_muscle`, `meshes[i].base` of the right `k_foot` is that mesh, every vertex `mailTone(MeshTone::k_undersuit, MeshAxis::k_pos_z)`, then `bakeSkinRing(base, MeshAxis::k_pos_z)`. The left twin follows by the mirror rule. Rows run along the foot, so the rough skin's end fade covers toe and heel.
- The rough skin uses the full armour colour for `k_undersuit` (`undersuitToneScale`), so the boot keeps its hue.
- The boot dome's site reads the same rings, so it stays seated.

### Public API sketch

```cpp
// src/unbound/render/helmet_style_mesh.hpp
/// \brief Where a `k_twin_domes` dome is cast from: `right = ±share * helmet_half.right`, near the
///   head's side, as in the concept art. Engineering (tuned in playtest).
inline constexpr double k_core_dome_right_share = 0.68;
/// \brief A `k_twin_domes` dome's radius as a share of `helmet_half.right`. Engineering (tuned in
///   playtest).
inline constexpr double k_core_dome_radius_share = 0.48;

// src/unbound/render/entity_visual_tuning.hpp
/// \brief The draw alpha of the CORE heavy's dome shells: milky, the muscles read faintly through.
inline constexpr float k_core_dome_alpha = 0.7f;
/// \brief The share of the suit glow a dome shell draws at.
inline constexpr float k_core_dome_glow_share = 0.25f;

// src/unbound/render/dome_shell_mesh.hpp
// buildDomeRimBand removed. buildDomeShell unchanged.

// src/unbound/render/suit_mesh.hpp, buildSuitMeshes contract, `k_grown_muscle` block:
///   - every part's armour is empty, on every suit;
///   - `shell` is empty for every part of every style and suit but this style's `k_heavy`; there
///     it is non-empty exactly for `k_chest`, both `k_shoulder_joint`, both `k_shin`, both `k_foot`
///     and `k_head`, each one dome (`buildDomeShell`) of `k_core_dome_rings` x
///     `k_core_dome_segments`, `k_core_dome_thickness_mm`, every vertex `k_emissive`, drawn
///     translucent, so a dome takes the palette's player colour. No part has a band.
///   - `k_foot` on every suit: base a closed smooth `buildLoft` of `k_loft_segments` points per
///     ring through the rings of the `k_foot` clause, every vertex `mailTone(k_undersuit,
///     k_pos_z)` with `bakeSkinRing(base, k_pos_z)`; its lowest vertices lie on its bottom face.
///     Every base vertex lies inside the drawn foot part as the `k_foot` clause states.

// src/unbound/render/entity_effects.hpp
/// \brief One rigid mesh draw of a mesh-mode suit. ... `translucent`: the draw is a part's shell
///   layer, drawn with `addTranslucentRigidMesh` at `k_core_dome_alpha`; false for every other
///   draw. `glow_share`: the share of the suit glow the draw takes: `k_core_dome_glow_share` for a
///   translucent draw, 1 for every other draw.
struct SuitMeshDraw;

/// \brief `addDebris`, its shell paragraph: with `model == k_mesh` the piece then draws
///   `meshes.shell_mesh[suit_type][part_index]`, when it has a value, always with
///   `addTranslucentRigidMesh` at `k_core_dome_alpha * alpha`, same palette, glow times
///   `k_core_dome_glow_share`, pattern `k_none`.
void addDebris(...);
```

### Blast radius

| Header | Target | Dependents (`rdeps`) |
|---|---|---|
| `render/helmet_style_mesh.hpp` | `//src/unbound/render:helmet_style_mesh` | 26 |
| `render/dome_shell_mesh.hpp` | `//src/unbound/render:dome_shell_mesh` | 26 |
| `render/core_muscle.hpp` | `//src/unbound/render:core_muscle` | 26 |
| `render/suit_mesh.hpp` | `//src/unbound/render:suit_mesh` | 24 |
| `render/entity_effects.hpp` | `//src/unbound/render:entity_effects` | 18 |
| `render/entity_visual_tuning.hpp` | `//src/unbound/render:entity_visual_tuning` | 52 |

All inside the render subtree; the widest is a tuning leaf whose edit is two constants. Expected size: `helmet_style_mesh.hpp` and test, `dome_shell_mesh.{hpp,cpp}` and test, `core_muscle.hpp`, `suit_mesh.{hpp,cpp}` and test, `entity_visual_tuning.hpp`, `entity_effects.{hpp,cpp}` and test: 13 files. That is one over the guide, in one module, and the three items share only `suit_mesh.cpp`: accepted because each edit is a few lines. One module; about 80 coder turns.

## Acceptance criteria

- On every suit each dome's radius and its `right` offset are larger than before, and both balls stay disjoint.
- Every existing clause of `coreHelmetDomes` and `buildHelmetStyleMeshes` holds on every suit, unloosened; the chin dome keeps its gap below the lower eye dome.
- On the heavy no part's armour has a vertex; every shell vertex is `k_emissive`, for all seven shells.
- A heavy's shells draw translucent in the player colour, in play and on debris.
- On every suit both feet's base vertices have the mail bit with axis `k_pos_z` and a non-zero baked ring, and are smooth (vertices shared between neighbouring triangles).
- Every foot base vertex lies inside the drawn foot within `k_suit_mesh_envelope_tolerance_mm`, and the boot dome's section clause holds.
- `k_merc` and `k_deep` meshes are unchanged, vertex for vertex.

## Test contract

- `coreHelmetDomes` on each suit: right dome `right > 0`, left its mirror with equal `forward` and `up`; centre distance above `2 R`; `R` relation to `helmet_half.right` by the constant. Assert relations; do not catalogue mm.
- `buildSuitMeshes` with the CORE style, each suit: every part's armour empty; on the heavy the seven shells non-empty, all `k_emissive`; on light and medium no shell. Foot: tone mask and axis, ring baked, smoothness by shared vertices, left twin mirrored by the mirror rule. The existing dome clauses (spokes, standoffs, turn, stow, column, orb cavity) keep their tests.
- `buildSuitMeshes` with MERC and DEEP styles: foot still `k_primary`, faceted; no mail bit on a foot.
- `suitMeshDraws`: a shell draw is translucent with `glow_share == k_core_dome_glow_share`; every other draw has 1 and is not translucent.
- `addDebris`: a shell piece draws translucent at `k_core_dome_alpha * alpha`.
- Precondition: none new.
- Smoke: `tools/scene_viewer/scenes/armour_core_a_views.sh generated/sv/core-domes-feet/views`, then `bazel-bin/tools/scene_viewer/scene_viewer --ego-team 1 --suit heavy --suit-model mesh --camera front --distance 5000 --at 100 --size 1280x720 --out generated/sv/core-domes-feet/heavy_front_5m`.
- Do not test: `k_core_dome_alpha`, `k_core_dome_glow_share`, the shares' values.

## Playtest steps

- P-REN-45 `./play`, team CORE, each suit, front third person at 1.5 m, 5 m and 20 m. Correct: two big orbs near the sides of the head, as in `docs/art/core/core_medium_suit_draft.png`, the bridge between them clearly wide. Wrong: the domes still crowding the nose, or poking through the head's rear. Over-corrected: bug eyes breaking the head's outline from behind.
- P-REN-46 CORE heavy, `glow_percent` 0, 100, 200, player colour default and one saturated colour (Settings, player colour). Correct: no ring on any shell, each shell a smooth milky body glowing in the player colour, muscles faint behind it, on chest, shoulders, shins, boots and chin; shells fade with the debris. Wrong: a dark or team-coloured shell, a ring left. Over-corrected: solid lamps that hide the body or bloom over the silhouette.
- P-REN-47 CORE each suit, feet close up at 1.5 m and at 5 m, standing and walking. Correct: the boot reads as the same wet pebbled skin as the shin, no hard facets. Wrong: a plain boot, a pattern seam across the top, a pinch at toe or heel.

## Sequencing

1. Eyes: the two shares and `helmet_style_mesh_test`. Builds alone.
2. Feet: `footSkinMesh`, the tone and ring in `buildSuitMeshes`, the contract, `suit_mesh_test`. Builds alone.
3. Shells: the tone in `buildSuitMeshes`, no band, delete `buildDomeRimBand` and its constants, rename the glow constant, `suitMeshDraws`, `addDebris`, tests. One commit: the rename does not build split.

Shares `entity_effects.*` with `PLAN-thruster-tentacles` and `suit_mesh.*` with the DEEP and pack plans, so it runs serially with those; independent otherwise. Disjoint from `PLAN-funnel-panel-polish`.

## Out of scope / follow-ups

- ISSUE 26-11-02-08: rewrite after landing; (b) and (e) go, (a), (d), (f), (g), (h) stay.
- The tentacle toes of the art.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit (13 files, one module, stated above).
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
