# PLAN-faction-helmet-merc: MERC's faceted helmet with slit visor, stitch marks and back blades

Status: ready
Pair: normal
Backlog source: developer brief of the faction series, quoted in full in `PLAN-faction-style-axis.md`. The part this plan implements:
> • MERC: one long horizontal slit Viso. The L has a central thing vertical triangular up and triangular down shape (like a stitch), the medium has two (one at each normal eye position), the heavy has two at each position where the M has one (total of 4); note the elongated shapes at the left and right back of the head (see art)

Concept sources: `docs/background/merc.md` "Suit style": "**Helmet.** A smooth, faceted dome with one narrow glowing slit visor."; "**Basic geometric forms.** Flat, faceted plates with straight edges, angled to deflect radar." `docs/art/merc/merc_medium_suit_draft.png` (head: a faceted bone-white dome, one glowing red slit across the face wrapping round the sides, a central ridge running down to a pointed chin, and two elongated blade shapes sweeping back from the sides past the back of the head). `docs/background/suit.md` "Each class must be identifiable by silhouette at thumbnail size". No `guidance/` row.
Depends on: `PLAN-faction-style-axis` and `PLAN-faction-helmet-core` (merged: this plan adds a case to its leaf `render/helmet_style_mesh` and reuses its `optics_mesh` table member, `helmetOpticsDraw` and `faction_b_heads.sh`). Runs before `PLAN-faction-armour-merc` (whose heavy chin plates seat on this helmet).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

MERC suits get their own helmet: a flat-faceted bone-white dome with one long glowing slit visor, glowing "stitch" marks across the slit that count the class (light 1, medium 2, heavy 4), and two blades sweeping back from the sides of the head.
MERC is the free-for-all side, so every FFA opponent wears it; the helmet makes MERC read as its own faction, and the stitch count gives the class a second tell next to the silhouette.

## Scope

- In:
  - `HelmetStyle::k_slit_visor` in `buildHelmetStyleMeshes` and `helmetStyleOutsideMm`: the faceted shell with its two back blades (team colour), and the optics mesh: the slit and the class's stitch marks (optics colour, glowing).
  - `factionStyle(Faction::k_merc).mesh.helmet = HelmetStyle::k_slit_visor` (MERC covers team 0 and every team but 1 and 2).
