# PLAN-deep-heavy-shell: the heavy's bolted-on outer shell and its two-arm back

Status: draft (written ahead of time on the developer's word so the context is not lost; it becomes ready only after the medium's art rounds have landed and the open questions below are answered against the code as it is then)
High pair: no (as PLAN-deep-plates: additive generators, several art rounds expected) unless the proportion change of open question 1 is taken; then yes, as PLAN-human-proportions.
Backlog source: none. The developer decided on 2026-09-30 that the planning conversation is the draft. His words, quoted:
- "the heavy version adds the additional ring of tank armor plates together with scaling due to a very large and bulky pilot and larger equipment (backpack etc. are all larger)."
- "we shall add the meshes, for L/M in the first run, then extend to H."
- "I had not a lot of luck with the image generator to show my vision, hence, we shall iterate with the real code. Assume that the medium suit pass already has a receipt but that it may change heavily for the heavy due to the double top arm setup. It is fine that the last plan will have more iterations, it is furthest in the future and much can change, I still want it written, so the context is not lost"
- "It all has to fit together in the end, that is the most important part, the exact positioning of each part is not yet final and nothing MUST be kept exaclty where it is ... current positions and sizes (e.g. of backpacks etc.) were engineering choices for a) the bulky body approximation and b) the weapon bounding boxes -> they will also get slicker at some point and thus the clearances will be easier to keep, aux arms can get thinner too"
- On the direction of the series: "the ego view and fireing position will become a function of the state ... the current poses etc. are only a segway to the next development step."
- On colours: "the 2 main tones will be fixed per team (gray vs blue) and the player color selection will be the color of the emissives ... and effect color".
Concept sources: `docs/art/deep-core-armor-design-language.md` section 3.6 "Deep Heavy: target spec (in progress)", quoted in full where used below; its attempt log ("Attempt A: the Medium enlarged. It stayed symmetric and added no shell. Rejected." "Attempt B: the asymmetry and mount frame worked, and the hazard stripes were good. However, the plates became generic slabs, the chevrons were lost, and it has no second layer. Rejected. The mount frame form is worth keeping."); section 4 "Shell plates need about 2–3× the thickness of scale plates, plus a visible offset gap." and "Scale: Medium 2.0 m and Heavy 2.2 m, so the Heavy is only about 10% taller. Its bulk has to come from shape rather than height."; section 1 classes table, Heavy: "Thick plates and protected joints. The operator is deeply enclosed. ... Shoulders built to carry heavy equipment." `docs/art/deep/deep_heavy_suit_draft.bad.png` and its critique are the rejected reference. `csvs/unbound - armors - public summary.csv` row "arm array": "in pairs of two, orthogonal to spine. from bottom to top growing in size. the upper pairs work as weapon slots."
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

This plan is a recipe to be re-cut, not an order to be executed as written. Read "Revisit before starting" first.

## Goal

The heavy stops being a medium on a bigger body: over its complete scale armour it wears a few large, double-layered shell plates held off the scales by visible brackets, its chin is guarded, and its back is asymmetric, with the utility arm on the operator's right and the large-weapon mount on the left, both on top of the pack.
The design language makes this the heavy's identity ("outer shell -> scale armor -> mechanical detail. Use fewer, bigger masses; do not add more small plates"), and both earlier concept attempts failed on exactly these points.
Its bulk comes from the shell and the back, not from height.

## Revisit before starting

By the time this starts, PLAN-deep-plates has been through its art rounds. Re-read, and rewrite the sections below against:

- the final `armorLayout` fields and builder signatures in `unbound/modelling/suit/armor.hpp` and `render/suit_mesh.hpp` (this plan names them as PLAN-deep-plates defined them);
- where the shoulder thrusters ended up (the first art-round decision of PLAN-deep-plates) and whether they became a part with a pivot;
- the pack's final shape and size, the carrier arms' thickness, the weapon envelopes (all expected to get slimmer);
- whether limb radii are still one value per limb in `BodyProportions` (open question 1 depends on it);
- whether the ego view and firing position have started to follow the state; if so the clearance tests this plan leans on may have been restated;
- whether the colour plan has landed, and with it what "secondary" means on a team-coloured suit (open question 5).

