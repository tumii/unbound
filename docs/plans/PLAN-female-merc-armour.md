# PLAN-female-merc-armour: MERC's faceted plates over the female body

Status: ready
Pair: art-ultra (the result is judged by how the female MERC chest reads; one module, no sim, wire or threading change)
Backlog source: none; the developer's request of 26-12-17, quoted in `docs/plans/PLAN-RUNWAY-female.md` (FB-5).
Concept sources: none (`guidance/` has no row on gender or armour shape).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.
Base: branch `feature/female` at `d51ba3426` or later (FB-1 … FB-3e merged).

## Goal

A female agent of the MERC faction (team 0) in `suit_model = mesh` wears faceted plates built for her body.
Her chest plate is a faceted "gem" that follows both breasts, with a valley between them, so the breasts read as clearly as on the undersuit, in MERC's angular style, on all three suits (the heavy's chest shell included).
All her other MERC plates sit on her female body: slimmer limbs, the narrower shoulder, and the female seat under the pelvis plate.
DEEP and CORE are unchanged here (FB-6 and FB-7).

## Scope

- In:
  - The public overload `buildSuitMeshes(suit, gender, style, quality, pack)` (`render/suit_mesh.hpp`). `Gender::k_male` equals today's call. `pack = SuitPackBuild::k_skipped` leaves the gender-independent, costly backpack part empty.
  - The female `k_faceted_plates` build: every part on the female core and drawn bodies; the female chest gem with its heavy shell; the pelvis plate cast onto the female seat.
  - For the other two styles, the female overload returns the male armour and shell with the female anatomy bases (what the renderer draws today).
  - `buildSuitMeshUpload` (`render/renderer3d_impl.cpp`): the female MERC table takes base, armour and shell from the overload.
  - The scene script `tools/scene_viewer/scenes/female_b_merc_armour.sh`.
  - The `render:suit_mesh -> render:female_form` edge in `scripts/dependency_rules.txt`.
- Out:
  - DEEP scale plates and the heavy's DEEP chest shell (FB-6); CORE grown muscle and its heavy domes (FB-7).
  - The forearm tube: it stays on `forearmHull(suit, k_right)`, which is gender-independent (the weapon mounts sit on it), so it is the male tube.
  - Hands, arm meshes, optics, thruster orbs and clearance meshes: they are the male ones (unchanged since FB-3c).
  - The support arm crossing the breasts (issue 26-12-17-10, runway FB-8).

## Current state

- `src/unbound/render/suit_mesh.hpp` (`//src/unbound/render:suit_mesh`, 47 dependents):
  - `buildSuitMeshes(suit, style, quality)` at line 944, and its contract above it. The faceted clause is at lines ~844–934 and covers the torso plates, the chest shell, the envelope and clearance.
  - The chest clause: 5 rows × 5 columns, `σ = (-0.9, -0.45, 0, 0.45, 0.9)`, ridge row `y_r = 0.1 hy`, four flat facets, highest where the ridges cross.
  - `anatomyBaseMeshes(suit, gender, style)` at lines 948–965.
- `src/unbound/render/suit_mesh.cpp`:
  - `struct CastFrame {parts, joint, seat_of, hip_join}` (line 420).
  - `seat(frame, origin, direction, offset)` (line 437). With `seat_of`, it casts onto `min(parts, seatFormOutsideMm)`, or `0.5 seatJoinOutsideMm` with `hip_join`.
  - `seatedPlate` (line 465), `frontSeat` (line 517), `struct PartContext` (line 1028), `fitFacets` (line 1928), `plateSkirt` (line 1985), `gridRim` (line 2009), `mercTorsoPiece` (line 2024), `mercChestArmour` (line 2048), `mercPartArmour` (line 2226; the pelvis `fitFacets` call casts with `seat_of = suit`).
  - `anatomyBaseMeshes` (line 2784), `buildSuitMeshes` (lines 2851–2990). It builds on `suitCoreBody(suit)` and `suitBody(suit)` and reads its bases from `anatomyBaseMeshes(suit, Gender::k_male, style)`.
  - The target already depends on `//unbound/common:gender` and `//unbound/modelling:female_body`, but not on `:female_form`.
