# PLAN-flag-faction-models: each faction's flag in its own style

Status: ready
Pair: normal (new mesh geometry in one render leaf; no sim, wire or threading change)
Backlog source: docs/backlog/improve-the-flags.md, "flags glow up":
> - flag shall be in the style of their fraction:
> - merc has the ball in the top center of the T and glowing-outline cylinders (canonical player color glow)
> - core has the organic texture and the T-split looks organic (model as two rounded pipe segments, leading to a very small gap to center), and has the three glowing stripes (in canonical player color) on the upper arms, 6 on the long pole
> - deep uses a solid metal rod as main, and its ringed antenae\bambus style for the T bars. The joint has a chevron armor plate covering front and back, also glowing inwards (canonical player color).

Developer decision (planning session): MERC's "glowing-outline cylinders" are **glowing edges built into the mesh**. The pole and bar are faceted hexagonal prisms with glowing edge lines and end outlines, like MERC's glowing hex seams. They are not a view-dependent silhouette outline. "Canonical player color" is the team's `player` colour role (`ResolvedColors::player`, `world/color_palette.hpp`), as every suit emissive.
Concept sources: `docs/background/merc.md`, `core.md`, `deep.md` (Suit style and Colours sections):
- MERC: "Flat, faceted plates with straight edges", "hexagonal cells with glowing seams";
- CORE: "Slick, almost wet ... Hardly a sharp edge", "Bioluminescent stripes ... in multiples of three; on an arm, every 120° around its circumference";
- DEEP: "Chest. A cascade of downward-pointing chevron plates", "Brackets and standoffs show", thrusters as "a ringed telescoping antenna" (`ThrusterStyle::k_antenna_stalk`).

No `guidance/` CSV row describes the flag's look.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The flag is the objective every player looks for. Today all three factions draw it as the same grey pole and bar with a coloured cloth. Each faction's flag becomes recognisable in that faction's material language, with the team's player-colour glow on its marks: MERC faceted and edge-lit, CORE grown and striped, DEEP a metal rod with ringed bars and a chevron plate. This is render-only; the sim, the hit volume and the wire are untouched.

## Scope

- In:
  1. New pure leaf `src/unbound/render/flag_mesh.{hpp,cpp}` (target `:flag_mesh`):
     - `buildFlagMesh(Faction)`: the pole, T-bar and faction marks as one rigid mesh in the flag's frame;
     - `flagSkinPattern(Faction)`;
     - `flagMarkGlow(Faction)`.
  2. The 3D backend uploads the three meshes once and draws every flag's pole and bar with one `addRigidMesh` of its team's faction mesh, replacing the two grey cylinders. This covers home, dropped, flying and carried flags, including the ego's own in first person.
  3. A scene script, `tools/scene_viewer/scenes/flag_d_faction_lineup.sh`.
- Out:
  - The cloth (patch box): unchanged in shape, colour (`effect`) and glow. So is the issue that the pole runs through it (`low-26-09-15-00-flag-model-art.md` stays open).
  - The flag stand, the 2D renderer, overview/minimap symbols, the HUD flag marker.
  - The hit volume: the drawn ball, plates and rings are not hittable (`flagHitVolume` stays the pole capsule plus the patch box).
  - A view-dependent outline pass.

## Current state

- `src/unbound/render/renderer3d_impl.cpp` (target `:backend_3d`), the flag loop at lines 1450-1496:
  - it takes `FlagPose` from `flagPoseAt(position)` (home, dropped, flying) or `heldFlagPose(...)` (carried);
  - it draws the pole with `addOrientedCylinder` (`k_flag_pole_radius_mm`, `k_flag_pole_height_mm`, `k_flag_stand_color`) and the T-bar with `addOrientedCylinder` about `pose.tbar_axis` (`k_flag_tbar_width_mm`), both grey;
  - it draws the patch with `addOrientedBox` in `paletteTeam(palette, team).effect` at `glowForAlpha(k_bright, 1)`.

  The loop carries `// ISSUE 26-09-15-00`.
