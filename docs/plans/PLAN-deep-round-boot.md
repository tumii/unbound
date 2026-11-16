# PLAN-deep-round-boot: the DEEP boot as a round shape

Status: ready
Pair: art-ultra
Backlog source: docs/backlog/improve-visual-fidelity.md (runway piece VF-04, follow-up "DEEP round shapes")
Concept sources: none. Art canon: docs/background/deep.md.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

DEEP's boot is an eight-sided faceted shell and reads as a polygon from behind and from the side. Developer, 2026-11-16: DEEP's "outer edges (wedge shape) is hard, but the plates are smooth. I think I primarily aimed at the number of vertices for the round shapes (like back of boots, etc)". The DEEP boot becomes a smooth round shell whose points per ring follow the mesh quality, as CORE's foot already does. MERC keeps its faceted boot.

## Scope

- In: on `ArmourStyle::k_scale_plates` (DEEP) the `k_foot` base is a smooth `k_primary` loft sized by `loftSegments`.
- Out:
  - MERC's boot (`k_faceted_plates`): unchanged, eight flat sides. CORE's foot: unchanged.
  - DEEP's plates, hulls, greaves, chevrons and the boot shell plate: unchanged (smooth plates, hard wedge edges stay).
  - The foot's profile along its length (`k_foot_profile`, six rings, shared by all three factions): unchanged. If the heel still reads angular in the side view after this plan, more profile rings are a follow-up for all factions.

## Current state

Read at `2e15e04`, `src/unbound/render/suit_mesh.cpp` and `suit_mesh.hpp` (`//src/unbound/render:suit_mesh`):

- `footRings(center, half)`: the six elliptical rings of `k_foot_profile` in the boot's box.
- `footMesh(center, half)`: `buildFacetedLoft(footRings, k_boot_segments 8, MeshTone::k_primary)`; the base of `k_foot` for DEEP and MERC.
- `footSkinMesh(center, half, quality)`: `buildLoft(rings, S, MeshTone::k_undersuit)` with `S = loftSegments(rings, quality)` rounded up to a multiple of `k_boot_segments`; the base of `k_foot` when `context.skin_boot` (`style.armour == k_grown_muscle`, CORE).
- The part switch (`case BodyPartKind::k_foot`): `.base = context.skin_boot ? footSkinMesh(a, boot, context.quality) : footMesh(a, boot)`, `.armor = layout.boot_shell ? bootShell(...)`. `bootShellOver` places the shell on the ring ellipses themselves (`bootRingAt`), `k_shell_gap` out along the ellipse normal, not on mesh vertices.
- `suit_mesh.hpp`: the `k_foot (every suit)` clause of the scale-plates section documents the faceted shell of 8 points per ring; the grown-muscle section documents the smooth base "`S` points per ring, `S` being `loftSegments(rings, quality)` rounded up to a multiple of 8 ... so every ring point of the faceted boot shell ... is a vertex of this base".
- `render/loft_mesh.hpp`: `loftSegments(rings, quality)`, `buildLoft`, `buildFacetedLoft`.
- No issue file is closed. STATUS.md lists the round parts sized by quality ("smooth feet" among them).

## Design

One file pair in one module. `footSkinMesh` gains the tone as a parameter and DEEP calls it with `k_primary`; MERC alone keeps `footMesh`.