## Scope

- In (first recipe):
  - A shell layout for the heavy in `unbound/modelling/suit/armor.hpp`.
  - A double-layer shell plate builder with standoff brackets and optional stripes in `render/suit_mesh.*`.
  - Shell plates in the heavy's chest, upper arm, shin and foot meshes; a chin guard in its head mesh.
  - The heavy's pack mesh: two arm mounts on its top, a collar for the utility arm on the right and the mount frame for the large arm on the left.
  - Room for the shell in the heavy's body (open question 1).
- Out (non-goals and follow-ups):
  - The light and the medium: untouched. A layout field that is zero for them changes nothing in their meshes.
  - Meshes for the robotic arms, grippers and weapons themselves.
  - Thigh shells (the design language calls them optional; open question 2).
  - A third auxiliary arm pair for the heavy (the design language's "Heavy 3"; the game has the small pair, the medium pair and the large arm).
  - The Core faction.
  - Decals, textures, lighting.

## Current state (as the series leaves it; verify)

- The heavy's meshes are the medium's kit on the heavy's proportions (`armorLayout(k_heavy)` equals the medium's but for `plate_thickness`).
- Every mesh vertex lies inside its part's primitive, which is what keeps every clearance and reach promise valid for the drawn body.
- The heavy's back: the utility arm's root at `(+backpack_half.right * 4 / 5, backpack_rear, backpack_top)`, the large arm's root at `(-(backpack_half.right * 4 / 5), backpack_forward + backpack_half.forward, backpack_top)` (`derivedArmRoot`, `derivedCarrierArms`); the small and medium carrier pairs on the pack's side edges; the hanging large weapon on the left, the hanging arm railgun on the right; `idle_tilt_back` 40 degrees. Both top arms are primitives (cylinders, joint balls, a three-digit gripper each).
- `BodyProportions` has one `arm_radius` (upper arm; the forearm is 9/10 of it) and one `leg_radius` (thigh; the shin 9/10).
- `buildSuitMeshes`, `buildPlateBand`, `buildChevron`, `buildFacetedLoft`, `buildNozzle`, `appendMesh`, `MeshTone`, `k_suit_mesh_vertex_max`.

## Design (first recipe)

### The shell, from the design language

"Base: the complete Medium suit with every scale plate kept. The Heavy adds armor; it never replaces the Medium's plates." "Outer shell: a few large, clunky add-on plates bolted over the scale armor (appliqué armor). Each shell plate is double-layered. Brackets, standoffs, and clamps must be visible, and the scale plates must show at the shell edges." "Shell coverage: Chest: over the chevrons, which stay visible at the edges. Chin and lower face. Upper arms. Lower legs and boots, with the thighs optional." "Markings: a few shell plates carry yellow diagonal hazard stripes."

A shell plate is two slabs with a gap between them, standing off the scale armour on four bracket blocks at its corners. Its outline is a rectangle with cut corners. It is narrower than what it covers, so the scales show around it.

| Where | Plates | Covers | Stripes |
|---|---|---|---|
| `k_chest` | 1 | the middle three fifths of the chest's width, from the top chevron to the chest's bottom edge; the chevron ends show at both sides | no |
| `k_upper_arm` (each) | 1 | the outer side, the segment's middle four fifths | yes, 3 |
| `k_shin` (each) | 1 | the front, the segment's middle four fifths | no |
| `k_foot` (each) | 1 | the top of the boot's toe half | no |
| `k_head` | chin guard: one faceted plate across the lower front, replacing the grille slats | "Chin and lower face" | no |

