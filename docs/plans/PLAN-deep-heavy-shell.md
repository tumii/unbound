# PLAN-deep-heavy-shell: the heavy's bolted-on outer shell, its dorsal mount frame, and its shoulder pods moved off the arm roots

Status: superseded (developer 2026-10-05: the player-model redesign replaces it; step 1 is docs/plans/PLAN-mannequin-skeleton.md, whose head/neck proportions answer D1 here; step 4 refits the high-detail meshes and may reuse this plan's shell ideas from git history. Do not implement.)
High pair: no (additive presentation meshes, one modelling rule for two pod pairs, one housing component; no sim change; art rounds expected and limited by D5)
Backlog source: none. The developer decided on 2026-09-30 that the planning conversation is the draft. His words, quoted:
- "the heavy version adds the additional ring of tank armor plates together with scaling due to a very large and bulky pilot and larger equipment (backpack etc. are all larger)."
- "I had not a lot of luck with the image generator to show my vision, hence, we shall iterate with the real code. ... It is fine that the last plan will have more iterations, it is furthest in the future and much can change"
- "It all has to fit together in the end, that is the most important part, the exact positioning of each part is not yet final and nothing MUST be kept exaclty where it is ... current positions and sizes (e.g. of backpacks etc.) were engineering choices for a) the bulky body approximation and b) the weapon bounding boxes -> they will also get slicker at some point and thus the clearances will be easier to keep, aux arms can get thinner too"
Re-cut on 2026-10-04 with the developer after PLAN-thruster-housings merged (`e38e08b`) and PLAN-weapon-arm-rails stopped (blocked, unmerged, run log 2026-10-04 O2). Decisions D1–D6 below.
Concept sources:
- `docs/art/deep-core-armor-design-language.md` §3.6 "Deep Heavy: target spec": "Base: the complete Medium suit with every scale plate kept. The Heavy adds armor; it never replaces the Medium's plates." "Outer shell: a few large, clunky add-on plates bolted over the scale armor (appliqué armor). Each shell plate is double-layered. Brackets, standoffs, and clamps must be visible, and the scale plates must show at the shell edges." "Shell coverage: Chest: over the chevrons, which stay visible at the edges. Chin and lower face. Upper arms. Lower legs and boots, with the thighs optional." "Operator's left: an empty heavy-equipment and weapon mount (reinforced frame, hardpoints, interface) sitting on top of the upper back and shoulder, never on the side of the upper arm." "Silhouette hierarchy: outer shell → scale armor → mechanical detail. Use fewer, bigger masses; do not add more small plates." Attempt log: "Attempt B: ... the plates became generic slabs, the chevrons were lost, and it has no second layer. Rejected. The mount frame form is worth keeping."
- Same file §4: "Shell plates need about 2–3× the thickness of scale plates, plus a visible offset gap." "Scale: Medium 2.0 m and Heavy 2.2 m, so the Heavy is only about 10% taller. Its bulk has to come from shape rather than height." §1 classes table, Heavy: "Thick plates and protected joints. The operator is deeply enclosed."
- `csvs/unbound - armors - public summary.csv` rows ",differences,""silhouette of light/medium/heavy armor is distinct, notable difference in size ...""" and ",thrusters,general,""build into armor, no big backpack jetpack; main parts in legs and left/right back of the upper body, smaller thrusters distributed elsewhere""".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Developer decisions (2026-10-04)

- D1 Neck: the heavy's long neck (the developer's finding in this session) is investigated here but **not fixed**: "Postpone to later plan that fixes all 3 armors again for more human proportions". The measurements and causes are under "Out of scope / follow-ups".
- D2 Room for the shell: `armorReach` grows by a shell term on the heavy's shelled parts. No body primitive, proportion or simulation value changes; no re-solve.
- D3 Hazard stripes: "No stripes yet". `buildShellPlate` has no stripe parameter.
- D4 Shoulder pods: today the heavy's `k_shoulder_top` pods sit about 70 mm from both weapon-arm roots, overlapping them. Developer: "if the two pods are arranged diagonally such that the upper (z) one is inner (x) and outer (y), they should be able to share a peanut housing and if the stem is bounding backwards outwards from the pack's edge". The planner's arithmetic showed that a top pod above the pack's top face lies inside the weapon arms' sweep: `k_weapon_fire` 21 mm into the arm, the throw release 6 mm into it. So both pods go below the top face, and the diagonal is kept. Developer: "Take the solution you planned out". The layout is in Design §Pods.
- D5 This is a step, not the end state: "pod housing has been merged with issues and the arm movement one is even blocked. We will start a new plan after this to redesign from body-shape onwards one thing after the other without trying to solve everything at once. I.e., accept artefacts now, assume this is just a step on the forward path". So clearances against arms, guns and stows are **measured and reported, never promised, and never a stop condition**. Fix rounds only for the hard artifacts listed in A11.
- D6 PLAN-weapon-arm-rails is blocked. This plan runs on `main` as it is (old `k_weapon_fire` keyframe, three-finger grippers, trigger boxes) and touches none of that plan's files. The pod layout also clears that plan's new keyframe, should it land later (≥ 26 mm, Design §Pods).

Planner decisions (engineering, no developer call needed):
- P1 No collar on the utility root. On the heavy, segment 1 of the utility arm tilts up to about 55° outward around its root (throw, arm-slot draw). After D4 the right top pod sits 105 mm outboard of that root. A ring around the root would have to be at least 75 mm wide inside, so it cannot fit. It goes to the follow-ups, together with "a larger utility arm" (§3.6 "It is larger than the Medium's").
- P2 The mount frame is part of the pack's mesh (`k_backpack`, chest bone, rigid). It stands on posts over the rounded top of the cushion, in the top face's front-left half, beside the large arm's root.
- P3 No thigh shells (§3.6 "thighs optional"; fewer, bigger masses).
- P4 The chin guard is two shell plates over today's helmet; the helmet itself is unchanged (cheek plates kept).
- P5 Shell geometry and the `5t` reach term: Design §Shell.

## Goal

Today the heavy is the medium's armour on a bigger body; this plan gives it its own identity.
Over its complete scale and chevron armour it gets a few large, double-layered shell plates on visible brackets: chest, upper arms, shins, boots, and a chin guard. On the back's left it gets an empty mount frame beside the large arm.
Its shoulder pods move out of the weapon arms' way into a diagonal pair per side. The pair sits in one housing with a stem into the pack.
This serves TARGET's readable silhouettes: §3.6's "outer shell → scale armor → mechanical detail" and the CSV's "silhouette of light/medium/heavy armor is distinct".

## Scope