- `src/unbound/render/female_form.hpp` (`:female_form`, 62 dependents, unchanged here):
  - `bustForm(suit)` (an `EggForm`; centre `(0.42 chest.top_half_right, F - 0.2 S, U)`, radii `(0.8 S, 0.75 S, 0.85 S)`), `bustBlendMm(suit)`, `eggFormOutsideMm`.
  - `femaleSeatOutsideMm`, `femaleSeatJoinOutsideMm`, `k_female_seat_blend_mm` 40.
- `unbound/modelling/suit/female_body.hpp`: `genderCoreBody(suit, gender)` and `genderBody(suit, gender)`. The same skeleton as the male. The female proportions scale the limb radii, the shoulder ball, the yoke and the chest/abdomen/pelvis half widths.
- `src/unbound/render/renderer3d_impl.cpp` `buildSuitMeshUpload` (lines 236–371) works in two passes:
  - The male pass builds per suit and per distinct style.
  - The female pass copies the male tables. For non-grown styles it replaces only `base_mesh[s][i]` with `anatomyBaseMeshes(suit, k_female, style)`. Armour, shell and optics stay male.
  - So today a female MERC suit draws the male chest plate, and the breasts poke through it. Seen in the renders of the feature branch's scene viewer.
- `scripts/dependency_rules.txt` lists `render:suit_mesh -> render:seat_form` (line 1196) and `render:anatomy_mesh -> render:female_form` (line 1194), but no `render:suit_mesh -> render:female_form`.
- `tools/scene_viewer/scenes/female_a_bodies.sh` shows the female undersuit on MERC with `--mesh-armor off`. `tools/scene_viewer/scene_script_test.cc` `SceneGenderTest.TheFemaleBodiesScriptLineParses` (line 3439) parses one of its lines.

## Design

The female build is the male faceted build run on the female bodies. One new chest builder replaces the plane clause on the chest. All decisions below come from probes `female-merc-1` (planar cups, rejected: a pointed prow from the side) and `female-merc-2` (the gem, taken) at BASE `d51ba3426`.

**Gender plumbing (`suit_mesh.cpp`).**
- `CastFrame` gains `Gender gender = Gender::k_male;` and `std::optional<suit::SuitType> bust_of = std::nullopt;`.
- `seat()` casts onto one function when `seat_of` or `bust_of` is set:
  - the body parts' `min`;
  - then, with `bust_of`, `smin(·, eggFormOutsideMm(bustForm(*bust_of), ·), bustBlendMm(*bust_of))`;
  - then, with `seat_of`, `min(·, seat)`. The seat is today's for a male frame. For a female frame it is `femaleSeatOutsideMm`, or `0.5 femaleSeatJoinOutsideMm` with `hip_join`.
  - A male frame without `bust_of` casts exactly as today.
- `PartContext` gains `Gender gender = Gender::k_male;`. `mercPartArmour` passes `context.gender` into the pelvis `fitFacets` frame, and dispatches the female chest (below).

**The overload `buildSuitMeshes(suit, gender, style, quality, pack)`.**
- Male: today's body of `buildSuitMeshes`. The 3-argument function becomes `return buildSuitMeshes(suit, Gender::k_male, style, quality);`.
- `pack`:
  - `SuitPackBuild::k_built`, the default, runs the backpack loop as today.
  - `k_skipped` skips that loop, so every `k_backpack` part's base, armour and shell stay empty; every other part is the same.
  - The loop reads only the suit, the style, the quality and the layout (`buildPackRidgeMesh`, `buildDrawnSpineRidgeMesh`, `spineChevrons`, `armSockets`), never the body, so its result is the same for both genders.
  - It is nearly the whole cost of a build (probe `female-merc-5`, `-c opt`): MERC light 3872 of 4076 ms. The part loop takes 7 ms.