- The part context gains `bool round_boot` = `style.armour == render::ArmourStyle::k_scale_plates`. The switch becomes: `skin_boot` -> `footSkinMesh(a, boot, quality, k_undersuit)` (today's CORE result, unchanged vertex for vertex); else `round_boot` -> `footSkinMesh(a, boot, quality, k_primary)`; else `footMesh(a, boot)`.
- CORE's ring-by-ring skin layout that follows `footSkinMesh` stays CORE-only.
- Why this is safe for the boot shell and the foot's bounds: a smooth ring's points lie on the same ellipses the eight-point ring samples, so every vertex stays inside the box the faceted shell is inscribed in and inside the ellipse the boot shell stands `k_shell_gap` off; the eight faceted ring points are among the smooth ring's points (`S` is a multiple of 8). The existing tests "the boot lies inside the drawn foot" and "every ring's lowest point on the sole" apply unchanged and must pass for DEEP.

Numbers: none new. `S` follows `loftSegments` (48 at `high`, 72 at `ultra` for radii from 28 to 230 mm, `render/mesh_quality.hpp`), rounded up to a multiple of 8.

### Public API sketch

No signature changes. `suit_mesh.hpp` Doxygen of `buildSuitMeshes`, scale-plates section, `k_foot` clause, becomes:

```cpp
///   - `k_foot` (every suit): base `k_primary` vertices, a closed smooth `buildLoft` of `S`
///     points per ring, `S` being `loftSegments(rings, quality)` rounded up to a multiple of 8,
///     through rings inscribed in the core foot box with half sizes grown by `γ` (as before),
///     running along local `forward` from its rear face to its front face, its lowest vertices on
///     its bottom face (the flat sole). So `S` is never lower at `k_ultra` than at `k_high`, and
///     every vertex lies on its ring's ellipse. Armour as before.
```

The faceted-plates (MERC) section keeps the faceted wording: if it refers to the scale-plates clause for the foot, the coder moves the eight-point sentence there so MERC's contract still says "closed `buildFacetedLoft` boot shell (8 points per ring)".

### Blast radius

`//src/unbound/render:suit_mesh`: 37 dependents; the header changes in comments only. Expected size: 2 files, one module, about 25 coder turns plus the art rounds.

### Derived data

None in tables or maps. The DEEP suit's triangle count rises by the two boots (from 8 to `S` points per ring over six rings); `tools/mesh_stats` shows it. Fidelity sheets under `generated/sv/` are regenerated by the art pair.

## Acceptance criteria

For each suit (light, medium, heavy) and each quality (`high`, `ultra`):

1. DEEP (`k_scale_plates`): each `k_foot` base has `S` points per ring with `S` a multiple of 8 and `S == ` the CORE foot base's points per ring for the same suit and quality; every base vertex is `k_primary`.
2. DEEP: every base vertex lies inside the drawn foot part and every ring's lowest point is on the sole (the existing boot tests pass for DEEP unchanged).
3. MERC (`k_faceted_plates`): the `k_foot` base is vertex for vertex what it is before this plan.
4. CORE (`k_grown_muscle`): the `k_foot` base is vertex for vertex what it is before this plan.
5. DEEP's boot shell armour mesh is vertex for vertex unchanged.
6. The art pair's before and after sheets of `deep_light`, `deep_medium`, `deep_heavy` (back and side, shaded and clay) are in the hand-off under `generated/sv/`; the commit message names the directory.

Not established by the planner: the look; whether the heel's side profile needs more rings.

## Test contract

`buildSuitMeshes(suit, style, quality)` for `k_foot`:
- Classes: three suits x three armour styles x two qualities; left and right foot.
- Assert by relation: DEEP's base vertex count equals CORE's base vertex count for the same suit and quality, and exceeds MERC's; DEEP's points per ring at `k_ultra` are at least those at `k_high`; tones; containment in the drawn foot; sole contact; left and right mirror.
- Smoke: `buildSuitMeshes` for DEEP on each suit builds a closed foot base (every edge shared by two triangles).

Do not test: the literal counts 48 or 72, vertex coordinates, `k_foot_profile` values.

## Playtest steps

**P-REN-89** (scene viewer `--faction deep`, each suit, `--mesh-quality high`, 720p; camera 1 m behind and beside the feet): correct: the boot's heel and sides are round with no visible flat sides, the instep plate sits on it as before; wrong: flat facets on the boot, the plate floating or sunk; MERC's boot still has its eight flat sides.

## Sequencing

1. `suit_mesh.cpp`: tone parameter on `footSkinMesh`, `round_boot` in the context, the switch. `suit_mesh.hpp`: the clause.

Parallel: not with another plan editing `suit_mesh.cpp` (VF-13 to VF-16 when written); disjoint from the thruster, primitive-level and terrain plans.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch: no new function; the changed clause is quoted.
- [x] Every number has a source; criteria recomputed from the rule.
- [x] Current state cited from code read for this plan.
- [x] No probe: no geometry moves outside the ellipses the present shell already samples (argument in Design); the existing containment tests assert it.
- [x] Playtest ID free after P-REN-88; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation invariants hold (render only).
- [x] Criteria and test contract cover the "In" line.
- [x] Open questions empty.