- In:
  1. `ArmorLayout` gains `outer_shell` and `dorsal_mount` (true on the heavy only). New `shellCovers(kind)`. `armorReach` gains the shell term and the mount term (`unbound/modelling/suit/armor.hpp`).
  2. `buildShellPlate` (`src/unbound/render/suit_mesh.hpp`): a double-slab plate on four brackets.
  3. `buildOuterShell(suit, part_index)`: the heavy's shell plates (chest, both upper arms, both shins, both boots, two chin-guard plates) and the pack's mount frame. `buildSuitMeshes` appends it to each part's mesh.
  4. `derivedThrusters`: the heavy's `k_shoulder_top` / `k_shoulder_flank` positions (the two-per-side rule) and their static invariants (`unbound/modelling/suit/suit_geometry.hpp`).
  5. `thrusterHousingSolid` / `thrusterHousingDistance`: a holder pod whose yoke base lies outside the pack gets a bridge (the stem) into it (`src/unbound/animation/thruster_housing.*`).
  6. One scene script, pictures for the art critic, and the D5 measurements in the hand-over.
- Out (a coder must not add these):
  - Any change to the light's or the medium's meshes, pods or housings (A4).
  - Any simulation, firing, wire or kernel-hash change. No change to body proportions, eye height, skeleton, arm or carrier roots, stows, keyframes, gun paths, or carrier segment lengths.
  - The neck and head proportions (D1). A collar on the utility root and a larger utility arm (P1). Thigh shells, knee and elbow guards. Hazard stripes and decals (D3). Meshes for robotic arms, grippers or weapons. The third auxiliary pair. The Core faction.
  - Anything from PLAN-weapon-arm-rails (D6).
  - Fixing D5 measurements that come out negative: they are reported, not fixed.
  - Housing performance (ISSUES "Thruster-housings leftovers" (b)).

## Current state (main at `83d6d5e`)

- `unbound/modelling/suit/armor.hpp`:
  - `ArmorLayout` (18 fields). The heavy equals the medium except `plate_thickness` (heavy 10 mm, medium 9 mm), static_asserted with `detail::withPlateThickness`.
  - `scaleMailCovers(kind)`.
  - `armorReach(layout, kind)`: scale layer `4 * scale_thickness` (12 mm) where scale mail covers; plus `5t` on chest and abdomen with chevrons, `4t` on shin and pauldron, `t` on forearm. Heavy today: chest 62, shin 52, upper arm 12, foot 0, head 0, backpack 0 mm.
  - `armorReach` is read by the `buildSuitMeshes` envelope clause and by `exhaustClearsBody`'s per-part flame gap `g` (`src/unbound/animation/thruster_firing.cpp:44`; for `k_neck`, `k_upper_arm`, `k_forearm`, `k_thigh`, `k_shin`, `k_shoulder_joint`).
- `src/unbound/render/suit_mesh.hpp` / `.cpp`:
  - `buildSuitMeshes(suit)`: one mesh per `suitBody` part, in the bone's rest frame (mesh axes `(x, y, z) = (right, up, forward)`).
  - Envelope: every vertex within `armorReach + k_suit_mesh_envelope_tolerance_mm` (0.5) of the part's primitive. Left parts mirror their right twins.
  - `k_suit_mesh_vertex_max` = 24 000.
  - Helmet: dome scaled `(h - 2t)/h`, brow chevron, two cheek plates to a chin point at `k_cheek_chin_y_share` −0.78 h, crest plates. The visor box's bottom is at `h/4` below the head centre.
  - Pack: smooth 17×9 cushion bulging back from the flat front face; the box's top face is not drawn. Dorsal ridge of surface chevrons on the centre line, `scale_width` (50 mm) wide.
  - Builders available: `buildFacetedSolid`, `buildChevron`, `buildTubeShell`, `appendMesh`, `MeshTone` (`k_primary`, `k_secondary`, `k_undersuit`, `k_emissive`).