- Female with `style.armour != k_faceted_plates`: the male result, with `base` of every anatomy part replaced by `anatomyBaseMeshes(suit, k_female, style)[i]`.
  - For the grown style that is the male skin again, so the result equals the male one.
  - FB-6 and FB-7 replace this branch for their styles.
- Female faceted:
  - The male build with `genderCoreBody(suit, k_female)` for `suitCoreBody(suit)`, and `genderBody(suit, k_female)` for `suitBody(suit)`, in the part loop and in the first loop that picks `upper_arm`, `hip_parts`, `abdomen` and `thigh_radius`.
  - `anatomyBaseMeshes(suit, k_female, style)` for the bases.
  - `context.gender = k_female`.
  - `forearmHull` and every thruster, pack and stow input stay as they are; they are gender-independent.

**The female chest gem (`mercFemaleChestArmour`, new, internal).**
Everything is in the chest's bone frame `(x, y, z) = (right, up, forward)` minus the chest bone's rest joint.
- Box and bust:
  - `c` is the chest box centre (`localPoint(part.a, joint)`); `hx(y)` is the box half width at height `y` relative to `c`; `hy` is the box half height; `ρ` its rounding.
  - `B = bustForm(suit)`: `x_b = B.center[0] - joint.right - c.x` and `y_r = B.center[2] - joint.up - c.y` (the right breast's centre).
- Rows, top to bottom, heights relative to `c`:
  - `top = hy - ρ / 4`, `bottom = -hy + ρ`, `y_u = min(y_r + 0.75 B.radii[2], (top + y_r) / 2)`;
  - the rows: `{top, (top + y_u) / 2, y_u, y_r, (y_r + bottom) / 2, bottom}` (6 rows).
- Columns per row, `e = k_merc_torso_span hx(y)` (0.9) and `o = (x_b + e) / 2`: `{-e, -o, -x_b, 0, x_b, o, e}` (7 columns).
- Depth:
  - `d(x, y)` is the `z` of the front cast `frontSeat(frame, box, x, y, 0)`. Its frame is `{parts = {chest}, joint, bust_of = suit}`, so it casts onto the chest smoothly joined with both breasts. On a miss it is `c.z`.
  - Grid point `(c.x + x, c.y + y, d(x, y) + L)`, normal `+z`.
- One shared lift `L`: the smallest value `>= g_s` (`k_plate_seat_gap`) with which, in every grid cell and for both of its triangulations, every barycentric sample `u, v ∈ {0, 1/6, …, 1}` of each triangle lies at least `g_s` in front of `d` at the sample's `(x, y)`.
  - So the plate's flat triangles never cut into the breasts or the chest, whichever diagonal `buildShellPlate` takes.
- Plate: `seatedPlate(points, 6, 7, t, k_primary, nullopt)`, then `plateSkirt(gridRim(points, 6, 7), +z, c)`. That is the same wedge as the male plate.
- Heavy shell (`M.chest_shell`):
  - one `buildShellPlate` slab, `2 k_chest_shell_layer` thick, normals `+z`, standoff `t + k_shell_gap`;
  - its inner points are grid rows 2…4 and columns 1…5 (3 × 5), each lifted a further `2 t + k_shell_gap` along `+z`;
  - otherwise the male chest shell's `ShellPlateShape` fields.
- Named constants in the `.cpp`: `k_merc_female_chest_rows = 6`, `k_merc_female_chest_cols = 7`, `k_merc_female_bust_upper_share = 0.75`, `k_merc_female_lift_samples = 6`.

Measured with this rule (`probes/female-merc-2/output.txt`, BASE `d51ba3426`, light / medium / heavy):

| | light | medium | heavy |
|---|---|---|---|
| `x_b` (mm) | 67.6 | 83.2 | 100.4 |
| `y_r` (mm) | −44.0 | −48.0 | −52.0 |
| `y_u` (mm) | 9.3 | 19.3 | 30.9 |
| lift `L` (mm) | 17.29 | 18.05 | 21.42 |
| valley: cast depth at `(x_b, y_r)` minus at `(0, y_r)` (mm) | 35.0 | 43.0 | 51.1 |
| chest armour vertices / triangles | 1300 / 448 | 1300 / 448 | 1732 / 592 |
| frontmost armour point, female (mm, body frame) | 168.3 | 199.1 | 273.9 |
| frontmost armour point, male (mm, body frame) | 149.6 | 172.6 | 239.6 |

The renders of that probe show the breasts as two angular gems with a valley, from the front, the side and the quarter, on all three suits. The heavy's shell sits over the gem's middle.

The lift needs no term for the undersuit mesh (`probes/female-merc-5`, BASE `d51ba3426`):
- No front vertex of the female chest base (`z > c.z`) lies in front of the plate.
- Of the 800 / 816 / 718 vertices under the plate, the nearest lies 1.58 / 1.48 / 1.38 mm behind its inner face.

**Envelope and clearance of the female MERC armour**, measured at the vertices (`probes/female-merc-2`). "Excess" is how far a vertex lies past `mercArmourReachMm(suit, kind)` from the female solid below; values are light / medium / heavy, and only the medium and heavy have abdomen, pelvis, upper arm and thigh armour:

| part | solid | worst excess (mm) |
|---|---|---|
| chest | the core chest smoothly joined with the breasts | −27.70 / −32.94 / −31.57 |
| abdomen | the female core part | −11.61 / −9.84 (medium / heavy) |
| upper arm | the female core part | −1.88 / −2.48 (medium / heavy) |
| thigh | the female core part | −2.10 / −1.89 (medium / heavy) |
| pelvis | the core pelvis with hip balls, thighs and `femaleSeatJoinOutsideMm` | −0.25 / **+2.73** (medium / heavy) |

- The pelvis is the one exception: it gets `reach + 3 mm`.
- The male pelvis measured −4.64 / −0.82 against the same solid with the male seat join.
- Exhaust columns: every female chest, abdomen, pelvis and thigh vertex stays outside the firable columns by at least 32.9 mm (thigh, heavy). Stows: at least 116.4 mm. Orbs: at least 115.3 mm. All of these are wider margins than the male's.
- The shoulder plate, forearm, shin and foot were not measured. The shoulder plate is fitted to the female ball and upper arm by the same rule as the male's. The forearm and shin envelopes are "measured, not promised" in the male clause, and stay so.

**Renderer.** In the female pass of `buildSuitMeshUpload`, for a style with `armour == k_faceted_plates` that is not a twin:
- call `buildSuitMeshes(suit, Gender::k_female, style, quality, SuitPackBuild::k_skipped)`;
- for every part whose kind is not `k_backpack`: set `female_tables[f].base_mesh[s][i]`, and `armor_mesh[s][i]` and `shell_mesh[s][i]` for every non-empty mesh, as the male pass does for its table;
- the `k_backpack` indices stay the male table's, which the female table starts as a copy of;
- a twin copies `base_mesh`, `armor_mesh` and `shell_mesh` of the faction it twins.
- Other non-grown styles keep today's `anatomyBaseMeshes` path; grown keeps the male indices.
- Update the function's doc comment (lines 236–247) to say this.
- Start-up cost, measured (`probes/female-merc-5`, `-c opt`):
  - the female MERC build without the pack takes 153 / 151 / 142 ms (light / medium / heavy);
  - today's `anatomyBaseMeshes(suit, k_female, MERC style)` call, which it replaces, takes 138 / 167 / 118 ms (`probes/female-merc-4`);
  - so start-up changes by about +23 ms in all.

**Scene `female_b_merc_armour.sh`** (art critic). Pattern of `armour_core_a_views.sh`:
- Each suit alone on team 0, `--gender female`, `--suit-model mesh`, `--weapons sword,none,none,none,none,none`.
- Free body-frame camera at the suit's mid height (light 900, medium 1000, heavy 1100), looking at `0,10,<height>`.
- Views front `0,2500`, side `2500,10`, quarter `1770,1770`, back `0,-2500`, `--at 100`, 1280x720.
- Plus `stowed_side` (`2500,10`, `--at 300`) with that script's full loadouts.
- Output `<out>/<suit>_<view>_1280x720/`; default `out` `/tmp/unbound_sv/female/female_b_merc_armour`.
- Header comment, Correct: on every suit, the chest plate shows two angular breast forms with a valley between them, made of flat facets in MERC's plate colour. No undersuit shows between the forms or under the plate's edges. From the side, two rounded-angular forms, not one pointed prow. The heavy's chest shell sits over the middle of the gem. The waist, the slimmer arms and legs and the pelvis plate over the round seat match `female_a_bodies.sh`'s forms.
- Wrong: undersuit poking through the chest plate; a single central ridge with no valley; a plate floating more than a hand's width off the body; a plate through a stowed gun or an orb.

### Public API sketch

```cpp
// src/unbound/render/suit_mesh.hpp

/// \brief Whether `buildSuitMeshes` builds the `k_backpack` part (the pack ridge or spine ridge,
///   its chevrons and the arm sockets or pads), the costly part that depends on neither gender.
enum class SuitPackBuild : std::uint8_t {
    k_built,    ///< every part, as the contract states
    k_skipped,  ///< every `k_backpack` part's base, armour and shell empty, every other part equal
};

/// \brief `suit`'s meshes on the body of `gender` in mesh style `style` at `quality`, in part order
///   of `genderCoreBody(suit, gender)` (the male part order). With `pack == k_skipped` every
///   `k_backpack` part is empty (base, armour, shell) and every other part equals the
///   `k_built` result's; with `k_built` the `k_backpack` parts are equal for both genders.
///   - `Gender::k_male`: exactly `buildSuitMeshes(suit, style, quality)`: every part's base, armour
///     and shell, every vertex field and index.
///   - `Gender::k_female`, `style.armour != k_faceted_plates`: every part's armour and shell exactly
///     the male's; the base of every part with `hasAnatomy(kind)` is `anatomyBaseMeshes(suit,
///     Gender::k_female, style)[i]`, every other part's base the male's (grown: the whole result
///     equals the male one).
///   - `Gender::k_female`, `k_faceted_plates`: the faceted clause of `buildSuitMeshes(suit, style,
///     quality)` on `genderCoreBody(suit, k_female)` and `genderBody(suit, k_female)` in place of
///     `suitCoreBody(suit)` and `suitBody(suit)` (every "drawn" and "core" part there is the
///     female one, the reach still `mercArmourReachMm(suit, kind)`), except:
///     - the base of every anatomy part is `anatomyBaseMeshes(suit, Gender::k_female, style)[i]`;
///     - armour is non-empty on exactly the parts where the male's is;
///     - the forearm tube is the male one (`forearmHull` is gender-independent);
///     - the pelvis plate casts onto the female core pelvis and `femaleSeatOutsideMm(suit, ·)`;
///     - the chest plate (in place of the 5-column chest clause), in the chest's bone frame, `c`
///       the chest part's `a` minus the joint, `hx(y)` its half width at height `y` relative to `c`,
///       `hy`, `ρ` its half height and rounding, `B = bustForm(suit)`, `x_b = B.center[0] -
///       joint.right - c.x`, `y_r = B.center[2] - joint.up - c.y`: a single-layer plate of
///       thickness `t`, normals `+z`, on a grid of 6 rows `y ∈ {top, (top + y_u) / 2, y_u, y_r,
///       (y_r + bottom) / 2, bottom}` (`top = hy - ρ / 4`, `bottom = -hy + ρ`, `y_u = min(y_r +
///       0.75 B.radii[2], (top + y_r) / 2)`) and 7 columns `x ∈ {-e, -o, -x_b, 0, x_b, o, e}` per
///       row (`e = 0.9 hx(y)`, `o = (x_b + e) / 2`), each grid point at `d(x, y) + L` along `z`:
///       `d` the front cast onto `smin(bodyPartOutsideMm(core chest, ·), eggFormOutsideMm(B, ·),
///       bustBlendMm(suit))` (`c.z` on a miss), `L >= k_plate_seat_gap` one shared lift, the
///       smallest with which every flat triangle of either triangulation of every grid cell stands
///       at least `k_plate_seat_gap` in front of that surface at its 7 x 7 barycentric samples. So
///       at row `y_r` the plate is deepest over each breast (`x = ±x_b`) and shallower at the
///       midline (`x = 0`) by the cast surface's difference there. Then the male plate's closed
///       wedge (`plateSkirt`) behind its rim. No front vertex of the chest base (`z > c.z`) lies in
///       front of the plate (measured: the nearest under it 1.38 mm behind, heavy);
///     - the heavy's chest shell: one slab `2 k_chest_shell_layer` thick over grid rows 2…4 and
///       columns 1…5, each point lifted `2 t + k_shell_gap` further along `+z`, standoffs `t +
///       k_shell_gap`;
///     - envelope: the male clause on the female solids, with the chest's solid the core chest
///       smoothly joined with both breasts (`smin` by `bustBlendMm(suit)`), the pelvis' the male
///       pelvis solid with `femaleSeatJoinOutsideMm` in place of the seat form, and the pelvis
///       reach `mercArmourReachMm(suit, k_pelvis) + 3 mm` (measured +2.73 mm on the heavy);
///     - clearance: the male clause, unchanged.
///   Deterministic.
/// \pre `suit` valid; `gender` declared; every field of `style` a declared enumerator; `quality` a
///   declared enumerator.
/// \detail The non-faceted female branch is what the renderer drew before FB-6 and FB-7 fit DEEP's
///   plates and CORE's skin to the female body.
[[nodiscard]] std::array<SuitPartMeshes, k_body_part_max> buildSuitMeshes(
    suit::SuitType suit, Gender gender, render::SuitMeshStyle const& style,
    render::MeshQuality quality = render::MeshQuality::k_high,
    SuitPackBuild pack = SuitPackBuild::k_built);
```

The 3-argument `buildSuitMeshes` gains one line in its `\detail`: "Equals `buildSuitMeshes(suit, Gender::k_male, style, quality)`."

### Blast radius

| target | dependents | change |
|---|---|---|
| `//src/unbound/render:suit_mesh` (`suit_mesh.hpp`) | 47 (30 tests, `//:smoke` among them) | one new overload; the 3-argument contract unchanged |
| `//src/unbound/render:backend_3d` (`renderer3d_impl.cpp`) | 17 | the female pass of `buildSuitMeshUpload` |
| `//src/unbound/render:female_form` | 62 | none (only gains `suit_mesh` as a dependent) |

Files:
- `src/unbound/render/suit_mesh.hpp`
- `src/unbound/render/suit_mesh.cpp`
- `src/unbound/render/BUILD.bazel` (`:suit_mesh` gains `":female_form"`)
- `scripts/dependency_rules.txt`
- `src/unbound/render/renderer3d_impl.cpp`
- `tools/scene_viewer/scenes/female_b_merc_armour.sh` (new)

That is six files in one module, plus a script and a scene. Adding `:female_form` to `:suit_mesh` makes no cycle: probe `female-merc-1` built it.

### Derived data

- None in the sim: no hold table, layout, baked map, kernel hash or snapshot version changes. The male meshes are bit-identical.
- Start-up mesh build time: about +23 ms in `-c opt` (Renderer).
- `docs/status/presentation.md` line 20 ("the male chest and pelvis armour still cover the forms in `mesh`") changes for MERC. The orchestrator updates it at merge.
- The held step `P-REN-149`'s "Known and accepted" list in the runway changes. The planner updates the runway.

## Acceptance criteria

1. `buildSuitMeshes(suit, Gender::k_male, style, q)` equals `buildSuitMeshes(suit, style, q)` on every suit, every faction style and both qualities (test).
2. Female DEEP and CORE: armour and shell equal the male's; bases as stated (test).
3. Female MERC on every suit:
   - armour is on the male's parts;
   - the chest plate is mirror-symmetric;
   - the plate stands at least `k_plate_seat_gap` in front of each breast's apex;
   - at row `y_r` the plate's midline lies at least 10 mm behind its breast columns (measured 35 / 43 / 51 mm);
   - the envelope and clearance clauses hold as stated (test).
4. In the 3D client and the scene viewer, a female MERC agent draws the female armour, and a male MERC agent the unchanged male armour. This is the art critic's batch `female_b_merc_armour.sh` and the existing `armour_*` scenes, which stay identical.
5. `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `tools/run_tests.sh` pass.

## Test contract

Tests go in the existing `src/unbound/render/suit_mesh_test.cc` or a new `female_merc_armour_test.cc` beside it (tester's choice). Use `k_high` unless a case names `k_ultra`. A female MERC build takes about as long as a male MERC one, and a DEEP or CORE build up to 7 s (`-c opt`).

**`buildSuitMeshes(suit, gender, style, quality)`**
- Male equality, every suit:
  - the MERC style at `k_high` and `k_ultra`, the DEEP and CORE styles at `k_high`: every part's base, armour and shell equal `buildSuitMeshes(suit, style, quality)`'s (positions, normals, tones, every vertex field, indices).
- Female, non-faceted, every suit, DEEP and CORE styles:
  - armour and shell of every part equal the male's;
  - the base of each part with `hasAnatomy(genderCoreBody(suit, k_female)[i].kind)` equals `anatomyBaseMeshes(suit, Gender::k_female, style)[i]`;
  - every other part's base equals the male's.
- Female, faceted, every suit:
  - Parts with armour: `armor` non-empty exactly where the male build's is; `shell` non-empty exactly where the male's is.
  - Bases: anatomy parts equal `anatomyBaseMeshes(suit, Gender::k_female, style)[i]`.
  - Forearm: the right forearm's armour equals the male build's.
  - Chest symmetry: for every chest armour vertex `(x, y, z)` there is one at `(-x, y, z)` within 0.01 mm.
  - Breast cover. In the chest bone frame (`joint = suitSkeleton(suit).joint` of the chest's bone):
    - the frontmost chest armour vertex within 2 mm of `x = x_b` and of `y = y_r` (both relative to `c`, as in the sketch) lies at least `k_plate_seat_gap` in front of `B.center[1] - joint.forward + B.radii[1]`, the breast's apex depth;
    - and likewise at `x = -x_b`.
  - Valley: at `y = y_r` (within 2 mm), the frontmost chest armour vertex within 2 mm of `x = 0` lies at least 10 mm behind the frontmost within 2 mm of `x = x_b`.
  - Undersuit covered. For every chest base vertex with `z > c.z`, cast rays along `±z` in the chest bone frame against the chest armour's triangles. If a triangle lies behind it (along `-z`), one also lies ahead of it (along `+z`). So no undersuit vertex stands proud of the plate, and the skirt's lid, which lies behind the breasts, passes.
  - Envelope: every armour vertex in the body frame lies within the stated reach plus `k_suit_mesh_envelope_tolerance_mm` of its female solid:
    - chest, abdomen, upper arm, thigh and shoulder per the sketch;
    - pelvis at `mercArmourReachMm(suit, k_pelvis) + 3 mm`. The boundary case is the heavy's pelvis, measured +2.73 mm past the plain reach; a test at the plain reach must fail there.
    - Forearm and shin are not tested (male clause: "measured, not promised").
  - Clearance, the male clause's helpers on the female armour: every chest, abdomen, pelvis and thigh vertex lies outside every firable column, at least `k_stow_gap - 1 mm` from every stow solid, and outside every orb cavity; shoulder and upper arm meet the stow and orb clauses.
  - Determinism: two calls give equal results.
- `pack`, MERC style, every suit, both genders: the `k_skipped` result has every `k_backpack` part empty (base, armour, shell) and every other part equal to the `k_built` result's. With `k_built`, the female `k_backpack` parts equal the male's.
- Precondition violations (an undeclared `gender`, suit or style enumerator) are undefined; do not test them.
- Do not test:
  - the chest grid's exact vertex count, the lift `L`'s value, the valley's measured depth, or the six/seven grid constants;
  - that the female and male DEEP/CORE builds stay equal after FB-6 and FB-7 (they will not).

**Scene script.** Add a `SceneGenderTest` case (`tools/scene_viewer/scene_script_test.cc`): `female_b_merc_armour.sh`'s argument line for one suit and view parses, with gender female, team 0, suit model `mesh` and the free body-frame camera.

**Smoke scenario.** Run `tools/scene_viewer/scenes/female_b_merc_armour.sh` after `bazel build //tools/scene_viewer`. It writes all 15 shot directories (3 suits × 5 views), and the art critic judges them against the script's Correct and Wrong lines.

## Playtest steps

None new. Nothing here needs a human beyond what the art critic judges on the scene batch.
The planner updates the held step `P-REN-149` in the runway: MERC leaves its "Known and accepted" line. No PLAYTEST.md step is superseded.

## Sequencing

1. `suit_mesh.cpp` / `.hpp` / `BUILD.bazel` / `dependency_rules.txt`:
   - `CastFrame` and `PartContext` gain the gender fields, and `seat()` the bust and female seat;
   - `SuitPackBuild` and the overload with the male and non-faceted branches and the `pack` switch, and the 3-argument function forwarding to it;
   - `:female_form` in `:suit_mesh`'s deps and the rule line.
   - The female faceted branch at first builds the male chest on the female body.
   - Builds; the shipped tests stay green, because the male output is unchanged.
2. `mercFemaleChestArmour` and the chest dispatch in `mercPartArmour`; the female pelvis frame.
3. `renderer3d_impl.cpp`: the female faceted pass and its doc comment.
4. `tools/scene_viewer/scenes/female_b_merc_armour.sh` (executable, the header comment per Design).

Each step builds on its own and leaves the tree green.

## Out of scope / follow-ups

- FB-6 (DEEP) and FB-7 (CORE) follow this plan on the same files; they must not run in parallel with it.
- Female MERC forearm tube: a thinner female hull would need the weapon mounts re-derived. That is not asked for.
- The heavy's female pelvis plate lies up to 2.73 mm past the plain reach. A follow-up may tighten `mercArmourReachMm` for the female seat if a playtest shows it.

## Open questions

None. A look call taken in the developer's absence (26-12-18), listed in the runway for confirmation: the gem chest from probe `female-merc-2` in place of the round-1 cups, which read as a pointed prow from the side.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (`probes/female-merc-1`, `-2`, `-4`, `-5`, BASE `d51ba3426`), and every criterion was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric premises carry a probe result with a passed sanity line (gem, envelope, clearance, undersuit under the gem, start-up). Not measured: the shoulder plate's female envelope (built by the male rule on the female ball).
- [x] Playtest steps: none; the held P-REN-149 changes in the runway.
- [x] Playtest and issue IDs exist; scene shot time 100 and 300 ms; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md (render-internal edge); no include cycle (probe built it).
- [x] Blast radius filled in; no shared header beyond `suit_mesh.hpp` (47); 6 files.
- [x] Simulation invariants: no sim code touched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