- Out (non-goals and follow-ups):
  - The MERC heavy's chin armour: `PLAN-faction-armour-merc` (seated with `helmetStyleOutsideMm(suit, k_slit_visor, ·)`); this plan's helmet has no chin plates (`PLAN-faction-helmet-core` keeps them on the compound-optics helmet only).
  - Blades longer than the head clearance sphere (the art's blades reach further back): needs the arm layout's head clearance re-searched; a follow-up.
  - Optics colour: today's optics rule (`eyeOrbColor(body_color)`, `k_glow_suit_optics`); ISSUE 26-09-28-06 stays open.
  - `body` and `capsule` models, 2D, first person, gameplay eye orbs, `//unbound/modelling`: untouched.

## Current state

- `render/helmet_style_mesh.hpp` (`PLAN-faction-helmet-core`): `HelmetMeshes {shell, optics}`, `buildHelmetStyleMeshes(suit, style)` (`k_compound_optics`: today's shell, no optics; `k_twin_domes`: CORE), `helmetStyleOutsideMm(suit, style, right, forward, up)` (a lower bound of the distance), the leaf's private sphere trace, clearance clause (head-reach sphere, stow solids, chest and yoke).
- `render/entity_effects.hpp`: `SuitMeshTable::optics_mesh`, `helmetOpticsDraw`; `addSuitBody` draws the optics mesh in `eyeOrbColor(body_color)` at `glowForAlpha(k_glow_suit_optics, 1)` instead of the optic spheres when the table has one; `addDebris` puts it on the head piece. The upload (`renderer3d_impl.cpp`) builds it per distinct `SuitMeshStyle`.
- `render/anatomy_mesh.hpp` `buildHelmetShellMesh(suit)`: today's shell (surface nets of `helmetShellOutsideMm`), the reference solid `S` below.
- `render/plate_mesh.hpp`: `FacetedFace`, `buildFacetedSolid(faces)` (planar convex faces, hard-edged, closed when the faces enclose a solid).
- Proportions as listed in `PLAN-faction-helmet-core` "Current state" (`helmet_half`, `eye_up`, `inflation`, `plate_thickness`, `bodyLandmarks(p).head_center`, `head_reach`). Today's optics line: `k_eye_inner_right` (16 mm) and `k_eye_line_step` (23 mm) in `unbound/modelling/suit/body.hpp`; a side's optics line runs out from the inner optic, its middle at about `k_eye_inner_right + k_eye_line_step` (39 mm) from the centre line: the "normal eye position".
- `tools/scene_viewer/scenes/faction_b_heads.sh` (per faction, per suit, front and side at 1.5 m, plus a two-handed-gun side shot).

## Design

All in the body frame `(right, forward, up)`, mm; meshes in the head bone's rest frame like every helmet mesh. `p = suitGeometry(suit).body_proportions`, `c = bodyLandmarks(p).head_center`, `S` = the vertices of `buildHelmetShellMesh(suit)` moved into the body frame.

### Faceted shell (the polytope `P`)

- Dependency rules: `render` is listed per target in `scripts/dependency_rules.txt`, so every new edge between render targets this plan adds (each new `deps` entry of a render target, new leaves included) gets its own `render:<from> -> render:<to>` line there in the same step as the BUILD change; `scripts/dependency-graph.sh --check` (merge gate) fails otherwise.
- Facet normals: the unit directions `d(a, e) = (sin a cos e, cos a cos e, sin e)` for elevation rings `e ∈ {60°, 30°, 0°, -30°, -60°}` with `k_merc_helmet_azimuths = 10` azimuths each, `a = 360° k / 10` (`k = 0..9`, so one facet faces straight forward and carries the light's centre stitch flat), plus straight up `(0, 0, 1)` and straight down `(0, 0, -1)`: 52 planes.
- Plane offsets: support values, `h(n) = max over v in S of n · v`. `P = {q : n · q <= h(n) for every n}`. So `P` is the circumscribed convex polytope of today's shell: it contains `S` (and with it the core head, the core jaw and everything the shell contained), and every one of its faces touches today's shell. Its signed distance (lower bound) is `max over n of (n · q - h(n))`, exact inside.
- Mesh: each face is the plane's polygon clipped by every other plane (start from a square of side 1000 mm centred on the plane's point nearest `c`, Sutherland-Hodgman against each other half-space; a face clipped to fewer than 3 corners is dropped), corners counter-clockwise seen from outside; `buildFacetedSolid` of all faces, tone `k_primary`. Faces are hard-edged (flat normals).
- Elevation `0°` ring at the eye line: the slit runs along it (below).
- If a suit's vertex leaves the head-reach sphere (clearance clause), raise `k_merc_helmet_azimuths` to 12 for every suit and record it in the constant's `\brief`.

### Back blades

Per side `σ = ±1`, one thin triangular prism, tone `k_primary`, part of the shell mesh:
- Profile triangle `R1, R2, T`: `R1` and `R2` on `P`'s surface where the rays from `c` in the directions `d(σ 80°, 10°)` and `d(σ 80°, -20°)` leave `P` (temple, upper and lower root); tip `T = c + (head_reach - k_merc_blade_tip_margin_mm) d(σ 145°, 15°)` (behind and a little above the ear, inside the head-reach sphere).
- Extruded along the profile plane's unit normal pointing toward the centre line (inward) by `k_merc_blade_thickness_mm`; five faces (two triangles, three quads), `buildFacetedSolid`. The root edge `R1 R2` lies on the shell surface, so the blade grows out of the helmet's side and stands free behind it.
- Constants: `k_merc_blade_tip_margin_mm = 8`, `k_merc_blade_thickness_mm = 8` (engineering: the tip inside the sphere the idle arms keep clear of; thick enough to show at 30 m), tuned in playtest. If the stow clearance fails for a suit, move the tip direction's azimuth toward `σ 120°` in steps of 5° until it holds for every suit and record the value.

### Slit visor and stitches (the optics mesh)

- The slit: a band from azimuth `-k_merc_slit_half_angle_deg` to `+k_merc_slit_half_angle_deg` around the face, between `up = eye_up - k_merc_slit_half_height_mm` and `eye_up + k_merc_slit_half_height_mm`, sampled every `k_merc_cast_step_deg` of azimuth; each sample point is the point where the horizontal ray from `(0, c.forward, up)` in direction `(sin a, cos a, 0)` leaves `P`, moved `k_merc_optics_proud_mm` along the face normal there. Consecutive samples form quads (two triangles each); the band is closed into a thin slab by a second copy `k_merc_optics_proud_mm` deeper (inside the facet) with side quads, so it is a closed mesh. Every vertex `k_emissive`.
- A stitch at `right = x`: an up-pointing triangle with its base on the slit's top edge (base half width `k_merc_stitch_half_width_mm` about `x`) and its apex `k_merc_stitch_height_mm` above it, and the same triangle mirrored below the slit's bottom edge pointing down; each triangle subdivided into strips no taller than 4 mm and points no farther than 4 mm apart, every point cast along `-forward` from `(right, c.forward + 1000, up)` onto `P` and moved `k_merc_optics_proud_mm` along the face normal (so a stitch crossing a facet edge follows both facets); closed into a slab as the slit. Every vertex `k_emissive`.
- Stitch positions by class: light `{0}`; medium `{±k_merc_stitch_right_mm}`; heavy `{±(k_merc_stitch_right_mm - k_merc_stitch_pair_half_gap_mm), ±(k_merc_stitch_right_mm + k_merc_stitch_pair_half_gap_mm)}`.
- The stitches glow in the optics colour like the slit (decision: they are the class tell, so they must read at range like the slit; an unlit, shell-coloured stitch would vanish at 30 m).
- Constants (engineering, tuned in playtest): `k_merc_slit_half_angle_deg = 70` (wraps round the sides as in the art), `k_merc_slit_half_height_mm = 6` (a narrow slit, about today's optic radius tall), `k_merc_cast_step_deg = 2`, `k_merc_optics_proud_mm = 1.5`, `k_merc_stitch_half_width_mm = 6`, `k_merc_stitch_height_mm = 10`, `k_merc_stitch_right_mm = 39` (`k_eye_inner_right + k_eye_line_step`: the middle of a side's optics line today, "the normal eye position"), `k_merc_stitch_pair_half_gap_mm = 9` (the heavy's pair 6 mm apart at the base).

### `helmetStyleOutsideMm(suit, k_slit_visor, q)`

`min(P(q), blade_+(q), blade_-(q))`, `P(q) = max over n of (n · q - h(n))`, each blade's the max of its five face planes' signed distances (a convex prism); every term is a lower bound of the distance, so the min is too.

### Clearance

As `PLAN-faction-helmet-core`'s clause, for both meshes of `k_slit_visor` on every suit: inside the head-reach sphere about `c`, at least `k_stow_gap - 1 mm` from every stow solid of `armLayoutStows(suit)`, shell outside the drawn `k_chest` and `k_yoke`. `P`'s corners lie at most about 9 % (1 / cos of half the facet spacing) past today's shell, which lies `plate_thickness` inside the envelope, so the shell stays inside `head_reach` (130 / 155 / 180 mm) at the top and front with the margins `PLAN-faction-helmet-core` lists.

### Files

- `faction_style.hpp`: `HelmetStyle` gains `k_slit_visor`; `factionStyle(k_merc).mesh.helmet` set to it (last step).
- `helmet_style_mesh.hpp/.cpp/_test.cc`: the `k_slit_visor` case of both functions, the constants, `mercStitchRights`.
- `suit_mesh.hpp`: the `k_head` clause already covers "any other helmet style"; only its list of styles in `HelmetStyle`'s brief changes (no code change in `suit_mesh.cpp`).
- `faction_b_heads.sh`: header comment gains MERC's correct and wrong.

### Public API sketch

```cpp
// src/unbound/render/faction_style.hpp (changed)
/// \brief ... `k_slit_visor`: a flat-faceted dome with one glowing slit visor, glowing stitch
///   marks across it (light 1, medium 2, heavy 4) and two blades sweeping back from the sides of
///   the head (MERC).
enum class HelmetStyle : std::uint8_t { k_compound_optics, k_twin_domes, k_slit_visor };
```

```cpp
// src/unbound/render/helmet_style_mesh.hpp (added)
/// \brief Azimuths per elevation ring of the `k_slit_visor` facets. Engineering.
inline constexpr int k_merc_helmet_azimuths = 10;
/// \brief (one \brief each, source "engineering, tuned in playtest" unless stated)
inline constexpr double k_merc_blade_tip_margin_mm = 8.0;
inline constexpr double k_merc_blade_thickness_mm = 8.0;
inline constexpr double k_merc_slit_half_angle_deg = 70.0;
inline constexpr double k_merc_slit_half_height_mm = 6.0;
inline constexpr double k_merc_cast_step_deg = 2.0;
inline constexpr double k_merc_optics_proud_mm = 1.5;
inline constexpr double k_merc_stitch_half_width_mm = 6.0;
inline constexpr double k_merc_stitch_height_mm = 10.0;
/// \brief The medium's stitch offset from the centre line: `k_eye_inner_right +
///   k_eye_line_step` (unbound/modelling/suit/body.hpp), the middle of a side's optics line.
inline constexpr double k_merc_stitch_right_mm = 39.0;
inline constexpr double k_merc_stitch_pair_half_gap_mm = 9.0;

/// \brief The `right` coordinates (mm, ascending) of the stitch marks on `suit`'s `k_slit_visor`
///   slit: light `{0}`; medium `{-s, s}`; heavy `{-s - g, -s + g, s - g, s + g}` with `s =
///   k_merc_stitch_right_mm`, `g = k_merc_stitch_pair_half_gap_mm`. Pure.
/// \pre `suit` valid.
[[nodiscard]] std::vector<double> mercStitchRights(suit::SuitType suit);

/// helmetStyleOutsideMm \detail gains: `k_slit_visor`: `min(P, blade_+, blade_-)` with `P(q) =
///   max over the facet normals n of (n · q - h(n))` (Design: 5 rings x k_merc_helmet_azimuths
///   directions plus up and down; `h(n)` the largest `n · v` over the vertices of
///   `buildHelmetShellMesh(suit)` in the body frame) and each blade the max of its five face
///   planes. Consequences: every vertex of `buildHelmetShellMesh(suit)` lies inside or on `P`
///   (within 1e-3 mm); the value is a lower bound of the distance.

/// buildHelmetStyleMeshes \detail gains: `k_slit_visor`: `shell` the faces of `P` (each plane's
///   polygon clipped by the others, faces with fewer than 3 corners dropped) followed by the right
///   blade's five faces and the left blade's, all through `buildFacetedSolid`, every vertex
///   `k_primary`, flat normals; `optics` the slit slab followed by one pair of stitch slabs (up
///   triangle, then down triangle) per entry of `mercStitchRights(suit)` in order, every vertex
///   `k_emissive`. Every slit and stitch vertex lies within `k_merc_optics_proud_mm` + 1e-3 of
///   `P`'s surface, outside or on it for the outer face; the slit's vertices have `up` within
///   `k_merc_slit_half_height_mm` (1e-3) of `eye_up`; every stitch's vertices lie within
///   `k_merc_stitch_half_width_mm` of its `right` and within `k_merc_slit_half_height_mm +
///   k_merc_stitch_height_mm` of `eye_up`. Both meshes mirror-symmetric in `right` (1e-3 mm),
///   closed, counter-clockwise seen from outside. The clearance clause holds.
```

### Blast radius

Static counts (`python3 rdeps.py`): `//src/unbound/render:helmet_style_mesh` about 25 (`suit_mesh` and its 24); `//src/unbound/render:faction_style` about 60 (enum gains a value). No shared header beyond these; `entity_effects` and `renderer3d_impl.cpp` need no change (the optics path exists). Expected size: about 5 changed files (`faction_style.hpp`, `helmet_style_mesh.hpp/.cpp/_test.cc`, `faction_b_heads.sh`, plus the `suit_mesh.hpp` doc line), one module, about 70 coder turns.

## Acceptance criteria

- `mercStitchRights` gives 1, 2 and 4 positions for light, medium, heavy as stated.
- For every suit, the `k_slit_visor` shell is closed, `k_primary`, flat-faceted, mirror-symmetric, contains every vertex of today's shell, and carries two blades whose tips lie behind the shell's back; the optics are the slit plus the class's stitches, all `k_emissive`, seated on the shell.
- The clearance clause holds for every `k_slit_visor` vertex on every suit.
- `factionStyle(k_merc).mesh.helmet == k_slit_visor`; CORE and DEEP rows as before.
- In the mesh model a MERC agent (team 0, and teams 3 and 4) shows the faceted helmet, a glowing slit and 1/2/4 glowing stitches by class, and no optic spheres; the debris head keeps its slit.
- `faction_b_heads.sh`: the art critic sees a faceted white dome, one long narrow glowing slit wrapping round the sides, the stitch count readable at 5 m (`faction_a_lineup.sh` front), blades sweeping back from the sides without touching a stowed or heavy-arm gun in the back shots, no gaps or z-fighting between slit and facets.
- Merge gate as `PLAN-faction-style-axis`.

## Test contract

- `mercStitchRights`: counts 1/2/4; ascending; symmetric about 0; light's is 0; the medium's two equal `±k_merc_stitch_right_mm`; the heavy's two pairs straddle the medium's positions (each pair's mean equals a medium position). Relations, not values beyond these documented ones.
- `helmetStyleOutsideMm(suit, k_slit_visor, ·)`: `<= 1e-3` at every vertex of `buildHelmetShellMesh(suit)` (containment); negative at the core head centre; positive far outside; at a blade tip `<= 1e-3`; Lipschitz `|f(a) - f(b)| <= |a - b| + 1e-6` on sample pairs.
- `buildHelmetStyleMeshes(suit, k_slit_visor)`, per suit: shell closed (every geometric edge two faces), positive volume, every vertex `k_primary`, every vertex normal one of the face planes' normals (hard edges), mirror symmetry; the blade tips' `forward` less than the minimum `forward` of `P`'s vertices; optics every vertex `k_emissive`, mirror symmetry, the slit's and stitches' bounds stated in the `\detail`, the number of connected optics pieces `1 + 2 * mercStitchRights(suit).size()` (or 1 when stitch slabs touch the slit: assert instead that each stitch position has optics vertices above and below the slit band within its half width); clearance clause.
- Smoke: `faction_b_heads.sh`, `faction_a_lineup.sh` (orchestrator, art critic).
- Do not test: the constants' values, vertex or face counts of `P`, which facets a stitch crosses, glow levels.

## Playtest steps

- P-REN (new): `./play --host` an FFA mode with bots (every agent MERC). At 5 m and 30 m third person: correct: a faceted white helmet with one glowing slit; light 1, medium 2, heavy 4 stitch marks readable at 5 m; the helmet reads as MERC at 30 m. Wrong: the slit dark or broken at facet edges, stitches merging into one blob at 5 m, blades poking through the utility arm or a stowed gun. Over-corrected: the slit as wide as a visor band, blades like horns.
- P-REN (new): Same match, the heavy with a heavy weapon idle (tilted back) seen from behind at 3 m: no blade inside the weapon.

## Sequencing

1. `faction_style.hpp`: `k_slit_visor` (row values unchanged); `helmet_style_mesh`: constants, `mercStitchRights`, the `k_slit_visor` case of `helmetStyleOutsideMm` and `buildHelmetStyleMeshes` (shell, blades, optics); tests. Green on its own (no faction uses the style yet).
2. `factionStyle(Faction::k_merc).mesh.helmet = HelmetStyle::k_slit_visor`; `faction_b_heads.sh` header; `suit_mesh.hpp` doc line.
3. STATUS (orchestrator): MERC helmet in the mesh model's per-faction helmet line.

Runs after `PLAN-faction-helmet-core` (shared new file). Not parallel with `PLAN-faction-skins` or `PLAN-faction-armour-*` (they rebuild `faction_style` dependents and edit nearby suit_mesh docs); may run in parallel with `PLAN-faction-arms-*` and `PLAN-faction-thrusters` (disjoint files) apart from `faction_style.hpp`, where each adds its own enumerator: merge in series order.

## Open questions

None. (Decided in planning without the developer: the stitch marks glow in the optics colour like the slit; the developer may overrule at review, a palette-only change.)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in (static count); shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