Thickness: each slab `plate_thickness`, the gap `plate_thickness`, so the shell is three scale-plate thicknesses deep over a bracket height of one ("2–3× the thickness of scale plates, plus a visible offset gap").
Stripes: thin raised strips in the secondary tone lying diagonally on the outer slab ("Treat hazard stripes as decals, not geometry": there are no decals in this renderer, so they are geometry one millimetre proud until decals exist; open question 5).

### Room for the shell (open question 1)

The medium's kit already fills each primitive to its surface. The shell needs about four plate thicknesses (40 mm) more. Recommended: the heavy's primitives grow where it wears shell, through three new `BodyProportions` fields that are zero on the light and the medium: `upper_arm_shell` and `shin_shell` (added to those two capsules' radii only; elbows, forearms, thighs and knees keep theirs) and `chest_shell` (added to the chest's half depth). Then the meshes still lie inside the primitives, every promise still speaks about what is drawn, and the heavy gets bulkier upper arms, lower legs and chest, which is where "its bulk has to come from shape". The cost is the re-solve procedure of PLAN-human-proportions for the heavy (carrier lengths, idle tilt, large-arm firing offset, steep-aim standoff, crouch drop).

### The two-arm back

"Asymmetric dorsal layout (Heavy only): Operator's right: the main utility arm, offset from the centerline. It is larger than the Medium's. Operator's left: an empty heavy-equipment and weapon mount (reinforced frame, hardpoints, interface) sitting on top of the upper back and shoulder, never on the side of the upper arm. The mounted equipment is chosen in game and is not shown in concept art."

In the game the left mount is where the large arm is rooted and the large weapon hangs. First recipe for the heavy's pack mesh, all inside the pack's primitive and built from the arm roots in the modelling data:
- right: a faceted collar (a short ring) around the utility arm's root on the pack's top rear edge;
- left: the mount frame on the pack's top front edge around the large arm's root: a rectangular cradle of four rails with a hardpoint block at each corner, open in the middle, reaching forward toward the left shoulder;
- the spine ridge between them, lower than on the medium so neither arm's first segment passes through it at its idle tilt.
The frame stays when no large weapon is carried ("Keep the empty mount empty").

This is the part the developer expects to change most ("it may change heavily for the heavy due to the double top arm setup"). What is likely to move, and is allowed to: the two roots, the pack's top shape, whether the mount is part of the pack or its own part on the chest bone, the ridge's height, the utility arm's size on the heavy (open question 3).

### Layout data

`ArmorLayout` gains (all zero or false on the light and the medium):

| Field | Heavy | Meaning |
|---|---|---|
| `shell_chest`, `shell_upper_arm`, `shell_shin`, `shell_boot` | true | a shell plate on that part |
| `shell_chin` | true | the chin guard |
| `shell_stripes` | 3 | stripes on a striped plate |
| `dorsal_mounts` | true | the collar and the mount frame on the pack |

### Public API sketch (first recipe)

```cpp
// src/unbound/render/suit_mesh.hpp

/// \brief A double-layer shell plate: two slabs of `thickness` separated by `gap`, on four
///   bracket blocks of height `standoff`, centred on `center` (mm, model space) with its face
///   normal `normal` and its long side along `along` (unit, orthogonal).
struct ShellPlateShape {
    std::array<float, 3> center{};
    std::array<float, 3> normal{};
    std::array<float, 3> along{};
    float half_length = 0.0f;
    float half_width = 0.0f;
    float thickness = 0.0f;
    float gap = 0.0f;
    float standoff = 0.0f;
    int stripes = 0;
    MeshTone tone = MeshTone::k_primary;
    MeshTone stripe_tone = MeshTone::k_secondary;
};

/// \brief The two slabs, the four brackets and the stripes as separate closed, hard-edged solids.
/// \pre sizes positive, `gap >= 0`, `standoff >= 0`, `stripes >= 0`, `normal` and `along` unit and
///   orthogonal. Returns an empty mesh when a size is not positive.
/// \detail `center` is the centre of the outer slab's outer face. Each slab is a rectangle of
///   `2 * half_length` by `2 * half_width` with its corners cut at a quarter of the half width,
///   extruded by `thickness` against `normal`; the inner slab lies `gap` behind the outer one.
///   Four bracket blocks (squares of side `2 * thickness`) sit at the inner slab's cut corners and
///   reach `standoff` behind it. `stripes` strips of `stripe_tone`, each 1 mm proud of the outer
///   face, lie across it at 45 degrees to `along`, evenly spaced, clipped to the outline. Nothing
///   is in front of the plane through `center` but the stripes (1 mm), and nothing is further
///   behind it than `2 * thickness + gap + standoff`. `vertices = 192 + 24 * stripes`,
///   `triangles = 104 + 12 * stripes`. Every solid closed and wound counter-clockwise seen from
///   outside.
[[nodiscard]] EntityMeshData buildShellPlate(ShellPlateShape const& plate);
```