- `unbound/modelling/suit/suit_geometry.hpp` `derivedThrusters`, two per side (heavy only): `k_shoulder_top` at `(W - r, L.backpack_forward, L.backpack_top + r / 2)`, `k_shoulder_flank` at `(W + r, L.backpack_forward, L.backpack_top - r)`. The heavy has `r` 45 and `W` 300.
- Heavy landmarks (body frame, mm):
  - `backpack_forward` −260, `backpack_rear` −325, top face front edge −195, `backpack_top` 1860, `backpack_bottom` 1360.
  - Utility root `(240, -325, 1860)`. Large arm root `(-240, -195, 1860)` (`derivedCarrierArms`, the top face's front edge).
  - Medium carrier pair roots `(±300, -260, 1860)`, segment radius 25. `k_utility_arm_segment_radius` 35.
- Overlaps this plan removes on the right side (ISSUES "Thruster-pods leftovers" (a)): top pod to utility root 70 mm centre to centre, against the 80 mm the pod and arm radii need. Top pod to medium-pair root 50 mm (needs 70). Its yoke's aft boss sits 13 mm from the utility root. The left side mirrors this against the large root and the left pair root. ISSUES "Thruster-pods leftovers" (b) also records the top and flank pods 1.4 mm into each other.
- `src/unbound/animation/thruster_housing.hpp` (merged `e38e08b`):
  - `ThrusterHousingComponent { pod, kind, center, radius, axis, std::optional<Vec3<double>> bridge_end }`. Today only embedded pods get a `bridge_end`.
  - Holder yoke: bosses at `c ± k_yoke_reach_share r (0, 1, 0)`; base points `k_yoke_base_share r` (1.2 r) behind along `-n`.
  - `thrusterIdleAxis`: `k_shoulder_top` `(0, 0, 1)`, `k_shoulder_flank` `(σ, 0, 0)`.
  - `buildThrusterHousing` promises that each holder pod has a vertex inside the `k_backpack` part.
- STATUS "Human body proportions per suit", the suit-model paragraph (deep plates, second pass, housings). ISSUES "Thruster-housings leftovers", "Plate-second-pass leftovers" (g) ("the heavy's collar reads as a ring of spikes"), "Plate-redesign leftovers" (g) ("thick dark heavy neck"). PLAYTEST §GX, §HE.

## Design

### Modules, files, dependency direction

- `unbound/modelling/suit/armor.hpp` (`//unbound/modelling:suit`): fields, `shellCovers`, `armorReach`. Data leaf, no new include.
- `unbound/modelling/suit/suit_geometry.hpp`: the two-per-side branch of `derivedThrusters`, its Doxygen, and its static invariants.
- `src/unbound/animation/thruster_housing.hpp/.cpp` (`:thruster_firing`): holder bridge. No new include: `thrusterOutsideOf` and `suitBody` are already used for the embedded bridge.
- `src/unbound/render/suit_mesh.hpp/.cpp` (`:suit_mesh`): `buildShellPlate`, `buildOuterShell`, and the append in `buildSuitMeshes`. It reads `suitGeometry(suit).carriers.large_arm.root`, `bodyLandmarks`, `k_utility_arm_segment_radius` and `k_limb_taper`, all already available to it. No new BUILD dep, no new edge. `MAP.md`: one line under render `suit_mesh` naming the two new builders.
- Threads: none. Everything is built once per suit in `buildSuitMeshUpload` (render thread start-up), as today.
- Config, keys, wire, map format: none.

### Shell (`buildShellPlate`, `buildOuterShell`)

A shell plate (plate frame: `u` along `along`, `v` along `side = normal × along`, depth `d = normal · (p - center)`, `center` the outer face's centre):
- Outline: the octagon `|u| <= hl`, `|v| <= hw` with each corner cut by `c = min(hl, hw) / 4` (vertices `(±hl, ±(hw - c))`, `(±(hl - c), ±hw)`).
- Outer slab: the outline extruded over `d ∈ [-t, 0]`. Inner slab: over `d ∈ [-2t - gap, -t - gap]`.
- Four brackets: square posts of side `2t` centred at `(u, v) = (±(hl - c/2 - 2t), ±(hw - c/2 - 2t))`, over `d ∈ [-2t - gap - standoff, -t]`. Each runs from the outer slab's back face, through the gap and the inner slab, to `standoff` behind the inner slab. So they hold both layers, and the gap shows between the posts.
- Counts: each slab is a hard-edged octagonal prism (48 vertices, 28 triangles); each bracket a hard-edged box (24, 12). Total 192 vertices, 104 triangles, all `k_primary`.

Placement. `A = armorLayout(suit)`, `t = A.plate_thickness`, `S = 4 * A.scale_thickness`, `d0 = armorReach(A, kind) - 5t` (the reach of the part's armour without the shell). Every plate has `thickness = t` and `gap = t`. So the outer face lies `4t` beyond `d0` (a clearance `t` + inner slab + gap + outer slab). The `5t` reach term adds `t` for a flat plate's edges over a round part. Mesh frame as `buildSuitMeshes`:

| Part (right twin; the left mirrors) | `center` | `normal` | `along` | `hl` | `hw` | `standoff` |
|---|---|---|---|---|---|---|
| `k_chest` (box centre `c`, half `(hx, hy, hz)`) | `c + (0, -t/2, hz + d0 + 4t)` | `(0, 0, 1)` | `(0, 1, 0)` | `hy - t/2` | `3 hx / 5` | `d0 + t - S` |
| `k_upper_arm` (`a`→`b`, radius `R`, `L`, `u`; `o` = `+x` made orthogonal to `u`) | `a + u (23 L / 40) + o (R + d0 + 4t)` | `o` | `u` | `13 L / 40` | `R / 2` | `d0 + t - S + (1 - k_limb_taper) R` |
| `k_shin` (`a` knee→`b` ankle, `R`, `L`, `u`; `f` = `+z` made orthogonal to `u`) | `a + u (L / 2) + f (R + d0 + 4t)` | `f` | `u` | `2 L / 5` | `R / 2` | `d0 + t - S + (1 - k_limb_taper) R` |
| `k_foot` (box centre `c`, half `(hx, hy, hz)`) | `c + (0, hy + 4t, 3 hz / 4)` | `(0, 1, 0)` | `(0, 0, 1)` | `hz / 4` | `3 hx / 5` | `t` |
| `k_head`, two plates (head centre `c`, radius `h`; `α` 15°, `β` 30°) | `c + n (h + 4t)`, `n = (sin α cos β, -sin β, cos α cos β)` | `n` | `(cos α, 0, -sin α)` | `3 h / 10` | `h / 4` | `3 t / 2` |

Each placement in words:
- Chest: the plate spans from the top chevron's ends (`t` below the top face) to the box's bottom face. It is three fifths of the chest's half width wide, so the cascade's wing ends (span 0.9, 0.7 for the neck chevron) show at both sides. The brackets end on the scale mail's surface.
- Upper arm: the plate covers the segment from `L/4` (below the pauldron, whose box ends `4/5` of the joint radius below the shoulder) to `9L/10`, on the outer side.
- Shin: the plate covers `[L/10, 9L/10]` on the front, half as wide as the shin chevrons' wings, so their ends show at both sides. Boot and ankle pods are at the rear and the outer ankle.
- Foot: the plate covers the front quarter of the toe half on top of the boot. It ends 9 mm or more ahead of the shin armour's front at the ankle (heavy).
- Head (chin guard): two plates. On the heavy their inner edges meet within about 1 mm of the mirror plane, as a shallow V. They span from about 60 mm to 130 mm below the head centre, so they sit under the visor's bottom (`h/4` below the centre) and over the cheek plates' chin point. The brackets reach back to the cheek plates' outer face. The second (left) plate is the first mirrored in `x`, appended after it.

Envelope check (heavy, by hand; the envelope test is the authority):

| Part | Outer face / furthest corner | Allowed (`d0 + 5t`) |
|---|---|---|
| Chest | flat, outer face 102 mm out | 112 |
| Upper arm | corner `sqrt(137² + 42.5²) - 85` = 58.4 | 62 |
| Shin | corner `sqrt(191² + 49.5²) - 99` = 98.3 | 102 |
| Foot | 40 | 50 |
| Chin plate | corner `sqrt(190² + 45² + 37.5²) - 150` = 48.8 | 50 |

`hl`, `hw`, `α` and `β` are first values. If the envelope test fails for a plate, the coder shrinks that plate's `hl` or `hw` and records the value in `buildOuterShell`'s Doxygen; the reach term is never raised.

### Dorsal mount frame (`k_backpack`, `A.dorsal_mount`)

Body-frame quantities, mapped into the chest bone's mesh frame as the rest of the pack:
- `R_L = suitGeometry(suit).carriers.large_arm.root`, `W = backpack_half.right`, `Lm = bodyLandmarks(p)`, `s = k_utility_arm_segment_radius`.
- Rectangle `x ∈ [x_o, x_i]`, `forward ∈ [y_b, y_f]`:
  - `x_o = R_L.right + s + 2t` (the outer rail clears the large arm's segment surface by `t`);
  - `x_i = -W / 5` (clear of the dorsal ridge by more than 20 mm);
  - `y_b = Lm.backpack_forward` (the top face's centre line);
  - `y_f = R_L.forward - t` (the front rail inside the top face's front edge).
  - Heavy: `x ∈ [-185, -60]`, `forward ∈ [-260, -205]`.
- Four rails: hard-edged boxes of square section `2t`, centred on the rectangle's edges with their bottom at `Lm.backpack_top`, each as long as its edge plus `2t`.
- Four posts (the hardpoints): hard-edged boxes of square section `3t`, centred on the rectangle's corners, from `Lm.backpack_top - backpack_half.up / 2` (inside the cushion) up to `Lm.backpack_top + 3t`.
- 192 vertices, 96 triangles, all `k_primary`. Nothing on the right side.

Why it reads as a mount (§3.6, "reinforced frame, hardpoints, interface ... sitting on top of the upper back"): the large arm's root stands just outboard of the outer rail. The arm's segments never move inward (every large-arm keyframe tilts back or outward), so the frame lies off their sweep. At idle, segment 1 passes over the rear rail about 65 mm above it.

### Pods (D4)

`derivedThrusters`, two per side (only the heavy uses it), right twins, `r = pod_radius`, `W = backpack_half.right`, `L = bodyLandmarks(p)`:
- `k_shoulder_top` at `(W + r, L.backpack_rear, L.backpack_top - r)`; heavy `(345, -325, 1815)`.
- then `k_shoulder_flank` at `(W + 2 r, L.backpack_forward, L.backpack_top - 5 * r / 2)`; heavy `(390, -260, 1748)`.

So per side the upper pod is inner, higher and further back (the developer's diagonal). Both lie below the pack's top face, under the sweep of segment 1 of the weapon arms.

Planner arithmetic, heavy, rest pose (the probe re-measures these, D5). Margins are surface to surface:
- Utility arm segment 1: the right top pod is ≥ 26 mm away in every keyframe: `k_idle`, `k_weapon_idle`, `k_fling_ready`, `k_release_level`, `k_follow_through_level`, `k_flag_carry`, `k_hold_in_view`, `k_weapon_fire` (both today's 20° and the rails plan's 45° form).
- Medium pair root: 21 mm.
- Top pod to flank pod: centres 104 mm apart (the radii need 90).
- Large root to the left pair: 172 mm, centre to centre.
- Not settled by hand (D5: measured, reported): the medium pair's first segment where it crosses the pack's rear edge (≈ −6 mm if it runs level), and the stowed guns behind the rear face.

Static invariants added to `k_suit_geometries`' list (two-per-side rows):
- the top pod's `right` is less than the flank's, its `forward` less, and its `up` greater;
- both `up < backpack_top`;
- `top.right >= backpack_half.right + radius`.

The existing `k_shoulder_flank` clause (`right >= W + r`) and the pairwise-distance clause still hold.

### Housing stem (holder bridge)

In `thrusterHousingSolid`, for a `k_holder` pod: with `m = c - k_yoke_base_share r n` (the yoke base's midpoint) and `o = thrusterOutsideOf(P, m)` for `P` the `k_backpack` part, when `o > 0` the pod gets `bridge_end = m + w * min(|q - m|, o + k_housing_mount_overlap_share r)`. Here `q = P.a` (the box centre) and `w` is the unit direction from `m` to `q`.

`thrusterHousingDistance` adds, for such a holder, the capsule of radius `k_housing_bridge_share r` from `m` to `bridge_end` into the component's minimum. The solid's box grows by that capsule.

On today's table:
- The light's and medium's single `k_shoulder` pods have their base inside the pack, so no bridge. The medium is 3.9 mm inside.
- The heavy's moved top and flank pods both get one. Their stems run inward and down from bases about 67 mm apart, so the two 40 mm capsules fuse into one stem (the "peanut").
- The stem code is inert on the current (pre-move) heavy table: both bases lie inside the pack. So it lands before the pods move.

Flame clearance, unchanged in rule:
- The stems are housing, so they are obstacles on the flame axis (`exhaustClearsBody`).
- The flank pod's straight-down axis passes its own stem 13.5 mm clear, the top pod's stem 38 mm clear.
- The `g` term grows by `5t` on the heavy's upper arms and shins (through `armorReach`), so the heavy's clearance tables change. That is presentation only, rebuilt at start-up.

### Numbers

| Constant / value | Value | Source | Lives in |
|---|---|---|---|
| shell term in `armorReach` | `5 * plate_thickness` on `shellCovers` kinds with `outer_shell` | D2; §4 "2–3× the thickness ... plus a visible offset gap" (two slabs and a gap of `t` = 3t, the clearance `t`, plus `t` for flat-on-round, P5) | `armor.hpp` |
| mount term | `3 * plate_thickness` on `k_backpack` with `dorsal_mount` | the posts' height above the top face | `armor.hpp` |
| slab thickness, gap | `plate_thickness`, `plate_thickness` | §4, P5 | `buildOuterShell` |
| corner cut | `min(hl, hw) / 4` | engineering (outline reads as bolted plate, not slab; attempt B) | `buildShellPlate` |
| bracket section | `2 * thickness` square | engineering (visible at 3.5 m on a 10 mm plate) | `buildShellPlate` |
| plate sizes (table above) | chest `3/5` width, limbs `R/2`, spans `[L/4, 9L/10]`, `[L/10, 9L/10]`, toe quarter | engineering first values; chevron ends must show (§3.6) | `suit_mesh.cpp` constants with `\brief` naming the source |
| chin guard angles | `α` 15°, `β` 30° | engineering: plates meet at the centre line, below the visor box | `suit_mesh.cpp` |
| frame rectangle, rail `2t`, post `3t` | Design §Dorsal | engineering, from `R_L`, `W`, landmarks | `suit_mesh.cpp` |
| pod positions | Design §Pods | developer D4 | `suit_geometry.hpp` |

### Public API sketch

```cpp
// unbound/modelling/suit/armor.hpp

struct ArmorLayout {
    // ... the 18 existing fields unchanged, then:
    /// \brief The heavy's bolted-on outer shell kit (chest, upper arms, shins, boots, chin guard;
    ///   `buildOuterShell`). Only with `scale_mail` and `chest_chevrons > 0`.
    bool outer_shell;
    /// \brief The empty equipment mount frame on the pack's top left, beside the large arm's root
    ///   (`buildOuterShell` on `k_backpack`).
    bool dorsal_mount;
};
// k_armor_layouts: light and medium `false, false`; heavy `true, true`.

/// \brief (armorLayout \detail amended) ... `outer_shell` only with `scale_mail` and
///   `chest_chevrons > 0`. Across suits: ... the light and the medium have neither `outer_shell`
///   nor `dorsal_mount`; the heavy has both and equals the medium in every other field but
///   `plate_thickness`, which is not smaller. (Static_asserted.)
[[nodiscard]] constexpr ArmorLayout armorLayout(suit::SuitType suit);

/// \brief Whether a part of `kind` carries a shell plate on a suit whose layout has
///   `outer_shell`: true for `k_chest`, `k_upper_arm`, `k_shin`, `k_foot`, `k_head` (developer's
///   design language §3.6: chest, upper arms, lower legs and boots, chin and lower face); false
///   for every other kind.
[[nodiscard]] constexpr bool shellCovers(BodyPartKind kind);

/// \brief (changed) ... the reach documented so far, plus `5 * plate_thickness` when
///   `layout.outer_shell && shellCovers(kind)` (the shell: a clearance, two slabs and a gap of one
///   plate thickness each, and one more for a flat plate's edges over a round part), plus `3 *
///   plate_thickness` for `k_backpack` when `layout.dorsal_mount` (the mount's posts above the top
///   face). Pure integer arithmetic.
[[nodiscard]] constexpr MilliMeterI32 armorReach(ArmorLayout const& layout, BodyPartKind kind);
```

```cpp
// src/unbound/render/suit_mesh.hpp

/// \brief A double-layer shell plate on four brackets (mm, mesh space). `center` is the centre of
///   the outer slab's outer face; `normal` points out of the plate; `along` is the plate's long
///   axis `u`; `v` runs along `cross(normal, along)`.
struct ShellPlateShape {
    std::array<float, 3> center{};
    std::array<float, 3> normal{};
    std::array<float, 3> along{};
    float half_length = 0.0f;  ///< `hl`, along `along`
    float half_width = 0.0f;   ///< `hw`, along `cross(normal, along)`
    float thickness = 0.0f;    ///< `t`, each slab's
    float gap = 0.0f;          ///< between the slabs
    float standoff = 0.0f;     ///< how far the brackets reach behind the inner slab
};

/// \brief The plate's two slabs and four brackets as six separate closed, hard-edged solids, all
///   `k_primary`.
/// \pre `normal` and `along` unit and orthogonal; `gap >= 0`; `standoff >= 0`; every field
///   finite.
/// \detail Empty when `thickness <= 0` or `min(half_length, half_width) < 3.5 * thickness` (the
///   brackets would not fit apart). Otherwise, with `d = dot(normal, p - center)`, `c =
///   min(hl, hw) / 4`:
///   - outline: the octagon `|u| <= hl`, `|v| <= hw` with every corner cut by `c` (corners
///     `(±hl, ±(hw - c))`, `(±(hl - c), ±hw)`);
///   - outer slab: the outline over `d in [-t, 0]`; inner slab: the outline over `d in [-2t -
///     gap, -t - gap]`; each an octagonal prism with its own vertices per face (48 vertices, 28
///     triangles);
///   - four brackets: boxes of square section `2t` centred at `(u, v) = (±(hl - c/2 - 2t), ±(hw -
///     c/2 - 2t))` (order: `(+, +)`, `(+, -)`, `(-, +)`, `(-, -)`), over `d in [-2t - gap -
///     standoff, -t]` (24 vertices, 12 triangles each), so each lies inside the outline and
///     touches both slabs;
///   - order: outer slab, inner slab, brackets;
///   - 192 vertices, 104 triangles; every face's normal is its unit outward normal; every solid
///     counter-clockwise seen from outside; every vertex has `d` in `[-(2t + gap + standoff), 0]`
///     and lies inside the outline (its `(u, v)` within 1e-3 mm of the octagon); with `gap > 0` no
///     vertex has `d` strictly between `-t - gap` and `-t` except bracket vertices.
///   Deterministic.
[[nodiscard]] EntityMeshData buildShellPlate(ShellPlateShape const& plate);

/// \brief The outer-shell and mount solids of part `part_index` of `suitBody(suit)`, in that
///   part's bone frame (as `buildSuitMeshes`). Empty unless `armorLayout(suit).outer_shell` and
///   `shellCovers(kind)`, or `kind == k_backpack` and `armorLayout(suit).dorsal_mount`.
/// \pre `suit` valid; `part_index < suitBody(suit).size()`.
/// \detail With `A = armorLayout(suit)`, `t = A.plate_thickness`, `S = 4 * A.scale_thickness`,
///   `d0 = armorReach(A, kind) - 5t`, every plate `buildShellPlate` with `thickness = t`, `gap = t`:
///   - `k_chest`: one plate, `center = c + (0, -t/2, hz + d0 + 4t)`, `normal (0, 0, 1)`, `along
///     (0, 1, 0)`, `hl = hy - t/2`, `hw = 3 hx / 5`, `standoff = d0 + t - S` (box centre `c`, half
///     sizes `(hx, hy, hz)` in mesh axes);
///   - `k_upper_arm` (right part; `R`, `L`, `u` from `a` to `b`, `o` = `+x` made orthogonal to
///     `u`): one plate, `center = a + u 23L/40 + o (R + d0 + 4t)`, `normal o`, `along u`, `hl =
///     13L/40`, `hw = R/2`, `standoff = d0 + t - S + (1 - k_limb_taper) R`;
///   - `k_shin` (right part; `f` = `+z` made orthogonal to `u`): one plate, `center = a + u L/2 +
///     f (R + d0 + 4t)`, `normal f`, `along u`, `hl = 2L/5`, `hw = R/2`, standoff as the upper
///     arm's;
///   - `k_foot` (right part): one plate, `center = c + (0, hy + 4t, 3hz/4)`, `normal (0, 1, 0)`,
///     `along (0, 0, 1)`, `hl = hz/4`, `hw = 3hx/5`, `standoff = t`;
///   - `k_head` (centre `c`, radius `h`): two plates, the first with `n = (sin 15° cos 30°, -sin
///     30°, cos 15° cos 30°)`, `center = c + n (h + 4t)`, `along (cos 15°, 0, -sin 15°)`, `hl =
///     3h/10`, `hw = h/4`, `standoff = 3t/2`; the second the first mirrored in `x`;
///   - `k_backpack`: eight hard-edged boxes (rails, then posts) of the mount frame: with `R_L =
///     suitGeometry(suit).carriers.large_arm.root`, `W = backpack_half.right`, `Lm =
///     bodyLandmarks(body_proportions)`, `s = k_utility_arm_segment_radius`, the rectangle `x in
///     [R_L.right + s + 2t, -W/5]`, `forward in [Lm.backpack_forward, R_L.forward - t]` (body
///     frame); four rails of square section `2t` on its edges, bottom at `Lm.backpack_top`, each
///     `2t` longer than its edge; four posts of square section `3t` on its corners from
///     `Lm.backpack_top - backpack_half.up / 2` to `Lm.backpack_top + 3t`; 192 vertices, 96
///     triangles; every vertex at `right < 0` (left of the mirror plane);
///   - a left part's result is its right twin's mirrored in `x` (positions and normals negated in
///     `x`, every triangle's second and third index swapped);
///   - only `k_primary` vertices; every solid closed and counter-clockwise from outside; every
///     vertex within `armorReach(A, kind) + k_suit_mesh_envelope_tolerance_mm` of the part's
///     primitive (the envelope of `buildSuitMeshes`).
///   Vertex counts: 192 per plate, so chest, each upper arm, shin and foot 192, head 384, backpack
///   192; 0 for every other part and for every part of a suit without the flags. Deterministic.
[[nodiscard]] EntityMeshData buildOuterShell(suit::SuitType suit, std::size_t part_index);

/// \brief (buildSuitMeshes \detail, one clause added) ... every part's mesh ends with
///   `buildOuterShell(suit, i)`, appended after everything above, vertex for vertex (so a part's
///   last `buildOuterShell(suit, i).vertices.size()` vertices are exactly it, its indices offset
///   by the vertices before it). The general clauses (envelope with the changed `armorReach`,
///   hard edges, mirror) cover it.
```

```cpp
// unbound/modelling/suit/suit_geometry.hpp (derivedThrusters \detail, the two-per-side line)

///   ... 2 per side: `k_shoulder_top` at `(W + r, L.backpack_rear, L.backpack_top - r)`, then
///   `k_shoulder_flank` at `(W + 2 * r, L.backpack_forward, L.backpack_top - 5 * r / 2)`: a
///   diagonal pair outside the pack's top corner, the upper pod inner and further back, both
///   below the top face so the weapon arms' first segments sweep above them; one housing with a
///   stem into the pack carries both (developer 2026-10-04, PLAN-deep-heavy-shell D4; was
///   `(W - r, ..., top + r / 2)` and `(W + r, ..., top - r)`, which overlapped the arm roots).
// k_suit_geometries' static list gains, for a row with two shoulder pods per side: the top pod's
// right < the flank's, forward < the flank's, up > the flank's; both up < backpack_top; the top's
// right >= backpack_half.right + radius.
```

```cpp
// src/unbound/animation/thruster_housing.hpp

/// \brief (ThrusterHousingComponent) ... and the bridge's inner end (`bridge_end`) for an embedded
///   pod whose centre lies outside its mount or a holder pod whose yoke base lies outside the
///   pack; empty otherwise.

/// \brief (thrusterHousingSolid \detail, added) ... for `k_holder`, with `m = c -
///   k_yoke_base_share r n` and `o = thrusterOutsideOf(P, m)`, `P` the `k_backpack` part of
///   `suitBody(suit)`: when `o > 0`, `bridge_end = m + w * min(|q - m|, o +
///   k_housing_mount_overlap_share r)` with `q = P.a` (the box centre) and `w` the unit direction
///   from `m` to `q` (no bridge when `q == m`). The box also covers the bridge's end points grown
///   by `k_housing_bridge_share r`. On the suit tables exactly the heavy's `k_shoulder_top` and
///   `k_shoulder_flank` pods have a holder bridge.

/// \brief (thrusterHousingDistance(solid, p) \detail, the holder item) ... `Y` the minimum of the
///   bosses', arms' and base's distances and, when `bridge_end` is set, the distance from the
///   capsule of radius `k_housing_bridge_share r` from `m` to `bridge_end`.

/// \brief (thrusterHousingDistance(suit, p, bone) \detail) ... plus, when an embedded pod's centre
///   is outside its mount or a holder's yoke base `c - k_yoke_base_share r n` is outside the pack,
///   a bridge capsule of radius `k_housing_bridge_share r` ending `k_housing_mount_overlap_share
///   r` inside it (exact for the pack's box away from its taper) ... (rest unchanged; the far
///   bound already adds the bridge length).
```

`buildThrusterHousing`'s contract is unchanged; its existing clause "for each holder pod at least one vertex lies inside the `k_backpack` part" must keep holding on the moved heavy pods through the stem.

## Acceptance criteria

- A1. `armorLayout`: light and medium have `outer_shell == dorsal_mount == false`; the heavy has both true. All static_asserts in `armor.hpp` hold, including the amended heavy-equals-medium one and "`outer_shell` only with `scale_mail` and `chest_chevrons > 0`". `shellCovers` and `armorReach` follow the API sketch for every suit × every `BodyPartKind`.
- A2. `buildShellPlate` meets its contract: counts, order, solids, depth bounds, outline, gap, and the documented empty results.
- A3. `buildOuterShell` meets its contract for all 3 suits × every part index. `buildSuitMeshes(suit)[i]` ends with exactly `buildOuterShell(suit, i)`. The existing `buildSuitMeshes` envelope test passes for every suit with the changed `armorReach`, without loosening the test.
- A4. The light's and medium's `buildSuitMeshes`, `buildThrusterHousing` (every bone) and clearance tables are bit-identical to `main`. The coder confirms with a throwaway comparison before and after (not committed) and states it in the hand-over.
- A5. `derivedThrusters` gives the heavy's shoulder pods the positions of Design §Pods, and the new static invariants hold. Every other pod of every suit is unchanged.
- A6. The heavy's `k_shoulder_top` and `k_shoulder_flank` components have a `bridge_end`; no other holder does. `buildThrusterHousing(heavy, k_chest)` keeps its whole contract, including a vertex inside the `k_backpack` part for each holder pod.
- A7. `ThrusterAimSmokeTest`'s three cases (`JettingUpFiresEveryMainAndShoulderPodWithinTheCone`, `ExhaustingStraightDownFiresEveryMainAndShoulderPod`, `ExhaustingDownAndForwardFiresEveryMainAndShoulderPod`) still pass unchanged. In every suit, every main, `k_shoulder` and `k_shoulder_flank` pod fires in those cases, and the innermost main pair fires exactly along `(0, 0, -1)`.
- A8. No simulation change: the kernel identity hash is unchanged, `scene_trace` is unchanged, `tools/run_tests.sh` is green and `python3 scripts/unused_deps.py --check` is clean.
- A9. Every new number has a `\brief` naming its source (Numbers table). `MAP.md` names `buildShellPlate` and `buildOuterShell` under render `suit_mesh`.
- A10. The D5 measurements are in the hand-over, as a table of worst margins in mm (negative = overlap), each with its case. They are recorded, not promised. All at level aim, rest pose, the default heavy loadout (as the scene viewer spawns it: mortar drawn, arm item grenade), plus `--arm-item weapon` with the railgun in the arm slot:
  - (a) Each moved pod's ball and the housing solid (`thrusterHousingDistance(heavy, ·, k_chest)`) against the segment axes (minus segment radius):
    - of the utility arm in `k_idle`, `k_weapon_idle`, `k_fling_ready`, `k_release_level`, `k_follow_through_level`, `k_flag_carry`, `k_hold_in_view`, `k_weapon_fire`;
    - of the large arm in `k_weapon_idle` and `k_weapon_fire`;
    - of the medium pair's members at rest.
  - (b) The same against the stowed guns' boxes at rest.
  - (c) The mount frame's boxes against the large arm's segment axes in its keyframes and through a mortar draw (switch to 1, then back to 4).
  - (d) The chest shell and chin-guard plates against every heavy-legal held gun's `firingWeaponPose` box at pitch −45, 0 and +45.
  - (e) The chin guard against the mortar's draw path.
- A11. Pictures exist (Playtest scene script) for the art critic. Fix rounds happen only for hard artifacts in this plan's new geometry:
  - a hole, an inverted face, or a missing face on a shell, mount or stem;
  - a shell plate z-fighting with the armour under it;
  - a shell plate or frame visibly floating, with no bracket or post reaching its part;
  - a stem not entering the pack;
  - a moved pod floating off its housing.
  Taste findings, proportion findings (the neck included, D1) and crossings with arms or guns go to ISSUES (D5).

## Test contract

Assert relations taken from named constants and functions. Never assert literal plate sizes, angles or positions, and never `plate_thickness` values.

`shellCovers(kind)`: true for exactly `k_chest`, `k_upper_arm`, `k_shin`, `k_foot`, `k_head` (every `BodyPartKind`).

`armorLayout`: for every suit `outer_shell == dorsal_mount`; false for light and medium, true for heavy. The heavy, with `plate_thickness`, `outer_shell` and `dorsal_mount` set to the medium's, equals the medium.

`armorReach(layout, kind)` over every suit × every kind:
- with both flags cleared it equals the pre-plan formula (the existing test helper);
- with `outer_shell` it is larger by exactly `5 * plate_thickness` where `shellCovers(kind)` holds, and equal otherwise;
- with `dorsal_mount` it is larger by exactly `3 * plate_thickness` for `k_backpack` only.

Build the layouts from `armorLayout(...)` with the flags toggled in a copy.

`buildShellPlate`, on hand-built shapes (`normal` ±x, ±y, ±z and one oblique pair; `along` orthogonal):
- Classes: `gap > 0, standoff > 0`; `gap == 0`; `standoff == 0`; `half_length < half_width` and `>`.
- Counts are 192 and 104. Six closed solids, each with positive enclosed volume. Every normal is unit. Every vertex is `k_primary`.
- Every vertex has `d ∈ [-(2t + gap + standoff), 0]` and lies within the octagon (1e-3 mm). Some vertex has `d == 0`, and some has `d == -(2t + gap + standoff)` (the bracket feet).
- With `gap > 0`, the only vertices strictly between `-t - gap` and `-t` are bracket vertices (the bracket solids are the last four, 96 vertices).
- Boundaries: `min(hl, hw) == 3.5 t` gives a non-empty mesh; slightly below gives empty; `thickness == 0` gives empty.
- Determinism: two calls give identical meshes.
- Do not test non-unit or non-orthogonal axes, or negative `gap` or `standoff` (undefined).

`buildOuterShell(suit, i)`, every suit × every part index:
- Empty for the light and the medium. On the heavy, empty exactly for parts whose kind is neither a `shellCovers` kind nor `k_backpack`.
- Heavy counts: 192 per `shellCovers` part except the head (384), and the backpack 192 (relations to `buildShellPlate`'s 192).
- A left part's result equals its right twin's mirrored (x negated, winding swapped).
- Every vertex lies within `armorReach + k_suit_mesh_envelope_tolerance_mm` of the part's primitive (reuse the envelope helper).
- Chevron ends show:
  - on the heavy's chest, some chest-cascade vertex of `buildSuitMeshes` lies at `|x|` greater than every chest-shell vertex's `|x|`, on each side;
  - on the shin, likewise for the shin chevrons.
- Backpack: every vertex has body-frame `right < 0`. Every vertex lies outside the housing solid (`thrusterHousingDistance(heavy, p, k_chest) > 0`, the vertex mapped to the body frame). The post vertices reach below `bodyLandmarks(...).backpack_top`.
- Every chest, limb and boot plate vertex lies at a distance of at least `armorReach(A, kind) - 5t` from the primitive or inside it (the plate stands outside the old armour's reach, apart from its brackets). Assert it on the outer slab's 48 vertices only.

`buildSuitMeshes`: for every suit and part, the last `buildOuterShell(suit, i).vertices.size()` vertices equal `buildOuterShell(suit, i)`'s vertices.

`derivedThrusters` / `suitThrusters(k_heavy)`:
- The top and flank pods sit at the documented formula of `backpack_half`, `pod_radius` and `bodyLandmarks`.
- The diagonal relations hold (inner, further back, higher); both are below `backpack_top`; the pods are mirror pairs.
- Light and medium entries equal their pre-plan formula (single `k_shoulder`).

`thrusterHousingSolid`:
- The heavy's top and flank components have `bridge_end`; every light and medium holder has none.
- Each holder `bridge_end` lies inside the `k_backpack` part (`thrusterOutsideOf < 0`) and on the segment from `m` toward the pack's centre.

`thrusterHousingDistance`:
- Negative at the midpoint of each heavy holder bridge.
- The existing consequences (recess, bosses, far bound with bridge length, mirror, Lipschitz) re-run on the moved pods.
- At the midpoint between the two heavy stems' start points `m` (top and flank, same side) it is negative: the stems fuse into one solid.

Smoke (through the app's entry point): build `buildSuitMeshUpload`'s inputs for the heavy, i.e. `buildSuitMeshes(heavy)`, `buildThrusterHousing(heavy, k_chest)` and `buildThrusterClearance(heavy, 3000 mm)`. Check:
- A7's three `ThrusterAimSmokeTest` cases;
- every part within `k_suit_mesh_vertex_max`;
- the pack mesh's mount frame and the chest housing share no vertex inside each other's solid (frame vertices outside the housing solid).

Must not be tested: plate sizes, angles, the frame rectangle's numbers, any D5 margin, picture content, which non-required pods fire, exact clear directions found by probing (memory note "tests enforce behavior"). Existing tests that pin the heavy's old top or flank pod positions or their clear directions are rewritten against the new rule, not kept.

## Playtest steps

Settings: `./play --host`, `configs/default.graphics.cfg` defaults (`suit_model = mesh`, `body_motion = on`), 1920×1080. Pick Heavy on the loadout screen and press Z for third person.

1. Stand, then orbit the camera all around (mouse; wheel to dolly in).
   - Correct: the heavy reads as the medium's armour with a second, cruder layer bolted on. There is one big plate on the chest with the chevron ends showing at its sides, one on the outside of each upper arm, one down the front of each shin, one on each toe, and a two-part chin guard under the optics. Every plate is visibly two layers with a gap, standing on four posts.
   - Wrong: the chevrons hidden; a plate reading as one thick slab (no gap); plates floating with nothing holding them; a plate cutting into the visor.
   - Over-corrected: so many plates that it reads as a second scale mail.
2. From behind and above (jet up a little, look down at your own back in third person).
   - Correct: on the pack's top left, beside the large arm, a small rectangular frame on four posts, empty. The right side has none. At each upper back corner sit two pods diagonally (upper inner and further back, lower outer), in one housing whose stem runs into the pack corner.
   - Wrong: a pod or housing through an arm's root; a frame or post through the large arm.
3. Draw the mortar (4), switch to 1 and back; throw a grenade (F); carry a flag; strafe and jet.
   - Correct: the arms move over the pods and beside the frame.
   - Accepted for now (D5): a gun or arm crossing a shell plate, the frame or a housing. Name each crossing you see; it goes to the body-shape plan.
4. Jet straight up, then forward. The outer shoulder pods still fire; no flame starts inside a housing or a stem.
5. Spectate a heavy next to a medium (Keypad 3) at about 50 m. Can you tell them apart by silhouette from the front and from the side? Report yes or no; it is not a pass/fail gate here.
6. Not this plan (D1): the neck still shows long between chest and helmet. Do not report it as a regression.

Scene script `tools/scene_viewer/scenes/heavy_shell_a.sh`. Comments carry Correct and Wrong as above. It runs the already-built `bazel-bin/tools/scene_viewer/scene_viewer`, out dir `${1:-generated/sv/deep-heavy-shell}/<name>`, at `--size 1280x720` and `--size 1920x1080`:
- `bare_<camera>`: `--suit heavy --weapons melee,none,none,none,none,none --camera front|side|back --distance 3500 --at 100`, plus `--camera top --distance 1500 --at 100`.
- `three_quarter`: `--suit heavy --weapons melee,none,none,none,none,none --camera front --distance 3500 --do "look:45,0@0" --at 400`.
- `close_<camera>`: `--suit heavy --weapons melee,none,none,none,none,none --camera front|side --distance 1500 --at 100` (chin guard, chest).
- `loadout_<camera>`: `--suit heavy --camera side|back|top --distance 3500 --at 100` (default loadout, mortar drawn), then `--do "switch:1@0" --at 400` (mortar hanging).
- `draw`: `--suit heavy --camera side --distance 3500 --do "switch:1@0,switch:4@300" --at 250,340,370,450`.
- `throw`: `--suit heavy --camera back --distance 3500 --do "throw@100" --at 150,250,350,450`.
- `lineup_<distance>`: `--suit medium --agent "suit=heavy,y=-2500" --camera front|side --distance 5000|50000 --at 100`.
- `before_<camera>`: the same `bare_*` and `loadout_*` shots on a `main` build, for comparison. Shoot them first and keep them beside the others.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own. A step that changes a contract updates or rewrites the tests that pinned the old one in the same commit. The tester starts after step 4.

1. `armor.hpp`:
   - add `outer_shell` and `dorsal_mount` (all three rows: light and medium false, heavy true); add `shellCovers`; change `armorReach`; update the static_asserts and `armor_test.cc`'s expected-reach helper.
   - `buildSuitMeshes` is unchanged, so its envelope test still passes (reach only grew).
   - The heavy's thruster clearance tables change through `g`: update any test that pinned a heavy upper-arm or shin clearance value. A7 must still hold here.
2. `buildShellPlate` and `ShellPlateShape` in `suit_mesh.hpp/.cpp`, with a minimal coder test of counts and closure. Nothing calls it yet.
3. `buildOuterShell`, and `buildSuitMeshes` appends it; Doxygen as sketched.
   - Run the envelope test. Shrink a plate per Design §Shell if it fails, never the reach.
   - Throwaway A4 comparison for light and medium.
4. Housing stem: `thruster_housing.hpp/.cpp` holder bridge and Doxygen. It is inert on the current heavy table (both bases inside the pack), so every housing test stays green.
5. Pods: `derivedThrusters`' two-per-side branch, its Doxygen and the new static invariants. Rewrite the tests that pinned the old heavy top or flank pods. A6 and A7 hold here.
6. Probe (throwaway, not committed) for A10. Scene script and pictures (shoot `before_*` from `main` first). `MAP.md` line. Hand-over with the A10 table and the A4 statement.

Parallel: disjoint from PLAN-weapon-arm-rails' files (its branch touches `arm_rig.hpp`, `arm_pose.hpp`, `carrier_arm_pose.*`, `gripper_pose.hpp`, `weapon_motion.hpp`, `weapon_geometry.hpp`, `rail_claw.hpp`, both renderers). This plan touches `armor.hpp`, `suit_geometry.hpp` (`derivedThrusters` only), `thruster_housing.*`, `suit_mesh.*` and their tests. Not parallel with any other suit-mesh, armour or thruster plan.

## Out of scope / follow-ups

- **The heavy's long neck** (developer finding 2026-10-04; D1: for the next plan, which re-proportions all three suits). Measured on `main`: the visible neck runs from the chest top to where the drawn helmet is as wide as the neck.

  | Suit | Visible neck | Share of height | Drawn-helmet radii |
  |---|---|---|---|
  | Light | ≈ 57 mm | 3.2 % | 0.48 |
  | Medium | ≈ 110 mm | 5.5 % | 0.87 |
  | Heavy | ≈ 165 mm | 7.5 % | 1.27 |

  Causes:
  1. PLAN-human-proportions kept "head, neck, shoulder height ... as PLAN-suit-body-model chose them" (`k_suit_geometries` \detail). So chest top to eye is 150 / 200 / 240 mm while height grows only 1.22×.
  2. The helmet dome is drawn at `(h - 2t)/h` and narrows to a chin point (`k_head_width_share` 0.88, `k_head_depth_share` 0.9, `k_head_chin_narrowing` 0.18 in `suit_mesh.cpp`). Its lower half is narrower than the neck, so the neck cylinder shows up to the head joint (`eye_height - head_radius / 2`).
  3. The heavy's `neck_radius` is 0.6 of its `head_radius` (light 0.42, medium 0.48). There is no trapezius: `chest_top = shoulder_up + 30` is flat, while the heavy's shoulder spheres rise 75 mm above it.

  By stature fractions the heavy's eye height (0.93 H) is already human. `eye_height`, `shoulder_up` and `head_radius` feed the simulation (`eyeHeightMm`, `firingWeaponPose`'s shoulder pivot, `derivedSteepStandoff`), so a data fix is a re-solve with a kernel-hash change. A helmet-rim fix alone is presentation only. This plan's chin guard is built from the head sphere, so it follows either.
- A collar on the utility root, and a larger utility arm (§3.6; P1). The arm's outward sweep and the right top pod leave no room for it at today's roots.
- The mount reaching "on top of the upper back and shoulder" over the chest top toward the left shoulder (§3.6). Today the pauldron's swing and the straps leave a 45 mm strip there; this waits for the body-shape plan.
- Hazard stripes as decals, and their tone (D3).
- Thigh shells, knee and elbow guards ("protected joints"), shoulder structures "built to carry heavy equipment".
- Meshes for robotic arms, grippers and weapons; the third auxiliary pair; the Core faction.
- Every negative A10 margin, which goes to ISSUES for the body-shape plan.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (Numbers table; pod positions from D4; plate sizes are engineering first values with a shrink-only rule).
- [x] No new dependency edge violates MAP.md; no include cycle (no new include or BUILD dep; `suit_mesh` already reads modelling and animation).
- [x] Simulation invariants in GUIDELINES.md hold (presentation and modelling data only; pods, housings and armour are never read by the simulation; A8).
- [x] Acceptance criteria and test contract cover every "In" scope line: 1 → A1; 2 → A2; 3 → A3, A4; 4 → A5; 5 → A6, A7; 6 → A10, A11.
- [x] Open questions empty.