- `FlagPose` (`animation/flag_pose.hpp`): `pole_bottom`, `pole_top`, `tbar_axis`, `patch_center`, `patch_normal`.
  - The pole is always vertical, length `k_flag_pole_height_mm`.
  - `tbar_axis` is a horizontal unit vector: `(1, 0, 0)` for `flagPoseAt`, the heading's right for a carried flag.
  - `patch_normal = cross(up, tbar_axis)`.
  - The patch centre is `k_flag_patch_mm / 2` below `pole_top`, on the pole axis.
- `unbound/game/flag.hpp`: `k_flag_pole_height_mm` 3000, `k_flag_pole_radius_mm` 40, `k_flag_tbar_width_mm` 1000, `k_flag_patch_mm` 1000, `k_flag_patch_half_thickness_mm` 20.
- `EntityRenderer::addRigidMesh(mesh_index, origin, right, up, forward, palette, emissive_glow, skin)` (`render3d/entity_renderer.hpp:362`):
  - a mesh point `(x, y, z)` lands on `origin + right x + up y + forward z`, and either handedness is fine;
  - `palette[tone]` colours each vertex, and `k_emissive` faces glow at `emissive_glow`;
  - `skin` draws on mail-toned vertices (`mailTone`, `render/entity_vertex.hpp`).

  Extra meshes are handed to the `EntityRenderer` constructor; `buildSuitMeshUpload()` (`renderer3d_impl.cpp:191`) builds that list and its index tables.
- Builders to reuse:
  - `buildLoft` / `buildFacetedLoft(rings, segments, tone)` (`render/loft_mesh.hpp`, target `:loft_mesh`): closed tubes through elliptical rings, smooth or hard-edged;
  - `buildFacetedSolid(faces)` (`render/plate_mesh.hpp`, `:plate_mesh`): convex flat faces with their own tones;
  - `appendMesh(into, mesh)` (`render/suit_mesh.hpp`, `:suit_mesh`).
- Colours:
  - `suitMeshPalette(armor, identity, effect)` (`render/entity_visual_tuning.hpp:99`) returns primary `armor`, secondary `effect`, undersuit (armour darkened) and emissive `identity`;
  - `paletteTeam(palette, team_id)` returns `ResolvedColors{team, player, effect}`;
  - `opaqueSdlColor(Color)` (`render/visuals.hpp:54`);
  - `factionOfTeam(team_id)` (`render/faction_style.hpp`) maps 1 to CORE, 2 to DEEP and every other id to MERC. A flag's team is never 0, so a MERC-style flag appears for teams 3 and 4 only.
