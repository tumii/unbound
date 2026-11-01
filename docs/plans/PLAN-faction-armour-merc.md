# PLAN-faction-armour-merc: MERC's flat faceted plates

Status: ready
Pair: normal
Backlog source: developer brief in the planning session of the faction series, quoted in `PLAN-faction-style-axis.md` ("Developer brief"); the part this plan implements:

> Armor plates: […] Merc: under-arm and shin become simple cylinders with one edge on the outside (middle finger to elbow line and front of shins) (radar breaking stealth fighter style); body armor also become one plate with at least one outwards facing angle; breast plate should have a vertical and horizontal line; no under armor like Deep, the large off-white plates themselves have a low glow to them.

Clarified by the developer after the first draft (binding): the MERC main plates carry no emissive feature: the chest plate and every other torso, shoulder, upper-arm, thigh and shell plate is pure bone white; only the forearm and shin plates have a low glow; the glowing pattern belongs to the undersuit (`PLAN-faction-skins-merc-core`). The breastplate's "vertical and horizontal line" are ridges in the plate's shape, not drawn lines, seams or gaps: stealth-fighter facets that break radar waves, and every MERC plate is built that way (flat facets meeting at sharp outward ridges).

Decision taken with the developer (recorded in `PLAN-faction-style-axis.md`): "MERC armour per class: light forearms, shins and the chest plate; medium adds upper arms and thighs as edged cylinders, the torso plate down to the pelvis and flat shoulder plates; heavy adds today's heavy shell sites (chest, shoulders, shins, boots, chin) as flat faceted double plates."
Concept sources: `docs/background/merc.md` "Suit style" ("Flat, faceted plates with straight edges, angled to deflect radar"; "Bone white, clean and bright"), "Colours" (emissive coral red `#F05252`); `docs/background/suit.md` "Classes" (light: plates only at the thrusters and a breastplate; medium: layered armour; heavy: the medium's plus an outer shell; "A heavier class adds armour to the lighter one; it never replaces it"; "identifiable by silhouette at thumbnail size"), "Colours" (emissive: "small glowing elements: status lights, seams, stripes"). No `guidance/` row covers suit art.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Prerequisites

Landed before this plan starts: `PLAN-faction-style-axis` (`faction_style.hpp`, `buildSuitMeshes(suit, SuitMeshStyle)`, `SuitMeshTable::faction`), `PLAN-faction-skins` (`SkinPattern` in `addRigidMesh`, `SuitMeshDraw::skin`), `PLAN-faction-helmet-merc` (the MERC helmet; this plan seats the heavy's chin plates on it). This plan edits `render/suit_mesh.cpp` after the skin and helmet plans and before `PLAN-faction-armour-core`; it cannot run in parallel with any of them.

## Goal

MERC suits stop wearing DEEP's chevrons: their armour becomes a few large, flat-faceted, pure bone-white plates, the forearm and shin plates each with one sharp outward edge and a low glow, every plate made of flat facets meeting at sharp outward ridges (stealth-fighter style), the chest plate with a vertical and a horizontal ridge, and per class the plate set the developer chose, so a MERC reads as MERC at a glance and its class still reads by silhouette.

## Scope

- In:
  - `ArmourStyle::k_faceted_plates`, and MERC's row `factionStyle(k_merc).mesh.armour = k_faceted_plates`.
  - A new render leaf with the MERC plate set per class (`MercArmour`, `mercArmour`), the edged-tube builder (`buildEdgedTube`), the ridge rule for the faceted plates and the MERC reach.
  - `buildSuitMeshes(suit, style)` with `style.armour == k_faceted_plates`: the MERC armour layer of every part (below); bases unchanged.
  - The low glow of the MERC forearm and shin plates only: a self-glow tone bit (`k_tone_self_glow_bit`, render/entity_vertex.hpp) set on exactly those vertices, read by the entity shader. No other MERC plate glows, and no MERC plate has an emissive vertex.
- Out (non-goals and follow-ups):
  - The undersuit (bases, skin patterns, colours): `PLAN-faction-skins*`.
  - The helmet and its optics: `PLAN-faction-helmet-merc`. The boot base and the pack shell stay as today.
  - DEEP's and CORE's armour (DEEP keeps today's; CORE: `PLAN-faction-armour-core`).
  - Arm-mounted items (side-arm strap, pin, melee rail, wrist laser): they keep today's positions, which this plan's forearm keeps seated (Design).
  - The `body` and `capsule` models.
  - Follow-up for the developer (not in this plan): shoulder straps that anchor the pack (`suit.md` light: "a breastplate that anchors the pack") are left out for MERC, which the brief's "one plate" asks for; whether MERC wants a pack anchor is a later art call.

## Current state

- `render/suit_mesh.hpp` `buildSuitMeshes`: the armour clauses per kind (chest breastplate and cascade, abdomen and pelvis cascades, hip tassets, yoke straps, shoulder pauldron and shell, upper-arm and thigh chevrons, forearm hull `buildTubeShell`, shin greave plus chevrons plus shell, boot shell, chin plates), the envelope (`armorReach`), the torso and arm clearance clauses (firable columns, stow solids, orb cavities) and the mirror rule. `render/suit_mesh.cpp`: `partMesh` (anonymous namespace, line ~1161) dispatches per kind; the cast helpers (`CastFrame`, `seat`, `frontSeat`, `seatedPlate`, `torsoBox`, `capSeat`, `shellShape`) and `chestShell`, `shoulderArmour`, `shinPlates`, `bootShell`, `chinShell` live there.
- `render/plate_mesh.hpp`: `buildFacetedSolid`, `buildShellPlate` (hard-edged grid plates, single or double layer, standoffs, lip tone).
- `unbound/modelling/suit/armor.hpp`: `armorLayout(suit)` (DEEP's layout; `plate_thickness` 6/9/10 mm light/medium/heavy), `k_plate_seat_gap` 1 mm, `k_shell_gap` 4 mm, `k_shell_layer_gap` 3 mm, `k_chest_shell_layer` 6 mm, `armorReach`.
- `unbound/modelling/suit/forearm_hull.hpp`: `forearmHull(suit, side)` (axis, `side` outward-and-down ridge, `elbow_outer_radius = r + t`, `front_outer_radius`, `front_along`); the side-arm strap, pin and melee rail are seated on its ridge (`forearmRidgePoint`).
- `render/entity_renderer.hpp`: `addRigidMesh(..., float emissive_glow, SkinPattern skin)` (after `PLAN-faction-skins`); a rigid draw's `tone_glow` is 1 for `k_emissive` and 0 for every other tone (`entity_renderer.cpp` ~681); the fragment adds `hue(palette[tone]) * glow.x * tone_glow[tone]`.
- `render/glow_tuning.hpp`: `k_glow_peak_suit_seam = 0.6` (below `k_bloom_threshold`), the glow every suit body draw passes.
- `render/entity_effects.hpp`: `SuitMeshDraw`, `suitMeshDraws`, `addSuitBody`, `addFirstPersonArms`, `addFirstPersonBody`, `addDebris`.
- Issues touching the area, not closed here: ISSUE 26-10-24-01 (torso armour contract loose), 26-10-24-04 (arm armour), 26-10-21-19 (heavy shells read as one slab), 26-10-03-00 (heavy knee horns). They describe DEEP's plates and stay open.

## Design

### Where the code goes

- New leaf `src/unbound/render/merc_armour_mesh.hpp/.cpp`, target `//src/unbound/render:merc_armour_mesh`, deps `:entity_vertex`, `:plate_mesh`, `//unbound/modelling:suit`, `//unbound/common:suit`. It holds the data and the pure builder that need no suit-mesh internals: `MercArmour`, `mercArmour`, `k_merc_*` constants, `EdgedTubeShape`, `buildEdgedTube`, `mercArmourReachMm`.
- `render/suit_mesh.cpp` gains, in its anonymous namespace, `mercPartArmour(part, joint, context, suit)` beside `partMesh`, reusing the cast helpers there (they are private to that file; moving `surfaceHit` and the cast helpers to a leaf is a refactor this plan does not do). `buildSuitMeshes` calls it instead of `partMesh`'s armour when `style.armour == ArmourStyle::k_faceted_plates`; bases come from the same code as today for every style.
- New dependency edges, added to `scripts/dependency_rules.txt`: `render:merc_armour_mesh -> render:entity_vertex`, `render:merc_armour_mesh -> render:plate_mesh`, `render:merc_armour_mesh -> modelling`, `render:suit_mesh -> render:merc_armour_mesh`. `entity_effects` does not change (the glow rides the mesh tones). `render:suit_mesh -> render:helmet_style_mesh` exists after the helmet plans.

### The MERC plate set

`mercArmour(suit)` (constexpr table, indexed by `SuitType`):

| Flag | Light | Medium | Heavy |
|---|---|---|---|
| `forearms`, `shins`, `chest_plate` | yes | yes | yes |
| `upper_arms`, `thighs`, `abdomen_plate`, `pelvis_plate`, `shoulder_plates` | no | yes | yes |
| `chest_shell`, `shoulder_shell`, `shin_shell`, `boot_shell`, `chin_shell` | no | no | yes |

Every heavier row has every flag of the lighter row (`static_assert`). Thickness `t = armorLayout(suit).plate_thickness` (the same plate thickness as today's armour: 6, 9, 10 mm), `g_s = k_plate_seat_gap`. No MERC part gets chevrons, straps, tassets, a greave or a forearm hull.

### The edged tube (forearms, shins, upper arms, thighs)

A conic tube whose section is a circle except for one sharp ridge: the outer profile at along-coordinate `x` is the circle of radius `r(x)` (linear from `radius` at `start` to `end_radius` at `end`) with the arc within `±θ_e` of the ridge direction `edge` replaced by the two tangent lines from the apex `A(x) = axis(x) + (1 + e) r(x) edge` to the circle, `θ_e = acos(1 / (1 + e))`, `e = k_merc_edge_share`. The inner profile is the same shape for the radius `r(x) - t` (its apex at `(1 + e)(r(x) - t)`). `arc < 1` opens the tube on the side opposite `edge` (centred on `-edge`), closed by two flat side faces. Two flat end faces close it. Round part smooth (vertices shared along the round sections, radial normals), the two tangent faces and the end and side faces flat (own vertices, flat normals), so the ridge reads as one hard line and the rest as a plain cylinder.

`k_merc_edge_share = 0.25` (engineering): the apex stands a quarter radius out (about 12 mm on a medium forearm), so `θ_e = acos(0.8) ≈ 36.9°`. The bound that matters: the forearm's mounts sit on the hull ridge 45° from MERC's ridge (below), and they stay on the round part while `θ_e < 40°`, i.e. `e < 1 / cos 40° - 1 ≈ 0.305` (static_assert).

Per part (right side; the left is the mirror, as every left part), in the part's bone rest frame, `a`, `b`, `u = unit(b - a)`, `L = |b - a|`, `r(x)` the core part's cone radius at `x`, `R_b` its end radius:

- Forearm (every class): `start = a + s_0 u` with `s_0 = k_joint_draw_share * r_elbow` (`r_elbow` the core right `k_elbow_joint` radius: the tube starts where the drawn elbow ball ends), `end = a + H.front_along u` (`H = forearmHull(suit, k_right)` moved into the bone frame), radii `H.elbow_outer_radius` and `H.front_outer_radius` (the hull's own outer radii, so the round part lies exactly where the hull's outer face lies), `edge` = `+x` made orthogonal to `u` (outward: the back of the forearm, the line from the middle finger to the elbow with the forearm forward and the thumb up), `arc = 1`, thickness `t`. Consequence: the hull's ridge line (`forearmRidgePoint`, `H.side`, outward and down, 45° from `edge`) lies on the round part, so the side-arm strap, pin, melee rail and wrist laser box keep their seats unchanged.
- Shin (every class): `start = a + R_a u`, `end = b` (today's greave span), outer radii `r(x) + t` (today's greave), `edge = f` (the frame's `+z` made orthogonal to `u`: down the front of the shin), `arc = 1`.
- Upper arm (medium, heavy): `start = a + 0.1 L u`, `end = a + (L - min(R_b / 2, L / 3)) u`, outer radii `r(x) + g_s + t`, `edge` = `+x` made orthogonal to `u`, `arc = 1`.
- Thigh (medium, heavy): `start = a + (L / 4) u`, `end = a + (L - min(R_b / 2, L / 3)) u` (today's thigh-chevron span), outer radii `r(x) + g_s + t`, `edge = unit(0.6, 0, 1)` made orthogonal to `u` (front-outer, today's thigh-chevron direction), `arc = 0.75` (open toward the inner thigh, so the two thighs never cross in a stride).

### The ridge rule (every MERC plate)

Every MERC plate is a set of flat facets that meet at sharp, outward ridges (the developer: stealth-fighter style, to break radar waves). The edged tubes carry one ridge each (above). Every grid plate (`buildShellPlate`) gets its ridges from its grid offsets: a ridge line is a grid row or column whose offset is raised, and the offset falls off linearly to the plate's edges, so that between a ridge and an edge each facet is flat in offset (a plane over the near-flat front of the torso; on a curved site it follows the cast surface, the ridge still the sharpest fold). With a ridge column `j_r` and, where stated, a ridge row `i_r`, and a rise `ρ_r`:

`offset_ij = base + ρ_r (1 - |σ_j| / σ_max) + ρ_r (1 - |y_i - y_r| / Y_i)`, the second term only for plates with a ridge row, `σ_j` the column's across share (0 on the ridge column), `σ_max` the outermost share, `y_r` the ridge row's height, `Y_i` the distance from `y_r` to the plate's top edge for rows above it and to its bottom edge for rows below. No plate has a gap, a groove, a strip or any emissive vertex. The rule is the pure function `mercRidgeOffset` (API sketch); every MERC grid plate takes its offsets from it.

### The torso plate (chest every class; abdomen and pelvis medium and heavy)

One plate in look, three meshes in fact (the chest, abdomen and pelvis ride their own bones): each piece a single-layer `buildShellPlate` of `R` rows by 5 columns, seated by front casts onto the core part (as today's breastplate: a cast at `(x, y)` from `(x, y, c.z + 1000)` along `-z`, point moved `o` along the hit normal), tone `k_primary`, thickness `t`. Columns at `x_j = σ_j hx(y)` with `σ = (-0.9, -0.45, 0, 0.45, 0.9)`; offsets by the ridge rule with `base = g_s`, `ρ_r = t`, ridge column `j = 2` (the keel: one vertical outward edge down the centre, a flat face falling away on each side, the "outwards facing angle").

- Chest (every class): 5 rows, the top at `y = hy - ρ / 4`, the bottom at `y = -hy + ρ` (today's breastplate rows' top and bottom), the middle row the ridge row at `y_r = c.y + 0.1 hy` (just below the pectoral line), one row halfway between it and each edge. The keel and this horizontal ridge are the developer's "vertical and horizontal line": the plate rises `2 t` above `g_s` where they cross and falls to `g_s` at its four corners, four flat facets (one per quadrant). One continuous plate, no gap.
- Abdomen: 3 rows from `hy - ρ / 4` to `-hy + t`; keel only (no ridge row).
- Pelvis: 3 rows from `hy - t` to `-hy + 2 t`; the column shares scale linearly from `σ` at the top row to `0.45 σ` at the bottom row (the plate narrows to the crotch); keel only.
- Each piece's top edge sits under the piece above at rest only as close as the core parts lie; the rest gap between pieces is measured, not promised (the suit test prints it).

### Shoulder plates (medium, heavy)

A single-layer, 3 rows by 3 columns flat plate on the shoulder cap, seated with today's shoulder-shell casts (`shoulderArmour`'s cap frame `n_c`, `e_x`, `e_y`; rows at `0.9 B_y`, `-0.1 B_y`, `-1.1 B_y`; column `j` at the angle `(-1 + j) 0.4 π`), thickness `t`, `k_primary`, offsets by the ridge rule with `base = g_s`, `ρ_r = t`, ridge column `j = 1`: two flat facets with a sharp ridge over the top of the shoulder.

### Heavy shells (heavy)

Today's five heavy shell sites, with today's casts, layers, gaps, standoffs and tones, but each grid coarsened to 3 rows by 3 columns (the first, middle and last of today's rows and columns parameters) and ridged by the ridge rule (`ρ_r = t` added to each layer's offsets, the outer layer following the inner), so each layer reads as flat facets meeting at sharp ridges:

- Chest shell: rows `0.55 hy`, `0.1 hy`, `-0.35 hy`; columns `x = (-1 + j) 0.6 hx(y)`; offsets by the ridge rule with `base = g_s + t + k_shell_gap`, ridge column 1 and ridge row 1 (it echoes the breastplate's vertical and horizontal ridges); `standoff = t + k_shell_gap`; layers `k_chest_shell_layer`, `k_shell_layer_gap` apart.
- Shoulder shell: rows `0.9 B_y`, `-0.1 B_y`, `-1.1 B_y`, columns at `(-1 + j) 0.4 π`, offsets by the ridge rule with `base = g_s + t + k_shell_gap`, ridge column 1 (over the top), `standoff = t + k_shell_gap`, layer `t`.
- Shin shell: rows `x_i = L (0.2 + 0.3 i)`, columns `φ_j = -0.3 π + 0.3 π j`, each point at radius `(1 + e)(r(x_i) + t) + k_shell_gap` (it clears the ridge's apex) plus the ridge rule's rise with ridge column 1 (straight down the front, over the tube's ridge), `standoff = e (r(x_i) + t) + k_shell_gap` at the row's mid radius, layer `t`.
- Boot shell: today's `bootShell` with `α_i ∈ {0.35, 0.65, 0.95}` and `σ_j ∈ {-0.7, 0, 0.7}`, ridge column 1 (along the instep) by the ridge rule.
- Chin plates: today's two chin plates (already 3 by 3), cast onto the MERC helmet: `surfaceHit` on `helmetStyleOutsideMm(suit, factionStyle(Faction::k_merc).mesh.helmet, ·)` (render/helmet_style_mesh.hpp, added by `PLAN-faction-helmet-core` and extended by `PLAN-faction-helmet-merc`) in place of `helmetShellOutsideMm`; the top row's height `y_t` from the lowest point of the MERC visor slit and its marks (that plan's optics) minus `k_shell_gap`, in place of the lowest optic; layers as today; each plate ridged by the ridge rule along its middle column.

### Glow

Only the forearm and shin edged tubes glow, softly, in their own (bone-white) colour; every other MERC armour vertex is plain `k_primary`.

- `render/entity_vertex.hpp` gains `k_tone_self_glow_bit = 0x40u` (bit 6, above the mail axis bits 3-5) and `k_tone_self_glow_weight = 0.3f` (engineering: `0.3 * k_glow_peak_suit_seam = 0.18`, well below `k_bloom_threshold`, so the plates do not bloom; tuned in playtest). Its "every other bit is zero" clause names bit 6. `paletteToneOf` and `mailAxisOf` already ignore it (they mask bits 0-1 and read bits 2-5); their tests gain the case.
- `render/shaders/entity.frag`: a fragment whose `v_tone` has bit 6 set adds `hue(palette[tone]) * glow.x * k_tone_self_glow_weight * rim_weight * emissive_scale` to its emissive term, as the existing per-tone term does (the constant mirrored with a "keep in sync" line, like the mail constants); `.spv` regenerated with `tools/shaders/recompile.sh`. `entity_shader_uniforms.hpp`'s fragment `\detail` gains the clause. No uniform, no `EntityRenderer` or `SuitMeshDraw` change: the bit rides the mesh, so body, first-person and debris draws all show it with the draw's existing `emissive_glow` (`k_glow_peak_suit_seam`).
- `EdgedTubeShape` gains `bool self_glow = false`; with it every vertex's tone is `tone | k_tone_self_glow_bit`. `mercPartArmour` sets it on the forearm and shin tubes only (every class), never on the upper-arm and thigh tubes, the torso pieces, the shoulder plates or the heavy shells (the heavy's shin shell, though on the shin bone, is a separate `buildShellPlate` without the bit).

### Contracts kept per style

`buildSuitMeshes`' `\detail` gains a clause block for `k_faceted_plates`; every clause not about armour (bases, mail tones, mirror rule, vertex budget, unit normals, winding, determinism) holds for both styles unchanged. For `k_faceted_plates`:

- Armour empty exactly for: `k_jaw`, `k_neck`, `k_yoke`, `k_backpack`, every joint kind, `k_hand`; `k_head` without `chin_shell`; `k_foot` without `boot_shell`; `k_abdomen`, `k_pelvis`, `k_upper_arm`, `k_thigh` without their flags; `k_shoulder_joint` without `shoulder_plates`.
- No vertex `k_secondary` or `k_emissive`; every armour vertex `k_primary` (standoffs `k_undersuit`); `k_tone_self_glow_bit` set on exactly the forearm and shin edged tubes' vertices; no mail bit.
- Envelope: every armour vertex in the body frame lies within `mercArmourReachMm(suit, kind) + k_suit_mesh_envelope_tolerance_mm` of the part's primitive solid (forearm and shin: the capsule from `a - armorOvershoot(suit, kind) u` to `b`, as today; shoulder: the union `{D, U}`; pelvis: the core pelvis with the hip balls and thighs, at rest; head: `helmetEnvelope` as the helmet plan states it).
- Clearance at rest, the same functions as today's clauses: every `k_chest`, `k_abdomen`, `k_pelvis`, `k_thigh` armour vertex outside every firable column, at least `k_stow_gap - 1 mm` from every stow solid, outside every orb cavity; every `k_shoulder_joint`, `k_upper_arm`, `k_forearm` vertex the stow and orb clauses (columns measured, not promised, as today); `k_shin` and `k_foot` the thruster clearance of today's shin clause. Where a piece stated above violates one of these on a shipped suit, the coder shortens that piece from the violating end (an edged tube's `start` or `end` in steps of 5 mm; a torso piece's outer columns' `σ` in steps of 0.05) until it holds, and writes the value it shipped into the piece's line in the `\detail`. Nothing else is changed to make a clause hold.

### Public API sketch

```cpp
// src/unbound/render/faction_style.hpp (changed)
/// \brief The armour layer a suit mesh draws. `k_scale_plates`: DEEP's chevron cascades, hulls,
///   greaves and heavy shells (`armorLayout`). `k_faceted_plates`: MERC's flat faceted plates
///   (`mercArmour`, render/merc_armour_mesh.hpp).
enum class ArmourStyle : std::uint8_t { k_scale_plates, k_faceted_plates };
// factionStyle(k_merc).mesh.armour == k_faceted_plates; the CORE and DEEP rows unchanged.
```

```cpp
// src/unbound/render/merc_armour_mesh.hpp
namespace unbound::render3d {

/// \brief Which plates a MERC suit wears (see the plan table; heavier extends lighter).
struct MercArmour {
    bool forearms, shins, chest_plate;
    bool upper_arms, thighs, abdomen_plate, pelvis_plate, shoulder_plates;
    bool chest_shell, shoulder_shell, shin_shell, boot_shell, chin_shell;
    friend constexpr bool operator==(MercArmour const&, MercArmour const&) = default;
};

/// \brief `suit`'s MERC plate set: light forearms, shins, chest plate; medium adds upper arms,
///   thighs, abdomen and pelvis plates and shoulder plates; heavy adds the five shells. Every
///   flag of a lighter suit is set on every heavier suit (static_asserted). Pure.
/// \pre `suit` valid.
[[nodiscard]] constexpr MercArmour mercArmour(suit::SuitType suit);

/// \brief How far an edged tube's ridge apex stands out, as a share of the round radius.
inline constexpr float k_merc_edge_share = 0.25f;

/// \brief A MERC grid plate's offset (mm) at one grid point by the ridge rule: `base + rise (1 -
///   |sigma| / sigma_max) + (with_ridge_row ? rise (1 - |y - y_ridge| / half_span) : 0)`.
///   `sigma` is the point's across share (0 on the ridge column), `y - y_ridge` its distance from
///   the ridge row, `half_span` the distance from the ridge row to the plate's edge on that
///   point's side. The result is linear in `|sigma|` and in `|y - y_ridge|` on each side of the
///   ridges, so each facet between a ridge and an edge is flat in offset. Pure.
/// \pre `rise >= 0`; `sigma_max > 0` and `|sigma| <= sigma_max`; with `with_ridge_row`,
///   `half_span > 0` and `|y - y_ridge| <= half_span`.
[[nodiscard]] constexpr float mercRidgeOffset(float base, float rise, float sigma, float sigma_max,
                                              float y, float y_ridge, float half_span,
                                              bool with_ridge_row);

/// \brief A conic tube with one sharp outward ridge (see `buildEdgedTube`).
struct EdgedTubeShape {
    std::array<float, 3> start{};
    std::array<float, 3> end{};
    std::array<float, 3> edge{};  ///< unit, orthogonal to the segment: where the ridge points
    float radius = 0.0f;          ///< outer round radius at `start`
    float end_radius = 0.0f;      ///< outer round radius at `end`; 0: equal to `radius`
    float edge_share = k_merc_edge_share;
    float thickness = 0.0f;
    float arc = 1.0f;  ///< share of the circumference kept, (0, 1]; open side centred on -edge
    int segments = 24; ///< round-part segments over the full circle
    MeshTone tone = MeshTone::k_primary;
};

/// \brief The tube of `shape`: a closed solid between an outer and an inner profile.
/// \pre `start != end`; `edge` unit and orthogonal to the segment; `radius > thickness > 0`
///   (and `end_radius' > thickness`, `end_radius'` = `end_radius` or `radius` when 0);
///   `0 < edge_share`; `0 < arc <= 1`; `segments >= 8`. Returns an empty mesh when `start ==
///   end`, `thickness <= 0`, a radius `<= thickness`, `edge_share <= 0`, `arc` outside (0, 1] or
///   `segments < 8`; a non-unit or non-orthogonal `edge` is unspecified.
/// \detail With `u` the unit segment direction, `L` its length, `r(x)` the outer round radius
///   linear in the along-coordinate `x ∈ [0, L]`, `e = edge_share`, `θ_e = acos(1 / (1 + e))`
///   and angles measured about the segment from `edge`: the outer surface at `x` is the circle
///   of radius `r(x)` for `|θ| >= θ_e` and the two segments from the apex `(1 + e) r(x) edge`
///   to the circle's points at `±θ_e` (tangent there) for `|θ| < θ_e`; the inner surface the
///   same with `r(x) - thickness`. Kept angles `|θ| <= π arc`; with `arc < 1` two flat side faces
///   join outer and inner at `θ = ±π arc`. Two flat end faces at `x = 0` and `x = L`. Round
///   samples at `θ = θ_e + k (2π - 2θ_e) / segments'` (`segments'` the round segments within the
///   kept arc, at least one), smooth (shared vertices, unit radial normals); the tangent faces,
///   end faces and side faces hard (own vertices, flat normals). Consequences: every outer vertex
///   lies at distance `r(x)` from the axis (round part) or on a tangent face, the two apex lines
///   at exactly `(1 + e) r(x)` (1e-3 mm); every vertex within `(1 + e) r(x)` of the axis and at
///   along-coordinate in `[0, L]`; closed, counter-clockwise seen from outside, positive volume;
///   mirror-symmetric in the plane through the segment and `edge`; all vertices `tone`;
///   deterministic.
[[nodiscard]] EntityMeshData buildEdgedTube(EdgedTubeShape const& shape);

/// \brief How far (mm) `suit`'s MERC armour of a part of `kind` may reach outside the part's
///   primitive solid: forearm `t + e (r_e + t)`; shin `t + e (R_a + t)` plus, with `shin_shell`,
///   `k_shell_gap + k_shell_layer_gap + 2 t`; upper arm and thigh `g_s + t + e (r_a + g_s + t)`
///   when set, else 0; chest `g_s + 3 t` (the ridge crossing `2 t` up plus the plate) plus, with `chest_shell`, `k_shell_gap
///   + k_shell_layer_gap + 2 k_chest_shell_layer`; abdomen and pelvis `g_s + 3 t` when set;
///   shoulder joint `g_s + t` plus, with `shoulder_shell`, `k_shell_gap + k_shell_layer_gap + 2
///   t`; head and foot as today's `armorReach`-free rules (helmet envelope, drawn foot); 0 for
///   every other kind (`t = armorLayout(suit).plate_thickness`, `g_s = k_plate_seat_gap`, `e =
///   k_merc_edge_share`, `r_e`, `R_a`, `r_a` the part's core radius at its near joint). Pure.
/// \pre `suit` valid.
[[nodiscard]] float mercArmourReachMm(suit::SuitType suit, BodyPartKind kind);

}  // namespace unbound::render3d
```

```cpp
// src/unbound/render/entity_vertex.hpp (added)
/// \brief The tone bit that makes a vertex glow faintly in its own palette colour: the entity
///   shader adds `hue(palette[tone]) * emissive_glow * k_tone_self_glow_weight` to such a
///   fragment's emissive term. Independent of the palette index and the mail bits.
inline constexpr std::uint32_t k_tone_self_glow_bit = 0x40u;
/// \brief The share of a draw's emissive glow a self-glow vertex adds (mirrored in
///   shaders/entity.frag).
inline constexpr float k_tone_self_glow_weight = 0.3f;
```

```cpp
// src/unbound/render/merc_armour_mesh.hpp (EdgedTubeShape gains)
    bool self_glow = false;  ///< every vertex's tone is `tone | k_tone_self_glow_bit`
```

```cpp
// src/unbound/render/suit_mesh.hpp (buildSuitMeshes \detail gains the k_faceted_plates block
// of "Contracts kept per style" above, each MERC piece stated as in "The edged tube", "The
// torso plate", "Shoulder plates", "Heavy shells", with its vertex count left to the builders'
// own contracts.)
```

### Blast radius

Static count from the BUILD files (`python3 -I rdeps.py`, as `bazel query 'rdeps(//..., T)'`; the registry was unreachable in planning):

| Target | Dependents |
|---|---|
| `//src/unbound/render:merc_armour_mesh` (new) | 0 today; after: `suit_mesh` and its dependents |
| `//src/unbound/render:suit_mesh` | 24 |
| `//src/unbound/render:entity_vertex` | 47 (two added constants, API-stable) |
| `//src/unbound/render:faction_style` | the union of `suit_mesh`'s, `entity_effects`' and `debris`' dependents (at most 71) |

No header the whole tree includes is touched. Expected size: 3 new files (`merc_armour_mesh.hpp/.cpp`, `merc_armour_mesh_test.cc`), about 10 changed (`render/BUILD.bazel`, `scripts/dependency_rules.txt`, `faction_style.hpp`, `suit_mesh.hpp/.cpp`, `suit_mesh_test.cc`, `entity_vertex.hpp`, `entity_vertex_test.cc`, `shaders/entity.frag` and its `.spv`, `entity_shader_uniforms.hpp`), one module (render); about 120 coder turns (the casts and the clearance trimming are the cost).

## Acceptance criteria

- `factionStyle(k_merc).mesh.armour == k_faceted_plates`; CORE and DEEP rows unchanged; DEEP's meshes (`buildSuitMeshes(suit, SuitMeshStyle{})`) unchanged byte for byte (every existing armour test passes untouched).
- `mercArmour` holds the table above for each suit, and every heavier suit's set contains the lighter's.
- MERC armour, every suit: forearms and shins are edged tubes with the ridge outward on the forearm and forward on the shin; no chevron, strap, tasset, greave or hull; every plate is flat facets meeting at sharp outward ridges by the ridge rule; the chest plate is one continuous plate with a vertical and a horizontal ridge crossing below the pectoral line, no gap; the medium and heavy add edged upper arms and thighs, abdomen and pelvis plates and shoulder plates; the heavy adds the five coarse double shells.
- The side-arm strap, pin, melee rail and wrist laser of a MERC suit draw where they did before (their poses read no armour; the forearm tube's round part passes through the hull ridge line at the hull's outer radius).
- Every `k_faceted_plates` clause of `buildSuitMeshes` holds on every suit (envelope, clearance, mirror, tones, budget); any trimmed value is written in the `\detail`.
- `k_tone_self_glow_bit` is set on exactly the MERC forearm and shin tube vertices and on no other vertex of any faction's suit meshes; no MERC armour vertex is `k_emissive`; `k_tone_self_glow_weight * k_glow_peak_suit_seam < k_bloom_threshold`.
- In `faction_a_lineup.sh` (5 m front, side, back; 50 m front) the MERC row reads: few large, pure bone-white faceted plates, a faint self-glow on forearms and shins only, one hard ridge per forearm and shin plate, a chest with a vertical and a horizontal ridge, its four facets catching the light differently; light, medium and heavy told apart at 50 m by silhouette; no plate floating off or sunk into the undersuit; no undersuit showing through the chest plate.
- The merge gate passes (`bazel build //...`, `tools/run_tests.sh`, `unused_deps`, `dependency-graph --check`, `check_docs_refs`).

## Test contract

- `buildEdgedTube` (`merc_armour_mesh_test.cc`): classes: cylindrical (`end_radius` 0) and conic; `arc = 1` and `arc = 0.75`; `edge_share` small (0.1) and the shipped value. Relations: every vertex within `(1 + e) r(x)` of the axis and at along-coordinate in `[0, L]`; the outermost vertices at each end lie at `(1 + e) r(x)` along `edge` (1e-3); every outer round vertex at `r(x)` (1e-3); closed (every geometric edge two faces up to shared positions), positive volume, outward winding; mirror symmetry in the plane through the segment and `edge`; all vertices `tone`; `arc = 0.75` leaves no vertex within `0.25 π - 1e-3` of `-edge`'s angle; deterministic. Precondition violations: each listed one returns an empty mesh. Do not pin vertex counts or `segments`' exact sampling.
- `mercArmour`: each suit's row equals the table; heavier extends lighter.
- `mercRidgeOffset`: on the ridge column and row the offset is `base + 2 rise` (with a ridge row) or `base + rise` (keel only); at a corner (`|sigma| = sigma_max`, `|y - y_ridge| = half_span`) it is `base`; it is symmetric in `sigma` and in `y - y_ridge`; it decreases strictly with `|sigma|` and with `|y - y_ridge|` when `rise > 0`; it is affine on each quadrant (the midpoint of two points of one quadrant has the mean offset); `rise = 0` gives `base` everywhere.
- `mercArmourReachMm`: zero exactly for the kinds the docs say, for each suit; grows (non-strictly) from light to heavy per kind.
- `buildSuitMeshes(suit, {k_compound_optics, k_faceted_plates, <skin>})` (`suit_mesh_test.cc`, every suit): armour empty exactly as listed; the chest armour is one continuous `buildShellPlate` (5 rows by 5 columns: no gap), its outer-face vertex farthest along `+z` (part frame) lying within one grid step of `(0, y_r)` (the ridge crossing); tones as stated (no `k_emissive` vertex; the self-glow bit set on every `k_forearm` and `k_shin` edged-tube vertex and on no other armour vertex, the heavy's shin shell included); envelope with `mercArmourReachMm`; the torso and arm clearance clauses (reuse the helpers today's armour tests call); the forearm tube's outer round surface passes within 0.5 mm of `forearmRidgePoint(H, x)` for `x` in `[s_0, H.front_along]` (the mounts' seat); left parts mirror right parts; the medium's armour vertex set per part contains a piece wherever the light's has one (not the same vertices: the plates differ in thickness). Print, do not assert, the rest gaps between the torso pieces.
- `buildEdgedTube` with `self_glow`: every vertex's tone is the shape's `tone` with `k_tone_self_glow_bit` set; without it, no vertex has the bit.
- `entity_vertex`: `paletteToneOf` and `mailAxisOf` ignore `k_tone_self_glow_bit` (a mail tone with the bit added keeps its palette index and axis); the bit differs from the palette mask, the mail bit and the mail axis bits.
- Shader: no test (no draw sink, ISSUE 26-10-12-01); the glow is read in the art shots.
- Smoke: `faction_a_lineup.sh`, plus `faction_a_lineup.sh <out> --ego-team 0` passed through a first-person script (`deep_plates_d_first_person.sh <out> --ego-team 0`) for the forearm in view.
- Do not test: `k_merc_edge_share`, `k_tone_self_glow_weight`'s value, column shares, row heights, trimmed values.

## Playtest steps

- MERC armour (`suit_model = mesh`; free-for-all, so every agent is MERC; bots in all three suits; at 2, 10 and 50 m, front, side, back, in daylight and on a dark map). Correct: bone-white plates read as few, large, flat facets; each forearm and shin plate shows one sharp ridge line (forearm outward, shin forward); the chest shows a vertical and a horizontal ridge, read by the light breaking differently on its four facets; the chest, torso, shoulder, upper-arm, thigh and shell plates are pure bone white with no glow; forearm and shin plates have a faint self-glow that keeps them visible in shadow but never blooms; the light shows plates only on forearms, shins and chest; the heavy's double shells stand off visibly. Wrong: plates reading as DEEP's scales; ridge invisible from the side; any glow on the chest or other main plates; the forearm and shin glow washing out the shading or blooming; side-arm, melee rail or wrist laser floating off the forearm. Over-corrected: forearms and shins glowing like lamps; ridges so high the plates read as spikes; ridges like blades.
- First person (`self_view` med and high, as MERC): forearm plates look clean in view, no ridge clipping the gun or the side arm.

## Sequencing

1. `merc_armour_mesh.hpp/.cpp` with `MercArmour`, `mercArmour`, the constants, `EdgedTubeShape`, `buildEdgedTube`, `mercArmourReachMm`; BUILD target; `dependency_rules.txt` edges; `merc_armour_mesh_test.cc`. Green on its own.
2. `ArmourStyle::k_faceted_plates` in `faction_style.hpp` (MERC's row still `k_scale_plates`); `buildSuitMeshes` dispatch and `mercPartArmour` in `suit_mesh.cpp` (dep `:merc_armour_mesh`); the `\detail` block; the style tests in `suit_mesh_test.cc` calling `buildSuitMeshes` with the style directly. Clearance trimming happens here.
3. `k_tone_self_glow_bit` and `k_tone_self_glow_weight` in `entity_vertex.hpp` (+ test), the shader term in `entity.frag` (`.spv` regenerated), the `entity_shader_uniforms.hpp` clause; `EdgedTubeShape::self_glow` set on the forearm and shin tubes in `mercPartArmour`.
4. Flip MERC's row to `k_faceted_plates` (the renderer builds a second body-mesh set: one extra `buildSuitMeshes` per suit at start-up). Art shots.

Steps 1 and 3 touch disjoint files and may run in parallel; step 2 needs 1, step 4 needs 2 and 3.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (brief, decision, background docs, or a stated engineering choice).
- [x] No new dependency edge violates MAP.md; new render edges listed for `dependency_rules.txt`; no include cycle (`suit_mesh -> merc_armour_mesh`, never the reverse).
- [x] Blast radius filled in (static count); the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