`buildSuitMeshes(suit)`'s `\detail` gains, with `A = armorLayout(suit)`:

```cpp
///   - Shell (only where the matching `A.shell_*` is set): the part's mesh contains
///     `buildShellPlate` solids in addition to its scale armour; the scale armour of that part is
///     the same as without the shell (no plate or chevron is removed); on the chest the shell
///     spans at most three fifths of the chest's width, so chevron vertices lie outside the
///     shell's footprint on both sides; every `k_upper_arm` shell has `A.shell_stripes` stripes
///     and no other shell has any; a part without its flag has no shell solid.
///   - `A.shell_chin`: the head has a primary-tone plate across its lower front and no grille.
///   - `A.dorsal_mounts`: the pack has a collar within one arm-segment radius of the utility arm's
///     root and a frame around the large arm's root; both follow those roots as the modelling
///     data gives them; the pack of a suit without the flag is unchanged.
///   - The general clauses hold for every added solid: inside or within 0.5 mm of the part's
///     primitive, hard-edged, left mirrors right for the limb shells (the pack is not mirrored).
```

`k_suit_mesh_vertex_max` stays 1 500 if the counts allow (a shelled upper arm: 16 plates of 36, its loft, one shell of 264); raise it with the numbers if not.

## Acceptance criteria (first recipe; restate when re-cut)

1. The light's and the medium's meshes are identical to before.
2. The heavy keeps every scale plate and chevron it had; the shell is added over them and the scales show around every shell plate.
3. Every shell plate is visibly two layers with a gap and stands on visible brackets.
4. The chest's chevron cascade is recognisable with the shell on: its ends show at both sides of the shell.
5. The back is asymmetric: a collar on the right around the utility arm's root, a frame on the left around the large arm's root, with and without a large weapon carried.
6. Both top arms move through their whole range (idle, throw, flag carry, the large weapon drawn and at rest, every hand-over) without a segment passing through the collar, the frame or the ridge.
7. Every vertex is inside or within 0.5 mm of its part's primitive; if the shell growth of open question 1 is taken, every rule-derived input of the heavy is re-solved and every relation test passes unedited.
8. At 50 m the heavy is told from the medium by silhouette, from the front and from the side.
9. `bazel build //...`, `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` pass.
10. Pictures at 1280x720 and 1920x1080: the heavy front, three-quarter, side, back; beside the medium at 5 m and 50 m; the back with a large weapon hanging and drawn, and without one; a grenade throw at windup and release.

## Test contract (first recipe)

- `buildShellPlate`: counts by closed form; every solid closed and outward; the depth bounds; two slabs separated by the gap (no vertex lies strictly between the outer slab's back face and the inner slab's front face; the brackets are behind the inner slab); stripe count, tone and the 45 degree direction; boundary: no stripes, zero gap, zero standoff; the documented empty results.
- `armorLayout`: the new fields are zero or false for the light and the medium; the heavy's other fields are unchanged.
- `buildSuitMeshes`: the added clauses; criterion 1 as equality of the light's and medium's meshes with meshes built with the shell code disabled is not testable from headers, so: the light and medium have no shell solid on any part, and their per-part vertex counts equal the closed forms of PLAN-deep-plates.
- If open question 1 is taken: the proportion relations of PLAN-human-proportions for the heavy, plus "the three shell fields are zero on the light and the medium".
- Smoke: the `tests/render_sim/` mesh-inside-primitive smoke for the heavy with a large weapon, stepped through a draw, a shot and a stow.
- Must not be tested: plate sizes and positions, the frame's shape, picture content.