- Glow levels (`render/glow_tuning.hpp`): `k_glow_peak_suit_seam` 0.6, `k_glow_peak_tentacle_stripe` 0.75, `k_glow_peak_telescope_ring` 0.75.
- `SkinPattern` (`render/mail_pattern.hpp`): `k_none`, `k_rough_skin` (CORE's pebbled skin), ...
- Scene viewer:
  - `--agent "...,team=N,flag=N"` makes an agent carry a fresh flag of team N (`scene_script.hpp`, `SceneAgentSpec::flag_team`, 0..4);
  - `--flags` seeds a team-2 home flag at the ego's position + (4000, -2500, 0) mm (`scene_runner.cpp:202`) and makes the ego carry a team-2 flag;
  - `faction_a_lineup.sh` is the template for a row of agents.

## Design

One module (`src/unbound/render`), one new leaf target, one changed backend file, one new scene script. No new package edge: `:flag_mesh` depends on:
- `:entity_vertex`, `:loft_mesh`, `:plate_mesh`, `:suit_mesh` (for `appendMesh`);
- `:faction_style`, `:mail_pattern`, `:glow_tuning`;
- `//unbound/game:flag` (the existing flag constants).

`:backend_3d` adds `:flag_mesh`.

### The flag frame

Every mesh is in mm, in the flag's own frame:
- x along the T-bar;
- y up the pole, the pole base at `y = 0`;
- z along the patch normal.

With `H = k_flag_pole_height_mm`, `r = k_flag_pole_radius_mm` and `W = k_flag_tbar_width_mm`, the bar's centre line is the segment `y = H`, `z = 0`, `x` in `[-W/2, W/2]`. The patch (not part of the mesh) occupies `|x| <= 500`, `2000 <= y <= 3000`, `|z| <= 20`.

The draw is:

```cpp
addRigidMesh(flag_mesh[faction], pose.pole_bottom, /*right=*/pose.tbar_axis,
             /*up=*/unit(pose.pole_top - pose.pole_bottom), /*forward=*/pose.patch_normal,
             suitMeshPalette(opaqueSdlColor(team.team), opaqueSdlColor(team.player),
                             opaqueSdlColor(team.effect)),
             flagMarkGlow(faction), flagSkinPattern(faction))
```

Here `team = paletteTeam(palette, flag.spawn.team_id)` and `faction = factionOfTeam(flag.spawn.team_id)`. The body takes the team colour (primary), the marks the player colour (emissive).

### MERC (faceted, edge-lit)

- Pole: a hexagonal prism, circumradius `r`, from `y = 0` to `y = H`. Its corners sit at angles `30° + k·60°` around +y, measured from +x toward +z, so one edge faces +z (front) and one -z. Hard-edged (`buildFacetedLoft`, 6 segments), tone `k_primary`.
- Bar: the same prism about the x axis, from `x = -W/2` to `x = W/2`. Its corners are at `30° + k·60°` measured from +y toward +z.
- Edges: every lengthwise prism edge carries a thin emissive strip: a square section of side `k_merc_flag_edge_mm` (6 mm), centred on the edge line, the full prism length, `buildFacetedLoft` with 4 segments, tone `k_emissive`. The same strips run along the six cap edges of the pole's foot (`y = 0`) and of both bar tips (`x = ±W/2`).
- Ball: centred on `(0, H, 0)`, radius `k_merc_flag_ball_radius_mm` (90 mm), hard-edged, tone `k_primary`. It is a `buildFacetedLoft` along +y through `k_merc_flag_ball_rings` = 8 latitude rings at latitudes `-78.75° + k·22.5°`, 8 segments each; its end fans close the poles. It hides the pole's top and the joint.

### CORE (grown, striped)

The T splits like two tentacles leaving the pole side by side with a small gap between them.

- Constants:
  - `R = k_core_flag_bend_radius_mm` = 60;
  - `a = k_core_flag_arm_radius_mm` = `r / 2` (20 mm);
  - `g = k_core_flag_split_gap_mm` = 4;
  - `c = a + g / 2` (22 mm), the arm centre lines' offset from the pole axis at the split. The two arms together (`2c + 2a` = 84 mm) are as wide as the pole's top.
- Pole: a round tube (`buildLoft`, `k_flag_mesh_segments` = 16), radius `r`, from `y = 0` to `y = H - R`, closed by its end fans. It stops short of the T.
- Arms: two tubes of radius `a`, one per side `s = ±1`. Each centre line runs:
  - straight up from `(s·c, H - R - 40, 0)` (inside the pole's top, so the root is hidden) to `(s·c, H - R, 0)`;
  - then along a quarter circle to `(s·(c + R), H, 0)` (tangent `s`·x), centre of curvature `(s·(c + R), H - R, 0)`, sampled in `k_core_flag_bend_steps` = 8 steps;
  - then straight to `(s·W/2, H, 0)`.

  An arm's inner side starts at `|x| = c - a = g / 2` and only moves outward, so the gap between the arms is `g` where they leave the pole and widens as they bend: the draft's "very small gap to center". No geometry lies within `|x| < g / 2` above the pole's top `y = H - R`.
- Skin: every pole and arm vertex has tone `mailTone(MeshTone::k_primary, MeshAxis::k_pos_y)`, so `SkinPattern::k_rough_skin` draws CORE's pebbled skin on it.
- Stripes: thin emissive tubes of radius `k_core_flag_stripe_radius_mm` (4 mm), centred on their tube's surface (at the tube radius from its centre line, half embedded), `buildLoft` with 6 segments, tone `k_emissive`.
  - Pole: 6 stripes (`k_core_flag_pole_stripes`) at angles `30° + k·60°` around +y (from +x toward +z), from `y = 50` to `y = H - R`.
  - Each arm: 3 stripes (`k_core_flag_arm_stripes`) at 120° spacing along the arm's straight part, from `|x| = c + R` to `|x| = W/2 - 20`. Their angles are 90°, 210° and 330° around the arm's axis, measured from +z toward +y, so one runs along the top.

### DEEP (metal rod, ringed bars, chevron plates)

- Pole: a round rod (`buildLoft`, 16 segments), radius `r`, from `y = 0` to `y = H`, tone `k_primary`.
- Bar arms, each side `s = ±1`, telescoping like the DEEP antenna:
  - sleeve 1 from `x = 0` to `s·W/4`, radius `k_deep_flag_sleeve_radius_mm[0]` = 36;
  - sleeve 2 from `s·W/4` to `s·W/2`, radius `k_deep_flag_sleeve_radius_mm[1]` = 28;

  both tone `k_primary`.
- Rings: tone `k_emissive`, radius 4 mm proud of their sleeve (`k_deep_flag_ring_proud_mm`), `k_deep_flag_ring_length_mm` = 20 long. One is centred on each junction `x = s·W/4` (radius over the wider sleeve), one ends at each tip `x = s·W/2`.
- Chevron plates, one in front (`z > 0`) and one behind (`z < 0`), mirror images through `z = 0`. Each is a downward-pointing V of two straight wings in the x-y plane:
  - the top edge runs from `(-130, H + 60)` down to `(0, H - 70)` and up to `(130, H + 60)`;
  - the bottom edge runs 70 mm below it (`k_deep_flag_chevron_band_mm`).

  Each wing is a convex quad prism (`buildFacetedSolid`). Its inner face lies at `|z| = r + k_deep_flag_chevron_standoff_mm` (20), its outer face 12 mm further out (`k_deep_flag_chevron_thickness_mm`). The inner face (toward the pole) has tone `k_emissive`, so the plate glows inward; the outer and edge faces have `k_primary`.

  One standoff block (tone `k_primary`) per plate holds it: `|x| <= 15`, `H - 40 <= y <= H`, `|z|` from `r - 5` to the plate's inner face.

### Numbers

Every flag dimension comes from `unbound/game/flag.hpp`. The new constants live in `flag_mesh.hpp`, all engineering:
- `k_flag_mesh_segments` 16;
- `k_merc_flag_edge_mm` 6, `k_merc_flag_ball_radius_mm` 90, `k_merc_flag_ball_rings` 8;
- `k_core_flag_bend_radius_mm` 60, `k_core_flag_arm_radius_mm` = `k_flag_pole_radius_mm / 2`, `k_core_flag_split_gap_mm` 4, `k_core_flag_bend_steps` 8, `k_core_flag_stripe_radius_mm` 4, `k_core_flag_pole_stripes` 6, `k_core_flag_arm_stripes` 3;
- `k_deep_flag_sleeve_radius_mm` {36, 28}, `k_deep_flag_ring_proud_mm` 4, `k_deep_flag_ring_length_mm` 20;
- `k_deep_flag_chevron_half_span_mm` 130, `k_deep_flag_chevron_band_mm` 70, `k_deep_flag_chevron_standoff_mm` 20, `k_deep_flag_chevron_thickness_mm` 12.

The stripe and ring counts come from the draft (CORE 3 per arm, 6 on the pole) and CORE canon (multiples of three). The glow levels are the suit counterparts' existing constants.

### Public API sketch

`src/unbound/render/flag_mesh.hpp` (namespace `unbound::render3d`):

```cpp
/// \brief The pole, the T-bar and the faction marks of a flag drawn as `faction`, as one rigid mesh
///   in the flag frame: mm, x along the T-bar, y up the pole from the pole base (y = 0), z along
///   the patch normal; the bar's centre line is y = k_flag_pole_height_mm, z = 0, |x| <=
///   k_flag_tbar_width_mm / 2. The cloth is not part of it. Every vertex lies within |x| <=
///   k_flag_tbar_width_mm / 2 + 10, -10 <= y <= k_flag_pole_height_mm + 100, |z| <= 100. The pole
///   reaches its base (some vertex with y <= 1 within k_flag_pole_radius_mm + 10 of the y axis) and
///   the bar both tips (some vertex with x >= W/2 - 1 and some with x <= -(W/2 - 1), each within
///   2 k_flag_pole_radius_mm of the bar's centre line). Every faction has emissive
///   (`MeshTone::k_emissive`) vertices.
/// \detail By faction:
///   - `k_merc`: hard-edged throughout (every triangle's three vertices carry that triangle's flat
///     normal). Tones `k_primary` and `k_emissive` only, no mail bit. The pole and bar are
///     hexagonal prisms of circumradius k_flag_pole_radius_mm; at mid-pole (y in [H/4, 3H/4]) the
///     emissive vertices lie within k_merc_flag_edge_mm of the six edge lines at angles 30° + k·60°
///     around +y (from +x toward +z). A ball of radius k_merc_flag_ball_radius_mm is centred on
///     (0, H, 0): some vertex lies at y >= H + 0.9 k_merc_flag_ball_radius_mm.
///   - `k_core`: every non-emissive vertex has tone `mailTone(k_primary, MeshAxis::k_pos_y)`.
///     The pole ends at y = H - k_core_flag_bend_radius_mm; two arms of radius
///     k_core_flag_arm_radius_mm leave its top side by side and bend out into the bar, with a gap
///     between them: no vertex with |x| < k_core_flag_split_gap_mm / 2 lies above y = H -
///     k_core_flag_bend_radius_mm + 1. At mid-pole the emissive vertices fall into exactly 6 angular groups around +y
///     centred on 30° + k·60° (each within 10°); on each arm's straight part (|x| in [W/4 - 50,
///     W/4 + 50]) into exactly 3 groups around the arm's axis centred on 90°, 210° and 330° from +z
///     toward +y.
///   - `k_deep`: tones `k_primary` and `k_emissive` only, no mail bit. The pole is a round rod of
///     radius k_flag_pole_radius_mm to y = H. Emissive rings sit on each bar arm at |x| = W/4 and at
///     its tip. A chevron plate covers the joint in front and behind: vertices exist with z >=
///     k_flag_pole_radius_mm + k_deep_flag_chevron_standoff_mm and with z <= -(that), all of them
///     within |x| <= k_deep_flag_chevron_half_span_mm and H - 150 <= y <= H + 70; every emissive
///     vertex with |z| > k_flag_pole_radius_mm + k_deep_flag_chevron_standoff_mm / 2 has a normal
///     whose z points toward the pole (sign(normal.z) == -sign(z)): the plates glow inward.
///   Deterministic: the same faction gives the same mesh. Pure.
/// \pre `faction` is one of the three enumerators.
[[nodiscard]] EntityMeshData buildFlagMesh(render::Faction faction);

/// \brief The skin pattern a flag of `faction` is drawn with: `SkinPattern::k_rough_skin` for
///   `k_core`, `SkinPattern::k_none` for `k_merc` and `k_deep`. Pure.
/// \pre `faction` is one of the three enumerators.
[[nodiscard]] constexpr SkinPattern flagSkinPattern(render::Faction faction);

/// \brief The emissive glow a flag of `faction` is drawn with, its suit counterpart's:
///   `k_glow_peak_suit_seam` for `k_merc` (the hex seams), `k_glow_peak_tentacle_stripe` for
///   `k_core` (the tentacle stripes), `k_glow_peak_telescope_ring` for `k_deep` (the antenna
///   rings). Pure.
/// \pre `faction` is one of the three enumerators.
[[nodiscard]] constexpr float flagMarkGlow(render::Faction faction);
```

Plus the constants of "Numbers", each with a one-line `\brief`.

In `renderer3d_impl.cpp`:
- `SuitMeshUpload` gains `std::array<std::size_t, render::k_faction_count> flag_mesh`, filled after the suit meshes in `Faction` order;
- `Renderer3d` keeps it as `m_flag_meshes`;
- the flag loop draws `addRigidMesh` as in "The flag frame" in place of the two cylinders, and its comment says so.

The patch draw stays exactly as it is.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/render/flag_mesh.hpp` (new) | `//src/unbound/render:flag_mesh` | 0 before this plan, then `:backend_3d` and its test |
| `src/unbound/render/renderer3d_impl.cpp` | `//src/unbound/render:backend_3d` | 9 |

No shared header changes. Expected size: 5 files (`flag_mesh.hpp/.cpp`, `render/BUILD.bazel`, `renderer3d_impl.cpp`, the scene script), one module, about 60 coder turns (mostly geometry).

### Derived data

None: no kernel hash, snapshot, map, layout, hold table or relation test reads the drawn flag. The first-person view cover (`animation/view_cover.hpp`) does not count the flag. `MAP.md`'s render listing gains `flag_mesh` (orchestrator).

## Acceptance criteria

1. `flag_mesh.hpp` declares `buildFlagMesh`, `flagSkinPattern`, `flagMarkGlow` and the constants with the Doxygen above; `:flag_mesh` builds with no unused dependency.
2. In `renderer3d_impl.cpp`'s flag loop, the pole and T-bar `addOrientedCylinder` calls are gone. Each flag (home, dropped, flying, carried) is drawn with one `addRigidMesh` of `m_flag_meshes[factionIndex(factionOfTeam(team))]` on the frame `(pole_bottom; tbar_axis, pole axis, patch_normal)`, with `suitMeshPalette(team, player, effect)`, `flagMarkGlow` and `flagSkinPattern`. The patch draw is unchanged.
3. `flag_d_faction_lineup.sh` exists, is executable, follows the shape of `faction_a_lineup.sh`, and produces 7 PNGs.
4. `tools/run_tests.sh` and the merge-gate scripts pass.

## Test contract

- `buildFlagMesh`, for each of the three factions:
  - the mesh is non-empty, index count a multiple of 3, every index below the vertex count;
  - every vertex is inside the stated bounds; the pole reaches its base and the bar both tips;
  - emissive vertices exist;
  - two calls give equal meshes.
- `k_merc`: every triangle flat-shaded; no mail bit; emissive vertices at mid-pole near the six edge lines at `30° + k·60°`; the ball's top reaches `H + 0.9 R_ball`.
- `k_core`: every non-emissive vertex mail-toned primary along +y; the split gap (no vertex with `|x| < k_core_flag_split_gap_mm / 2` above `y = H - k_core_flag_bend_radius_mm + 1`); 6 emissive angular groups at mid-pole; 3 per arm on the straight part at the stated angles.
- `k_deep`: no mail bit; plate vertices in front and behind within the stated box; inward-facing emissive normals on the plates; emissive vertices near `|x| = W/4` and near the tips on the bar.
- `flagSkinPattern`, `flagMarkGlow`: the per-faction mapping to the named constants.
- Must not be tested: the engineering dimensions as literals beyond the stated bounds, segment and ring counts, the draw call itself (no headless `EntityRenderer`; ISSUE 26-09-03-00).
- Smoke: the scene script below, judged by the art critic.

## Playtest steps

P-REN-63 (next free in REN):
- Setup: `./play --host`, 1280x720, `/force mode ctf`, `/force map dangerous_crossing_t2`.
- Steps:
  1. Walk to each home flag and look at it from 5 m and from 50 m. Correct: CORE's flag is a dark slate grown tube with a rough skin and cyan stripes, six on the pole and three on each arm. Its two thinner arms leave the pole's top side by side, with a small gap between them, and bend out into the bar. DEEP's is a grey rod with ringed, narrowing bar arms glowing orange at the rings, and a downward chevron plate front and back whose inside glows orange. Both cloths are as before.
  2. Grab the enemy flag. Look at it in first person while carrying, then in third person (the free camera key).
- Wrong: grey cylinders as before; a mark in the wrong colour; the bar not level with the cloth's top; the plates or ball floating off the flag; the flag turned 90 degrees against its cloth.
- MERC flags (teams 3 and 4) appear only in the scene script.

## Sequencing

1. `render/BUILD.bazel` `:flag_mesh` and `flag_mesh.hpp/.cpp`: constants, `flagSkinPattern`, `flagMarkGlow`, `buildFlagMesh` for all three factions. Builds alone, nothing draws it yet. Commit.
2. `renderer3d_impl.cpp`: upload the three meshes, store `m_flag_meshes`, replace the two cylinders by the rigid draw; `:backend_3d` depends on `:flag_mesh`. Commit.
3. `tools/scene_viewer/scenes/flag_d_faction_lineup.sh` (below). Shoot it, count 7 PNGs, keep them for the art critic. Commit.

The scene script, verbatim:

```bash
#!/usr/bin/env bash
# Each faction's flag: three medium suits on the flat map, all facing +x, each carrying a flag of its
# own team -- MERC style (team 3) at y = 2.5 m, CORE (team 1) at y = 0, DEEP (team 2) at y = -2.5 m;
# the ego stands 60 m away, out of shot. Shots: front and back at 6 m and front at 30 m of the CORE
# suit, front at 5 m of each suit, then a free close-up of a DEEP home flag's T-joint from 1.8 m.
# Output: <out>/<shot>/.
# Correct: MERC's pole and bar are white hexagonal prisms with glowing edge lines and a white ball at
# the T; CORE's is a rough dark tube with six glowing stripes on the pole and three on each arm,
# its two thinner arms leaving the pole's top side by side with a small gap and bending out into the
# bar; DEEP's is a grey rod with
# ringed, narrowing bar arms and a downward chevron plate in front of and behind the joint, glowing
# on its inner side. Every cloth hangs from its bar as before. Wrong: grey cylinders; a mark in
# another team's colour; a model turned against its cloth; plates, ball or rings detached from the
# flag. Extra arguments after the output directory go to the scene viewer. Run
# `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/flag_d_faction_lineup}"
shift || true
V=bazel-bin/tools/scene_viewer/scene_viewer

merc=1
core=2
deep=3

lineup() {
    local name="$1" view="$2" distance="$3" orbit_agent="$4"
    shift 4
    "$V" \
        --out "$out/$name" \
        --map flat \
        --spawn-xy 0,-60000 \
        --suit medium \
        --ego-team 1 \
        --agent "suit=medium,team=3,flag=3,x=0,y=2500" \
        --agent "suit=medium,team=1,flag=1,x=0,y=0" \
        --agent "suit=medium,team=2,flag=2,x=0,y=-2500" \
        --camera "$view" \
        --camera-agent "$orbit_agent" \
        --distance "$distance" \
        --size 1280x720 \
        --suit-model mesh \
        --at 100 \
        "$@"
}

lineup front_6000 front 6000 "$core" "$@"
lineup back_6000 back 6000 "$core" "$@"
lineup front_30000 front 30000 "$core" "$@"
lineup merc_5000 front 5000 "$merc" "$@"
lineup core_5000 front 5000 "$core" "$@"
lineup deep_5000 front 5000 "$deep" "$@"

"$V" \
    --out "$out/deep_joint_closeup" \
    --map flat \
    --spawn-xy 0,0 \
    --suit medium \
    --flags \
    --camera free \
    --camera-frame world \
    --camera-at 4000,-4300,3100 \
    --look-at 4000,-2500,2950 \
    --size 1280x720 \
    --suit-model mesh \
    --at 100 \
    "$@"
```

The close-up looks at the `--flags` home flag (team 2), whose stand is at the ego's spawn + (4000, -2500) on the flat floor. Its cloth faces ±y (`flagPoseAt`'s `tbar_axis` is +x), so the camera 1.8 m out along -y faces the back chevron plate. All shot times are 100 ms (a 10 ms multiple).

This plan shares no file with `PLAN-flag-physics-1-plant-normal.md` or `-2-push-shares.md` and can run beside them. It touches `renderer3d_impl.cpp` like `PLAN-laser-hit-dot.md` and `PLAN-grapple-aim-flight.md`, in a different block (the flag loop), so it should not run at the same time as those, to keep merges trivial.

## Out of scope / follow-ups

- The cloth: banner shape, the pole through its middle, wall clipping (`low-26-09-15-00-flag-model-art.md`).
- A view-dependent glow outline for MERC (not chosen).
- Hit volume following the new silhouettes (sim; not asked).
- The flag stand's faction look.

## Open questions

None.
