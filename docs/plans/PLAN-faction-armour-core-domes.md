# PLAN-faction-armour-core-domes: the CORE heavy's translucent dome shells

Status: ready
Pair: normal
Backlog source: developer brief in the planning session of the faction series, quoted in `PLAN-faction-style-axis.md` ("Developer brief"); the part this plan implements:

> • CORE: no plates but muscle shapes with rough skin texture; only heavy has translucent plates (dome shaped)

Decision taken with the developer (recorded in `PLAN-faction-style-axis.md`): "CORE heavy: translucent dome plates at today's heavy shell sites (chest, shoulders, shins, boots, chin)."
Split from `PLAN-faction-armour-core` (the muscles) for size; this is its second half.
Concept sources: `docs/background/core.md` "Suit style": "**Heavy.** Grows translucent shells over the muscle-like armour, protection even against heavy fire."; "**Surfaces.** Slick, almost wet and glistening. Hardly a sharp edge."; "**Bioluminescent stripes.** On arms and armour"; "Colours" (emissive cyan `#55CDEB`). `docs/background/suit.md` "Classes" (heavy: "an outer shell at key parts"). No `guidance/` row covers suit art.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Prerequisites

Landed before this plan starts: `PLAN-faction-style-axis`, `PLAN-faction-skins`, `PLAN-faction-skins-merc-core`, `PLAN-faction-helmet-core` (`helmetStyleOutsideMm`, `coreHelmetDomes`), `PLAN-faction-armour-merc` (it edits `suit_mesh.cpp` before this plan), `PLAN-faction-armour-core` (`coreSkinOutsideMm`, CORE's `k_grown_muscle` row). This plan edits `render/suit_mesh.cpp` and `render/entity_effects.cpp` after them and cannot run in parallel with any plan that edits either.

## Goal

The CORE heavy grows five glassy, dome-shaped shells over its muscles (chest, both shoulders, both shins, both boots, chin), each translucent with a thin glowing cyan rim, so the heavy reads as shelled at a glance while the muscled body stays visible beneath, and the three CORE classes tell apart by silhouette as `suit.md` asks.

## Scope

- In:
  - A third mesh layer per part, `shell` (translucent), through `SuitPartMeshes`, the 3D backend's upload, `SuitMeshTable::shell_mesh`, `SuitMeshDraw::translucent`, `suitMeshDraws`, the three body draws and `addDebris`.
  - A new pure builder for a smooth dome shell on a grid (`buildDomeShell`).
  - The CORE heavy's shells at the five sites, built in `buildSuitMeshes` when `style.armour == k_grown_muscle` and the suit is the heavy.
- Out (non-goals and follow-ups):
  - Shells on the CORE light or medium (decided: heavy only), and translucent layers for DEEP or MERC (their `shell` layers stay empty).
  - Refraction, fresnel or any shader change: the shells are the existing translucent rigid-mesh pass.
  - CORE's body stripes and chin tentacles (later CORE plans).
  - The `body` and `capsule` models.

## Current state

- `render/suit_mesh.hpp`: `SuitPartMeshes { base, armor }`; `buildSuitMeshes(suit, style)`; `surfaceHit(outside, origin, direction, max_mm)`; the heavy shell sites of today's DEEP armour (`chestShell`, `shoulderArmour`'s shell, `shinPlates`' shell, `bootShell`, `chinShell` in `suit_mesh.cpp`) with their cast frames.
- `render/core_muscle.hpp` (after `PLAN-faction-armour-core`): `coreSkinOutsideMm(suit, part_index, right, forward, up)`, the CORE skin's signed distance (a lower bound, fit for `surfaceHit`).
- `render/helmet_style_mesh.hpp` (after the helmet plans): `helmetStyleOutsideMm(suit, HelmetStyle, ·)`, `coreHelmetDomes(suit)` (the two eye domes, centre and radius, body frame).
- `render/entity_effects.hpp`: `SuitMeshTable` (`base_mesh`, `armor_mesh`, ...), `SuitMeshDraw` (`mesh`, frame, `skin`), `suitMeshDraws` (per part base then armour when `armor`), `addSuitBody`, `addFirstPersonArms`, `addFirstPersonBody`, `addDebris` (base then armour per piece; `addTranslucentRigidMesh` with the fade alpha below 1).
- `render/entity_renderer.hpp`: `addTranslucentRigidMesh(..., palette, alpha, emissive_glow, skin)`: every palette alpha times `alpha`, depth-sorted translucent pass (sorted by `origin_mm`), `alpha <= 0` draws nothing.
- `render/renderer3d_impl.cpp` `buildSuitMeshUpload`: per suit and per distinct style the base layers, then the non-empty armour layers.

## Design

### The dome shell

A dome is a smooth shell draped over the skin: a polar grid of `R` rings by `S` segments (plus the centre) on the footprint of a site, each grid point cast onto the surface under it and lifted along the hit normal by `g + H (1 - ρ²)` (`ρ = ring / R` from 0 at the centre to 1 at the rim, `g = k_core_dome_gap_mm`, `H` the site's dome height): it stands `g` off the skin at the rim and `g + H` at the centre, so it rises as a dome over whatever muscles lie beneath.

- `buildDomeShell(shape)`: inner face through the grid points, outer face each point moved `thickness` along its normal; both smooth (vertices shared within a face; outer normals the input normals, inner the negated); the rim (the outer ring's side band joining inner and outer) hard-edged, tone `rim_tone`; inner and outer faces `tone`. Closed.
- Constants (engineering, in `dome_shell_mesh.hpp` or `core_muscle.hpp` as stated in the API): `k_core_dome_rings = 6`, `k_core_dome_segments = 24`, `k_core_dome_gap_mm = 4` (`k_shell_gap`'s value: a visible gap), `k_core_dome_thickness_mm = 6` (`k_chest_shell_layer`'s value), `k_core_dome_alpha = 0.45f` (the muscles read through; tuned in playtest).
- Tones: inner and outer faces `k_primary` (the team colour, slate blue, so the glass is tinted CORE); rim `k_emissive` (the player colour, cyan by default: `core.md`'s bioluminescence as a thin line along each shell's edge). The draw passes `k_glow_peak_suit_seam` as every body draw, so the rim glows like a seam and the faces do not.

### The five sites (CORE heavy only; right side, the left mirrored)

Every site's grid point `(ρ, θ)`, `θ = 2π k / S`, is cast with `surfaceHit` onto the named outside function (in the body frame, then moved into the part's bone rest frame as every cast in `buildSuitMeshes`), `max_mm = 2000`:

- Chest (`k_chest` part): front casts (from `(x, y, c.z + 1000)` along `-z`) at `(x, y) = (0, 0.15 hy) + ρ (0.7 hx cos θ, 0.55 hy sin θ)` onto `coreSkinOutsideMm(suit, chest)`; `H = 0.12 hz`.
- Shoulder (`k_shoulder_joint`): in today's pauldron cap frame (`n_c = unit(0.5, 1, 0.15)`, `e_x`, `e_y`, as `shoulderArmour`), direction `d = cos(0.3 π ρ) n_c + sin(0.3 π ρ)(cos θ e_x + sin θ e_y)`, cast from `J + 1000 d` along `-d` onto `min(D, coreSkinOutsideMm(suit, upper arm))` (`D` the drawn shoulder ball as today's pauldron casts); `H = 0.15 r` (`r` the shoulder joint's radius).
- Shin (`k_shin`): radial casts toward the axis at along `x = L (0.45 + 0.3 ρ sin θ)` from direction `cos φ f + sin φ s`, `φ = 0.3 π ρ cos θ` (`f`, `s` as today's shin clause), onto `coreSkinOutsideMm(suit, shin)`; `H = 0.25 r(0.45 L)`.
- Boot (`k_foot`): on today's boot box (the `bootShell` construction: centre `C`, half sizes `H_b`, its profile rings), the point at along `α = 0.65 + 0.25 ρ sin θ` and across `σ = 0.7 ρ cos θ`, normal the ellipse's normal (no cast: the boot is the analytic box, as `bootShell` places its grid), lifted as above; `H = 0.2 B(α)` (`B` the profile's half height).
- Chin (`k_head`): front casts (along `-forward`) at `(x, up) = (0, j_c) + ρ (0.6 jaw_half.right cos θ, 0.45 jaw_half.up sin θ)` onto `helmetStyleOutsideMm(suit, HelmetStyle::k_twin_domes, ·)`, `j_c` the core jaw box centre's height; `H = 0.15 jaw_half.forward`. Every chin-dome vertex lies below the lower edge of the lower eye dome (`coreHelmetDomes`: centre up minus radius) by at least `k_core_dome_gap_mm`; where the footprint stated here breaks that on the heavy, its vertical share `0.45` is lowered in steps of 0.05 until it holds, and the header states the shipped share.

Clearance at rest, the same functions as today's heavy-shell clauses: every shell vertex of `k_chest`, `k_shoulder_joint`, `k_shin`, `k_foot` lies at least `k_stow_gap - 1 mm` from every stow solid and outside every orb cavity; `k_chest`, `k_shin`, `k_foot` shells outside every firable column. Where a site breaks one, the coder shrinks that site's footprint shares (both together, steps of 0.05) until it holds and writes the shipped values in the header.

### The translucent layer through the draw path

- `SuitPartMeshes` gains `EntityMeshData shell` (empty for every part of every style but the CORE heavy's five sites); the mirror rule covers it like `armor`.
- `buildSuitMeshUpload`: after a style's non-empty armour layers, its non-empty shell layers, indices into `SuitMeshTable::shell_mesh[s][i]` (shared between factions with equal styles, as `armor_mesh`).
- `SuitMeshDraw` gains `bool translucent = false`. `suitMeshDraws`: after a part's armour draw, when `armor` and `shell_mesh[s][i]` has a value, that mesh on the same frame with `translucent = true`, `skin = k_none`. The scopes keep their part rules (the first-person arms include the shoulder shell; the first-person body leaves out the head's, chin dome included).
- `addSuitBody`, `addFirstPersonArms`, `addFirstPersonBody`: a `translucent` draw goes through `addTranslucentRigidMesh(..., palette, k_core_dome_alpha, k_glow_peak_suit_seam, draw.skin)`; every other draw as before.
- `addDebris`: after a piece's armour, its `shell_mesh` when it has a value, always translucent with alpha `k_core_dome_alpha * debrisAlpha(...)`.
- Sorting: a shell draw sorts by its part's frame origin (the bone joint), as every translucent rigid draw; one agent's shells may sort imperfectly against each other. Accepted: the five domes rarely overlap on screen; the art critic judges.

### Public API sketch

```cpp
// src/unbound/render/dome_shell_mesh.hpp (new leaf, target //src/unbound/render:dome_shell_mesh,
// deps :entity_vertex only)
namespace unbound::render3d {

/// \brief A smooth dome shell on a polar grid: `inner[0]` the centre point, then `rings` rings of
///   `segments` points each, ring-major (ring `k` point `j` at `1 + (k - 1) segments + j`, `k = 1
///   .. rings`), the inner face's points; `normal` the unit outward normal at each.
struct DomeShellShape {
    std::vector<std::array<float, 3>> inner;
    std::vector<std::array<float, 3>> normal;
    int rings = 0;
    int segments = 0;
    float thickness = 0.0f;
    MeshTone tone = MeshTone::k_primary;
    MeshTone rim_tone = MeshTone::k_emissive;
};

/// \brief The closed shell of `shape`: inner face, outer face (`inner + thickness * normal`) and
///   the rim band joining their outer rings.
/// \pre `rings >= 1`, `segments >= 3`, `inner.size() == normal.size() == 1 + rings * segments`,
///   normals unit, `thickness > 0`. Returns an empty mesh when a count or size condition or
///   `thickness > 0` fails; a non-unit normal gives an unspecified mesh.
/// \detail Each face is a triangle fan around the centre to ring 1 and quads (two triangles,
///   fixed diagonal) between consecutive rings, smooth (one vertex per grid point per face; outer
///   normals `normal`, inner normals `-normal`), wound counter-clockwise seen from outside (the
///   outer face from `+normal`, the inner from `-normal`), tone `tone`. The rim: per segment one
///   quad from the inner ring-`rings` edge to the outer one, its own vertices with the flat normal
///   pointing away from the dome's centre point, tone `rim_tone`. Closed (every geometric edge
///   two faces); every outer vertex `thickness` from its inner point (1e-3 mm); exactly the rim's
///   vertices have `rim_tone` (when it differs from `tone`). Deterministic.
[[nodiscard]] EntityMeshData buildDomeShell(DomeShellShape const& shape);

}  // namespace unbound::render3d
```

```cpp
// src/unbound/render/core_muscle.hpp (gains)
/// \brief CORE heavy dome constants: polar grid, gap to the skin, shell thickness, draw alpha.
inline constexpr int k_core_dome_rings = 6;
inline constexpr int k_core_dome_segments = 24;
inline constexpr float k_core_dome_gap_mm = 4.0f;
inline constexpr float k_core_dome_thickness_mm = 6.0f;
inline constexpr float k_core_dome_alpha = 0.45f;
```

```cpp
// src/unbound/render/suit_mesh.hpp (changed)
/// \brief One part's three mesh-mode layers: `base` (never empty), `armor` and `shell` (no
///   vertices when the part has none; `shell` is drawn translucent). All in the part's bone rest
///   frame.
struct SuitPartMeshes {
    EntityMeshData base;
    EntityMeshData armor;
    EntityMeshData shell;
};
// buildSuitMeshes \detail gains: "`shell` empty for every part unless `style.armour ==
//   k_grown_muscle` and `suit` is the heavy; then non-empty exactly for `k_chest`, both
//   `k_shoulder_joint`, both `k_shin`, both `k_foot` and `k_head`: the dome of its site (the
//   plan's site list restated), `buildDomeShell` with `k_core_dome_rings`, `k_core_dome_segments`,
//   `k_core_dome_thickness_mm`, tone `k_primary`, rim `k_emissive`; every inner point `g + H (1 -
//   ρ²)` (1e-3) along its normal from its hit; the clearance clauses above; the chin dome below
//   the eye domes by `k_core_dome_gap_mm`. A left part's shell is its right twin's mirrored."
```

```cpp
// src/unbound/render/entity_effects.hpp (changed)
// SuitMeshTable gains:
///   `shell_mesh[s][i]`: part `i`'s translucent shell layer, empty when it has none.
    std::array<std::array<std::optional<std::size_t>, unbound::k_body_part_max>, k_suits>
        shell_mesh{};
// SuitMeshDraw gains:
///   `translucent`: the draw is a part's shell layer, drawn with `addTranslucentRigidMesh` at
///   `k_core_dome_alpha`; false for every other draw.
    bool translucent = false;
// suitMeshDraws \brief: "... then, when `armor` and `armor_mesh[s][i]` has a value, that mesh
//   ...; then, when `armor` and `shell_mesh[s][i]` has a value, that mesh on the same frame with
//   `translucent` true, `skin` k_none ..." (every scope by its part rule).
// addSuitBody / addFirstPersonArms / addFirstPersonBody \brief: "... a `translucent` draw is one
//   `addTranslucentRigidMesh(draw.mesh, frame, palette, k_core_dome_alpha, k_glow_peak_suit_seam,
//   draw.skin)`; every other draw `addRigidMesh` as before."
// addDebris \brief: "... then `shell_mesh[suit_type][part_index]` when it has a value, always
//   with `addTranslucentRigidMesh` at `k_core_dome_alpha * debrisAlpha(pose_ns - born_ns)`."
```

### Blast radius

Static count from the BUILD files (the registry was unreachable in planning):

| Target | Dependents |
|---|---|
| `//src/unbound/render:dome_shell_mesh` (new) | 0 today; after: `suit_mesh` and its 24 |
| `//src/unbound/render:suit_mesh` | 24 |
| `//src/unbound/render:entity_effects` | 18 |
| `//src/unbound/render:core_muscle` | 25 (itself and `suit_mesh`'s) |
| `//src/unbound/render:backend_3d` | 9 |

Expected size: 3 new files (`dome_shell_mesh.hpp/.cpp`, `dome_shell_mesh_test.cc`), 10 changed (`render/BUILD.bazel`, `scripts/dependency_rules.txt` (`render:dome_shell_mesh -> render:entity_vertex`, `render:suit_mesh -> render:dome_shell_mesh`), `core_muscle.hpp`, `suit_mesh.hpp/.cpp`, `suit_mesh_test.cc`, `entity_effects.hpp/.cpp`, `entity_effects_test.cc`, `renderer3d_impl.cpp`), one module; about 110 coder turns.

## Acceptance criteria

- `buildDomeShell` meets its contract.
- `buildSuitMeshes`: `shell` empty for every part of every DEEP and MERC suit and of the CORE light and medium; the CORE heavy has a shell on exactly eight parts: `k_chest`, both `k_shoulder_joint`, both `k_shin`, both `k_foot`, `k_head`; each inner point at its stated lift; the clearance clauses hold (shipped shares in the header where trimmed); left shells mirror right ones.
- `suitMeshDraws` emits a part's shell draw after its armour draw exactly when `armor` and the shell exists, with `translucent` true; no other draw is translucent.
- The CORE heavy draws its shells translucent (alpha `k_core_dome_alpha`) in the body, first-person and debris draws; nothing else changes for any other suit.
- In `faction_a_lineup.sh` (5 m front, side, back; 50 m front) the CORE heavy shows glassy slate domes over chest, shoulders, shins, boots and chin, each with a thin glowing rim, the muscles visible through them; the three CORE classes tell apart at 50 m; no dome intersects the body, a stowed gun or an orb; no flicker between overlapping domes at 5 m.
- The merge gate passes.

## Test contract

- `buildDomeShell` (`dome_shell_mesh_test.cc`): a flat disc grid (all normals `+z`) and a spherical cap grid; `rings` 1 and 4, `segments` 3 and 24. Relations: closed; positive volume; every outer vertex `thickness` from its inner point along its normal; exactly the rim's vertices `rim_tone` (and none when `rim_tone == tone`); vertices per face equal one per grid point (the smooth sharing), the rim's own per segment; deterministic. Each precondition violation returns an empty mesh.
- `buildSuitMeshes` (`suit_mesh_test.cc`): `shell` empty everywhere for `SuitMeshStyle{}` (DEEP), the MERC style, and the CORE style on light and medium; on the CORE heavy non-empty exactly for the listed kinds; every shell vertex's distance from the skin (the site's outside function, body frame) at least `k_core_dome_gap_mm - 0.5` (the rim) and at most `g + H + thickness + 0.5`; the clearance clauses; the chin dome below the eye domes; mirror rule.
- `suitMeshDraws` (`entity_effects_test.cc`): a table with a shell index on one part: with `armor` the shell draw follows that part's armour draw with `translucent` true, `skin` k_none, glow weight 0; with `armor` false no shell draw; in `k_first_person_body` no head shell draw; in `k_first_person_arms` the shoulder shell draws.
- `addSuitBody`, `addDebris`: no new test (no draw sink, ISSUE 26-10-12-01).
- Smoke: `faction_a_lineup.sh`; `death_debris_a_blast_kill.sh <out> --ego-team 1 --suit heavy` (domes fade with the pieces).
- Do not test: the site shares, `H` shares, alpha, gap, thickness values, the grid counts.

## Playtest steps

- CORE heavy (`suit_model = mesh`; bots on team 1 in the heavy; at 2, 10, 50 m; front, side, back; daylight and a dark map). Correct: five glassy, slate-tinted domes over chest, shoulders, shins, boots and chin, the muscles visible through them, a thin cyan rim on each; the heavy reads shelled at 50 m. Wrong: domes opaque or invisible, flickering when one passes another, poking through the body, a rim that blooms. Over-corrected: domes as big bubbles hiding the body shape.
- Death debris of a CORE heavy: the domes fall with their parts and fade out with them.

## Sequencing

1. `dome_shell_mesh.hpp/.cpp`, BUILD target, `dependency_rules.txt` edge, `dome_shell_mesh_test.cc`. Green on its own.
2. `SuitPartMeshes::shell` (always empty yet), `SuitMeshTable::shell_mesh`, `SuitMeshDraw::translucent`, `suitMeshDraws`, the body draws, `addDebris`, the upload in `renderer3d_impl.cpp`, `entity_effects_test.cc`. Nothing visible changes.
3. The dome constants in `core_muscle.hpp`; the five sites in `buildSuitMeshes` for the CORE heavy (dep `:dome_shell_mesh`); the `\detail`; `suit_mesh_test.cc`. Clearance trimming here. Art shots.

Step 1 may run in parallel with step 2 (disjoint files); step 3 needs both.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (brief, decision, background docs, or a stated engineering choice).
- [x] No new dependency edge violates MAP.md; new render edges listed; no include cycle.
- [x] Blast radius filled in (static count); the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