## Playtest steps (first recipe)

1. Heavy beside medium, all around: the heavy reads as the same armour with a second, cruder layer bolted on, not as a different suit and not as a scaled medium.
   - Wrong: the shell hides the chevrons; the shell reads as one thick slab (no visible gap); generic slabs with nothing showing at their edges (the failure of concept attempt B).
   - Over-corrected: so many shell plates that it reads as a second scale mail.
2. The back: the two top arms look mounted on purpose-built fittings; the left mount reads as a mount also when empty.
3. Draw and stow the large weapon, throw, carry a flag, hand over each pair-carried gun: nothing passes through the mounts or the ridge.
4. Fit: does the heavy's equipment (pack, mounts, arms, stowed and hanging guns, nozzles) read as one design? Name what does not; sizes and places may change.

## Sequencing (first recipe)

1. Layout fields; `buildShellPlate` and its tests.
2. Limb and boot shells, chest shell, chin guard.
3. The pack's mounts and lowered ridge.
4. If taken: the shell growth fields, the heavy's re-solve, in its own commits before step 2.
5. Gates; pictures; art rounds.

## Out of scope / follow-ups

- Thigh shells; knee and elbow guards ("protected joints").
- Shoulder structures "built to carry heavy equipment"; a clavicle bone so they move with the arm.
- Robotic arm, gripper and weapon meshes; a larger utility arm on the heavy.
- The third auxiliary pair of the design language.
- Decals for hazard stripes and markings.
- The Core faction's suits.

## Open questions

Each has my recommendation; none is decided.

1. Room for the shell. (a) Grow the heavy's shelled primitives through new proportion fields and re-solve its derived values (recommended: the drawn heavy stays inside its primitives and gets its bulk where the design wants it). (b) Let shell solids stand outside their part's primitive by a bounded allowance and restate the heavy's clearance promises against grown primitives. (c) Squeeze the heavy's undersuit and scales inward to make room (the limb core becomes about a third of the radius; looks hollow).
2. Thigh shells now or later? Recommended later: "fewer, bigger masses", and the thighs sit beside the swing keys of the hand-overs.
3. The heavy's utility arm "is larger than the Medium's". Today the arm's segment radius and lengths are one constant for all suits, capped by the light's head clearance. Recommended: make them per suit in the modelling data when this plan is re-cut, and give the heavy a thicker arm; it is a data change under the re-solve procedure.
4. Is the left mount frame part of the pack's mesh (simplest, rigid with the chest) or its own part with a pose (needed if it should tilt with the large arm)? Recommended part of the pack first.
5. Hazard stripes without decals: raised strips in the secondary tone (recommended until decals exist), or wait. And with team-fixed main tones, is the stripe colour the team's secondary or a fixed hazard yellow?
6. Does the heavy keep the medium's helmet with a chin guard added, or get its own, more enclosed helmet ("The operator is deeply enclosed")? Recommended chin guard first.
7. After the medium's rounds: did the shoulder thrusters move to shoulder-level pods? If so the heavy's two shoulder nozzles per side and the left mount compete for the same place on top of the left shoulder, and the mount's position has to be decided together with them.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (first values; to be restated).
- [x] No new dependency edge violates MAP.md; no include cycle (none added).
- [x] Simulation invariants in GUIDELINES.md hold (presentation and modelling data only; if question 1 (a) is taken the large-arm firing offset and the throw point move as in PLAN-human-proportions).
- [ ] Acceptance criteria and test contract cover every "In" scope line (to be redone when re-cut).
- [ ] Open questions empty.
