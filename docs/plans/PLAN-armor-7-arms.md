# PLAN-armor-7-arms: cast pauldrons, the medium's upper-arm chevrons, a tapered forearm hull, the heavy's shoulder shell; the old seat offset deleted

Status: ready
Pair: normal (the arm armour rebuilt on PLAN-armor-6's seating rule; the last users of the mail seat offset and the box cascade deleted; presentation only)
Backlog source:
- docs/backlog/consolidate-armor-chapter.md: D4 ("shell plates only", developer), D6 (delete the dead envelope contracts), §3 issues 26-10-01-02 (a)(b) and 26-10-03-00 (a)(5).
- Settled in planning:
  - the medium (and so the heavy) gets upper-arm segments, as chevrons ("not hex plates but chevron-ones");
  - the light keeps no upper-arm armour beyond its shoulder cap;
  - the heavy's shells cover the shoulders: the art critique asks for "an additional layer at some key parts (chins, shoulders, breast)".
Concept sources:
- `docs/art/deep-core-armor-design-language.md`:
  - §3.3 "layered segments on the forearms and upper arms";
  - §3.7 light "plates only at thrusters (lower legs, forearms, shoulders)";
  - §3.6 "Shell coverage: ... Upper arms"; §1 Heavy "Shoulders built to carry heavy equipment".
- `docs/art/deep/deep_heavy_suit_draft_critique.md`: "like medium armor but with an additional layer at some key parts (chins, shoulders, breast)".
- `guidance/unbound - armors - public summary.csv` row `,differences,"silhouette of light/medium/heavy armor is distinct, notable difference in size. ..."`.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The arms build up from light to heavy.
- **Every suit:** a chevron shoulder cap (light 2, medium and heavy 4) and a forearm hull.
- **Medium:** adds two down-pointing chevrons on the outer upper arm.
- **Heavy:** adds a double-layer shoulder shell on standoffs over the cap.

Every plate is cast onto the body (PLAN-armor-6's `surfaceHit`), so the cap no longer stands off as a mushroom, and the hull follows the forearm's taper.
With this plan no plate reads the mail seat offset any more, so `S`, `scale_thickness` and `armorReach`'s scale layer are deleted.

## Scope

- In:
  - `k_shoulder_joint` armour: the pauldron as `buildShellPlate` chevrons cast onto the core shoulder joint and upper arm; with `shoulder_shell` the shoulder shell plate.
  - `k_upper_arm` armour (today empty): `upper_arm_chevrons` down-pointing chevrons on its outer side.
  - `k_forearm` armour: the hull as a conic `buildTubeShell` (radius `r_a + t` to `r_b + t`, arc `k_hull_arc` 0.75).
  - `ArmorLayout`: `+ upper_arm_chevrons` (0 / 2 / 2), `+ shoulder_shell` (false / false / true), `- scale_thickness`. `armorLayoutExtends` compares both new fields.
  - `armorReach`: `k_shoulder_joint`, `k_upper_arm`, `k_forearm` as Design; the scale layer is removed from every kind.
  - Deleted: `S`, `S_c`, `plateSurface`, `chevronCascade`, `CascadeShape`, `pauldronMesh`'s virtual box, the pauldron's "at or above the centre minus r/5" clauses.
- Out:
  - Hands, the utility arm and the large arm meshes (`arm_mesh`).
  - The sidearm harness and the wrist laser box.
  - Elbow and shoulder joint balls (base layer).
  - The shin chevrons, which keep `buildChevron` (PLAN-armor-4).

## Current state

- `src/unbound/render/suit_mesh.cpp`:
  - `pauldronMesh` (l.641): `chevronCascade` of `shoulder_chevrons` `buildChevron`s in a virtual box of half extents `(k_pauldron_half_x_share, _y_, _z_) * r` on the joint, turned so its `+z` is `unit(+x + y)`, its `+y` `unit(y - x)`, its `+x` `-z`; span `k_pauldron_span`, `drop_height_share = k_pauldron_drop_height_share`, top `k_pauldron_top_inset_share t` below the box top.
  - `forearmHull` (l.702): `buildTubeShell({a, b - min(r/2, L/3) u, unit(+x - y)⊥, r + S + t, k_hull_arc 0.5, k_hull_facets 6, t, start_point r_elbow})`, cylindrical.
  - `k_band_end_inset_share 0.5`.
  - The `k_upper_arm` armour is empty (since PLAN-armor-2 its mail is a shader pattern).
- `buildSuitMeshes`' `k_shoulder_joint`, `k_forearm` clauses (`suit_mesh.hpp`).
- After PLAN-armor-6:
  - `surfaceHit`, the cast-and-offset grid rule and `k_plate_seat_gap`;
  - `k_chevron_lip_share`, the chevron grid rule (2 rows x `2K + 1` columns, top row lifted `2t`);
  - `buildShellPlate` with lips (PLAN-armor-4);
  - `k_shell_gap`, `k_shell_layer_gap`.
- Bones: the shoulder joint and upper arm parts ride the upper-arm bone; the forearm the forearm bone (`bodyPartBones`).
- Medium figures: shoulder joint radius 66 (drawn ball `k_joint_draw_share` 0.6 of it), upper arm 60 to 46, forearm 46 to 32, inflation 40.
- `unbound/modelling/suit/armor.hpp`: `shoulder_chevrons` 2/4/4; `armorReach(k_shoulder_joint) = S + 4t`, `(k_forearm) = S + t`; `scale_thickness` is read only by `S` and `armorReach` after PLAN-armor-6.
- Issues:
  - 26-10-01-02 (a) "mushroom shoulder cap on the heavy", "upper-arm plates splay like feathers"; (b)(2) "the pauldron is a small slab with white dashes", (b)(3) "bare dark forearms in first person (the hull sits on the elbow side)". This plan answers these; the playtest judges them.
  - 26-10-03-00 (a)(5) two slivers at the heavy's right elbow in first person.
  - 26-10-01-01 (b), its remaining tube-literal half (forearm hull constants are named; the shin's since PLAN-armor-4).

## Design

### Notation

As PLAN-armor-6 (`t`, `g_s = k_plate_seat_gap`, `K = k_chevron_facets`, casts in the body frame on `suitCoreBody(suit)`'s parts, results moved into the bone rest frame), and per right arm:
- `J` and `r_j`: the shoulder joint's centre and core radius;
- `U`: the upper arm part, with `a_u`, `b_u`, `L_u`, `u_u`, conic radius `r_u(x)`;
- `F`: the forearm, with `a_f`, `b_f`, `L_f`, `u_f`, `r_f(x)`.

### Pauldron (every suit, `k_shoulder_joint` armour)

The cap frame: `n_c = unit(+right + up)` (outward and up), `e_y = unit(up - right)` (along the cap, toward the neck), `e_x = -forward` (across).
In it, the old virtual box half extents `B = (k_pauldron_half_x_share, k_pauldron_half_y_share, k_pauldron_half_z_share) r_j`.
- Chevron `k` of `n = shoulder_chevrons` keeps today's cascade rule: `top = B.y - k_pauldron_top_inset_share t`, `bottom = -B.y`, `overlap = chevron_overlap_percent`, span `k_pauldron_span`, `drop_height_share = k_pauldron_drop_height_share`, the same pitch and height formula, every chevron pointing down the cap (away from the neck).
- Its grid: 2 rows x `2K + 1` columns.
  - Column `j` at across `x_j = k_pauldron_span B.x (j - K) / K`.
  - Row 0 at the V's top edge `y_0(x_j)`; row 1 at `y_0(x_j) - h`.
  - Each cast from `J + x_j e_x + y e_y + 1000 n_c` along `-n_c`, onto `{shoulder joint core sphere, U}`.
- Offsets: row 0 `g_s + 2t`, row 1 `g_s`.
- `thickness t`, single layer, no standoff, `k_primary`; `lip_tone` `k_emissive` for `k > 0`; `lip_share k_chevron_lip_share`.

The cap sits on the core shoulder ball where that is outermost, otherwise on the upper arm's top, at most `g_s + 3t` out.

### Heavy shoulder shell (`shoulder_shell`, after the pauldron)

Grid of 4 rows x 5 columns in the cap frame:
- rows at `y` from `0.5 B.y` down to `-0.6 B.y`, columns at `x = (-1 + j / 2) 0.6 k_pauldron_span B.x`;
- the same casts, offset `g_s + 3t + k_shell_gap`;
- double layer, `thickness t`, `layer_gap k_shell_layer_gap`, `inset k_shell_outer_inset`;
- `standoff 3t + k_shell_gap - t`, from the shell's inner face down to the cap chevrons' lower rows' outer face (`g_s + t`);
- `standoff_half k_shell_standoff_half_share t`, tones `k_primary` and `k_undersuit`.

Outer face at `g_s + 3t + k_shell_gap + 2t + k_shell_layer_gap = 5t + 8 = 58 mm` on the heavy, inside its 60 mm full-inflation room, so arm clearances proven on the envelope still hold.
Static_asserted for every suit with `shoulder_shell`: `g_s + 5t + k_shell_gap + k_shell_layer_gap <= inflation`.

### Upper-arm chevrons (`upper_arm_chevrons > 0`, `k_upper_arm` armour)

Outer side `o = unit(+right)` made orthogonal to `u_u`; across `w = forward` made orthogonal to `u_u`.
`m = upper_arm_chevrons` down-pointing chevrons over `[x_0, x_1] = [k_upper_arm_plates_from L_u, L_u - min(r_u(L_u) k_band_end_inset_share, L_u / 3)]` along `u_u`.
They follow the shin's stack rule, pointing down:
- `l = (x_1 - x_0) / (3/2 + (m - 1) 2/3)`;
- chevron `k` (0 at the top) has its ends at `x_0 + k 2l/3` and its point `l / 2` below them, `l` tall.
Grid per chevron: 2 rows x `2K + 1` columns.
- Column `j` at across angle `φ_j = k_upper_arm_chevron_half_arc (j - K) / K` from `o` toward `w`.
- Row 0 the top edge, at along `x_0 + k 2l/3 + (l / 2)(1 - |j - K| / K)`; row 1 `l` further down.
- Each cast from the axis point at that along, plus `1000 (cos φ_j o + sin φ_j w)`, toward the axis, onto `{U}`.
- Offsets: row 0 `g_s + 2t`, row 1 `g_s`; thickness `t`.
- Lips `k_emissive` for `k > 0`; chevron 0's top tucks under the pauldron and is `k_primary`.

Numbers (engineering): `k_upper_arm_plates_from = 0.3` (below the cap), `k_upper_arm_chevron_half_arc = 0.35 pi` (the outer side, front to back).

### Forearm hull (every suit, `k_forearm` armour)

`buildTubeShell` with:
- `start a_f`, `end b_f - min(r_f(L_f) k_band_end_inset_share, L_f / 3) u_f`;
- `side unit(+right - up)⊥` (unchanged);
- `radius r_f(0) + t`, `end_radius r_f at the end + t`;
- `arc k_hull_arc = 0.75` (from 0.5, so the hull wraps over the top of the forearm and reads in first person), `facets k_hull_facets 6`, `thickness t`, `start_point r_elbow` (the elbow tip, unchanged).

### Layout, reach and deletions

- `ArmorLayout`: `+ upper_arm_chevrons` (`U8`, 0 / 2 / 2), `+ shoulder_shell` (`bool`, false / false / true), `- scale_thickness`. Validity: `upper_arm_chevrons <= 4`. `armorLayoutExtends`: `upper_arm_chevrons` not smaller, `!lighter.shoulder_shell || heavier.shoulder_shell`.
- `armorReach`:
  - `k_shoulder_joint = shoulder_chevrons > 0 ? g_s + 3t + (shoulder_shell ? k_shell_gap + k_shell_layer_gap + 2t : 0) : 0`;
  - `k_upper_arm = upper_arm_chevrons > 0 ? g_s + 3t : 0`;
  - `k_forearm = t`.
  - No kind keeps a scale layer. The `\detail`'s lap argument stays; the mail sentence goes.
- `buildSuitMeshes`: every `S`, `S_c` and the `plateSurface` helper are gone. `chevronCascade` and `CascadeShape` are deleted (no caller left).
- `armorOvershoot(k_forearm)` stays (the elbow tip).

### Clearances (contract, tested)

As PLAN-armor-6's, for the `k_shoulder_joint`, `k_upper_arm` and `k_forearm` armour at rest: outside every firable column and orb cavity, and at least `k_stow_gap - 1 mm` from every stow solid.
By the numbers the shoulder orbs' columns run at least 70 mm behind the cap and the upper arm. A violation is a plan defect: stop and report.

### Public API sketch

```cpp
// unbound/modelling/suit/armor.hpp
///   `upper_arm_chevrons`: down-pointing chevrons on the outer upper arm; `shoulder_shell`: the
///   double-layer shell plate over the shoulder cap.
//    ArmorLayout: + U8 upper_arm_chevrons (0, 2, 2); + bool shoulder_shell (false, false, true);
//                 - scale_thickness.
// armorLayoutValid: + `upper_arm_chevrons <= 4`.
// armorLayoutExtends: + `heavier.upper_arm_chevrons >= lighter.upper_arm_chevrons`,
//   + `!lighter.shoulder_shell || heavier.shoulder_shell`.
// armorReach: as Design; brief: "How far (mm) the armour plates of a part of `kind` may reach
//   outside the part's primitive solid on a suit with `layout`: ..." (every kind listed with its
//   formula of this and the earlier armour plans; no scale layer).

// unbound/modelling/suit/suit_geometry.hpp (detail)
/// \brief Whether the shoulder shell of `type` (when its layout has `shoulder_shell`) stays inside
///   the full-inflation envelope: `k_plate_seat_gap + 5 t + k_shell_gap + k_shell_layer_gap <=
///   inflation`. Static_asserted for every suit. Pure.
[[nodiscard]] constexpr bool shoulderShellFits(suit::SuitType type);

// src/unbound/render/suit_mesh.hpp, buildSuitMeshes' \detail:
//   - `k_shoulder_joint`: base the sphere loft (unchanged); armour the pauldron and, with
//     `A.shoulder_shell`, the shoulder shell, as Design (cap frame, grids, casts, offsets, tones),
//     replacing the virtual-box clause and its "at or above the centre minus r / 5" bounds;
//   - `k_upper_arm`: armour empty exactly when `A.upper_arm_chevrons == 0`, else the chevrons as
//     Design;
//   - `k_forearm`: the hull as Design (conic, arc `k_hull_arc`);
//   - no formula names `S` or `S_c`; the light/medium/heavy envelope exceedances of `k_forearm`
//     and `k_upper_arm` are re-measured (conic seats should remove them) and asserted where they
//     vanish;
//   - the clearance clause of Design for these kinds.
```

## Acceptance criteria

1. Shoulder caps: 2 chevrons (light), 4 (medium, heavy), each cast onto the shoulder. No cap vertex lies more than `armorReach(k_shoulder_joint)` outside its part's primitive.
2. Upper-arm chevrons: none on the light, 2 on the medium and heavy, on the outer side between cap and elbow.
3. The forearm hull is conic and covers three quarters of the forearm's circumference on every suit.
4. The heavy alone has the shoulder shell: two layers, four dark standoffs, cap chevrons visible around it, inside the full-inflation envelope (static_asserted).
5. The Design's clearance clause holds for every suit.
6. `scale_thickness`, `S`, `S_c`, `plateSurface`, `chevronCascade` and `CascadeShape` no longer exist; `armorReach` has no scale layer; `armorLayoutExtends` holds for both pairs with the new fields.
7. Kernel hash unchanged; all gates green.

## Test contract

`buildSuitMeshes`:
- per suit, cap, upper-arm chevron and shell counts by the layout (piece vertex counts from `buildShellPlate`'s and `buildTubeShell`'s formulas);
- every cast hits, and each grid's rows lie at their documented offset from the core surface (within 0.5 mm at the grid points);
- the lap relation for the cap and the upper-arm chevrons;
- lip tones as documented;
- the hull's outer vertices on the conic radius;
- criterion 5 sampled over `suitExhaustRays`, stows and cavities;
- left = mirrored right;
- determinism;
- the vertex cap;
- the envelope with the new `armorReach`.
- Delete the virtual-box pauldron tests and the cylindrical hull radius test.

`armorReach`, `armorLayoutExtends`, validity: the new fields and formulas, one false case per new comparison, `upper_arm_chevrons = 5` invalid.

`shoulderShellFits`: true on shipped data.

Smoke: `tests/render_sim/suit_mesh_step_world_test.cc` (posed envelope) and `scene_viewer_smoke_test`; the first-person arms scope (`SuitMeshScope::k_first_person_arms`) still draws the elbow joint and forearm parts with the new hull.

Do not test: the shares and arcs as literals; the look.

## Playtest steps

P-REN-26 (new, arms). Per suit, `--suit-model mesh --weapons melee,none,none,none,none,none --at 100 --size 1280x720`:
- `--camera front --distance 2000`;
- `--camera side --distance 2000`;
- `--camera free --camera-frame body --camera-at 700,-700,1900 --look-at 250,0,1500` (shoulder three-quarter, `right,forward,up` mm);
- first person: `tools/scene_viewer/scenes/deep_plates_d_first_person.sh` (existing).
Then `tools/scene_viewer/scenes/deep_plates_b_lineup.sh` at 50 m.
- Correct:
  - the shoulder caps sit on the shoulders as lapping chevrons, small on the light;
  - the medium's upper arms carry two chevrons; the heavy's shoulders wear a thick two-layer plate on posts;
  - in first person the forearm hulls are visible on top of the forearms;
  - at 50 m the heavy's shoulders read broader.
- Wrong: a cap floating over the shoulder (mushroom); plates through the helmet, a stowed gun or a wing; slivers at the elbow; any plate in a shoulder flame.
- Over-corrected: shoulder shells as wide as the head; hulls hiding the hands or the wrist laser.

## Sequencing

1. `armor.hpp` / `suit_geometry.hpp`: the new fields, validity, extends, reach and `shoulderShellFits`. `scale_thickness` stays for one more step. One commit.
2. `suit_mesh`:
   - the pauldron, shell, upper-arm chevrons and the conic hull;
   - delete `S`, `S_c`, `plateSurface`, `chevronCascade` and `CascadeShape`, then `scale_thickness` and `armorReach`'s scale layer (`armor.hpp`);
   - Doxygen and the tests.
   One commit; the visible change.
3. Tester pass.

It runs after PLAN-armor-6-chest. PLAN-armor-8-hips can follow; PLAN-armor-9-heavy-head is independent of this plan's files except `armor.hpp` and `suit_mesh.*`, so run it after.

Hand-over notes for the orchestrator:
- 26-10-01-02 (a)'s cap and feather items and (b)(2), (b)(3) are answered (judged in P-REN-26);
- 26-10-03-00 (a)(5) closes if the first-person shot shows no slivers;
- 26-10-01-01 (b) closes;
- P-REN-26 is new.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (today's pauldron shares and cascade rule; the shin's stack rule; the envelope for the shell; engineering shares named).
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (presentation only; hash pinned unchanged).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
