# PLAN-armor-refit: gapless scale mail on the muscled undersuit, one delicate frontal chevron stack from the neck to the crotch, every plate draped inside the armour envelope

Status: superseded (developer 2026-10-20: do not implement. Steps 1-3 are on main as status quo (`render:plate_mesh`, `render:armor_fit`, conic tube shells; unused by `buildSuitMeshes`, no tester pass yet). The premises below are void since PLAN-suit-simple-pass: no muscled undersuit, no drawn pack, no compact-pods mounts. PLAN-pack-shell runs first; the armour gets a new plan on top of it, which starts with the owed tester pass on `armor_fit`/`DrapedChevron` and re-measures the mail gaps on the plain undersuit (probe and baselines in `.handover/armor-handover.md`, its kernel and helmet hashes are stale). Developer decisions R1' (no hip ring, pelvis mail laps the thighs) and R2' (one chevron stack on top of the mail, mail not cut back) carry over.)
High pair: yes (the scale-mail generator is rewritten from loft rings to ray casts onto the anatomy surface, with a coverage proof; every plate becomes a draped piece under a hard envelope; mail must avoid the compact-pods mounts and the short-arm socket)
Backlog source: docs/backlog/remodelling-prompt.md, "Step 4: Revisit the high model", item 4b (the medium "alpha" and "beta" parts; plan 4 of 4 of step 4). It replaces the version approved on 2026-10-05 (`git show 2595a93:docs/plans/PLAN-armor-refit.md`), which predates the re-plan order of 2026-10-06 (run log `docs/reports/2026-10-05-player-model-redesign.md` D28).
Concept sources:
- `csvs/unbound - armors - public summary.csv` row ",differences,""silhouette of light/medium/heavy armor is distinct, notable difference in size ...""". The armour stays inside each suit's envelope, so it keeps the silhouette the mid model has.
- The same file, row ",general,""build into armor, no big backpack jetpack ...""". The pack is armour (compact-pods), and the mail tucks under it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

The draft, quoted (4b, the parts this plan delivers):
- "meshes where they are now, adapted to new shape and sizes BUT"
- "- medium: alpha: scale mail shall not have any gaps (e.g., hips) -> I guess in the next refactor (once the rendering system is able to), the mail _could_ be done via textures for performance and convenience? beta: frontal armor chevrons shall be more delicate, fitting tighter to the armor and the full front shall read as ONE stack of chevrons when standing upright."
- "- heavy: shall get a set of heavy armor plates in addition to medium, postponed once more until medium and light are done." The heavy keeps the medium's armour layout.
- Step 1: the inflation gives "room for the armor/suit meshes keeping a similar visual mass in both modes".

## Amendment (PLAN-thruster-relocation, developer 2026-10-10)

PLAN-thruster-relocation runs before this plan. It deletes `ThrusterMount`, `thrusterMounts`, `mountOutsideMm`, the pans, bosses, struts and yokes, `thrusterMountKind` and the mount rows. Each orb gets a stalk instead: `ThrusterStalk`/`thrusterStalks(suit)` in `animation/thruster_mount.hpp`, a tube of radius `stalk.radius_mm` from the orb centre to its anchor. Where this block and the text below disagree, this block wins:
- Precondition: PLAN-thruster-relocation is merged too.
- Design §Keep-outs (E6):
  - every pod `q` keeps out the ball of radius `ρ_q = r_q + 6 + t` (the "`pan_deg == 0`" case, now every pod);
  - the `mountOutsideMm` term is replaced by every stalk sampled every 2 mm as spheres of radius `stalk.radius_mm + 1`;
  - the arm-socket term is unchanged.
- The same replacement applies to the "connector" keep-out spheres (Design ~l.266). `armorKeepOutMm`'s Doxygen reads "orbs, stalks and sockets".
- "mounts", "struts", "pans" and "forks" in Goal, Scope, the acceptance wording and the Playtest "Wrong" line read "stalks". R5 measures fired flames as before, over the relocated orbs.
- Current-state references to compact-pods' mount API are void. `render:armor_fit` keeps its edge to `animation:thruster_mount` for `thrusterStalks` and `armSockets`.

Runs after PLAN-body-proportions (`3c97737`), PLAN-look-pitch, PLAN-compact-pods, PLAN-high-base-short-arm and PLAN-body-flow are all on `main`. The coder checks this before step 1. Names below follow those plans' API sketches. Where merged code uses a different name, use the merged name and say so in the report.

## Developer decisions

Planning session 2026-10-06 (this re-plan):
- R1' **Mail everywhere, flex rings at the moving joints only.** Mail covers the neck, yoke, chest, abdomen, pelvis, upper arm, forearm, thigh and shin.
  - A narrow bare ring (dark undersuit) stays at the shoulder (under the pauldron), elbow, knee and ankle.
  - There is **no ring at the hip.** The pelvis mail runs down past the crotch line and laps over the top of the thighs like a tasset (the "skirt"). The thigh mail starts under it, so the pelvis flows into the thighs as PLAN-body-flow made it.
- R2' **One stack from the neck base to the crotch, on top of the mail.** The lowest chevrons on the pelvis read as a codpiece.
  - **The mail is not cut back under the stack.** The developer: "the trimming back of the mail went really badly last time, make sure it really looks like the larger chevron plates are integrated with the mail. ideally they are just few mm taller (so no clipping issues are there) but the mail is not cut back visually (no gaps between plates and mail)".
  - Clipping of the plates when bending forward is accepted: "primary target is the gapless 'standing' look".
- R3 (kept) The heavy keeps the medium's armour layout; heavy plates stay postponed. The light has no mail and no stack.
- R4' **The dorsal ridge is dropped for good.** The pack is team-coloured armour merged into the torso (compact-pods K2), and stows and the hanging arm cover it. No ridge code, no ridge filter.
- R5 **Flames against armour are measured, not asserted.** Flames are promised only to clear the drawn body by `k_thruster_clearance_margin_mm`, and the mail stands up to `4 ts` off the undersuit. A test logs every fired flame that meets armour, over compact-pods' 9 poses and 26 exhausts. No row moves because of it.
- Kept from 2026-10-05: mail textures wait for a renderer that has them (draft).

Planner decisions (engineering):
- E1 **Hard envelope.** Every armour vertex of part `i` lies inside `armorBoundOutsideMm(suit, i, ·) <= 0.5`, the union of the full-inflation envelopes of the part's cast hosts (Design §Bounds). This closes ISSUES "Mannequin-skeleton leftovers" (f)(d) and PLAN-body-flow's family (e) (armour float and overshoot).
- E2 **Thickness from the room left.** A piece's plate thickness is `t_piece = min(cap, floor((δ - seat) / laps))` (Design §Thickness), where `seat` is how far what lies under the piece reaches past the core. The tests check E1 directly; the formula is the first pass, not the promise.
- E3 **Mail is cast, not lofted.** Each mailed part has a straight axis. Scales are placed by rays perpendicular to it onto the part's cast solid (its undersuit united with the neighbour below), found from outside inward. So scales hug the muscles and the tapered torso. `undersuitRings`, `ScaleMailShape` and `buildScaleMail` are deleted.
- E4 **"No gaps" is a coverage promise on surface samples** (Design §Coverage). Mail alone must cover every visible side sample, with no help from the plates (R2').
- E5 **Plates are draped.** Stack, pauldron and shin chevrons are `DrapedChevron`s, whose every corner is a surface point plus an offset along that point's normal. A flat chevron 300 mm wide cannot follow pectorals, and the draft asks for "fitting tighter". The 48-vertex planar `SurfaceChevron` stays for mail scales and the light's harness. `buildChevron` stays for the helmet brow only.
- E6 **Two cut rules.**
  - Hidden: a mail scale is left out when every one of its vertices lies inside the chest base solid (`chestBaseOutsideMm < 0`). That covers the pack and the telescoped seams. A scale only partly inside stays, so the mail tucks under the pack edge with no gap.
  - Keep-out: a scale or plate is left out when any vertex lies inside an orb, mount or socket keep-out (`armorKeepOutMm < 0`). These are small, visible objects that nothing may pierce.
- E7 **The dependency cycle is avoided.** `SurfaceChevron`, `buildSurfaceChevron`, `FacetedFace`, `buildFacetedSolid` and the two point shares move from `render:suit_mesh` into a new leaf `render:plate_mesh`, next to the new `DrapedChevron`. `render:armor_fit` depends on `plate_mesh`, and `suit_mesh` on `armor_fit`.

## Goal

Medium and heavy read as armoured all over:
- mail with no gap from the neck to the shins, running unbroken from the waist over the hips into the thighs;
- one thin stack of chevrons down the whole front, sitting a few mm proud of the mail;
- pauldrons, shells and boots hugging the new body.

Every piece stays inside the envelope that the clearance promises of steps 1-3 were proven on. The mail tucks under the merged pack and steps around the pods, struts, pans and the arm socket. This finishes step 4.

## Scope

- In:
  - S1. `render:plate_mesh` (E7): the moved builders, `DrapedChevron` / `buildDrapedChevron`, and `TubeShellShape::end_radius`, which is in `render:suit_mesh`.
  - S2. `render:armor_fit`:
    - cast solids and casts: `mailCastOutsideMm`, `castSurface`, `castSheet`;
    - the keep-out field `armorKeepOutMm`;
    - mail surfaces and scales: `mailSurface`, `mailScales`;
    - coverage: `mailGaps`, `mailGapsOf`;
    - plate placement: `armorPieceThickness`, `frontStack`, `pauldronPlates`, `shinPlates`;
    - the bound: `armorBoundOutsideMm`, `armorEnvelopeExcessMm`.
  - S3. `armor.hpp`: `scaleMailCovers` adds `k_yoke` and `k_pelvis`; a new `pelvis_chevrons` field; `armorReach` deleted.
  - S4. `buildSuitMeshes` armour per kind (Design §Meshes):
    - mail;
    - the stack on chest, abdomen and pelvis;
    - the draped pauldron and shin chevrons;
    - the conic, hugging forearm and shin shells;
    - the boot on the rounded envelope;
    - the light harness re-cast onto the tapered chest at E2 thickness.
  - S5. Deletions: `undersuitRings`, `ScaleMailShape`, `buildScaleMail`, the torso cascades, the virtual-box pauldron and shin chevrons, `armorOvershoot`, `podScaleKeepOuts`, `armorReach`, each with its tests. `podKeepOuts` goes too if this plan removes its last user.
  - S6. The R5 flame measurement (test, logs only), the smoke test, scene scripts `armor_a` to `armor_d`, and the art round.
- Out (do not add):
  - Heavy plates (R3), textures, the dorsal ridge (R4').
  - Any change to the helmet (shell, plates, eyes: the V-form eyes and the heavy's third eye wait for the next helmet pass, run log O2).
  - Mid or capsule model changes; body rows; pod, mount, socket or arm rows; flame or arm clearance rules; new config or keys.
  - The undersuit cell (D22), the chest-base mesh and its tones, the mounts' meshes, and the harness layout (compact-pods §Light harness decides which harness chevrons exist; this plan only re-seats them).
  - A mesh LOD.

## Current state

Assumed on `main` (the coder verifies):

- `unbound/modelling/suit/armor.hpp`: `ArmorLayout` (light / medium / heavy):
  - `plate_thickness` 6 / 9 / 10;
  - `scale_thickness` 3, `scale_width` 50, `scale_length` 80, `scale_overlap_percent` 40, `scale_mail` false / true / true;
  - `strap_band_rows` 3 / 0 / 0, `chest_chevrons` 0 / 5 / 5, `abdomen_chevrons` 0 / 4 / 4, `chevron_overlap_percent` 30;
  - span percents: neck 70, chest 90, abdomen top 70, abdomen bottom 50;
  - `shoulder_chevrons` 2 / 4 / 4, `shin_chevrons` 3 / 4 / 4.
  - Also `scaleMailCovers` (neck, chest, abdomen, upper arm, forearm, thigh, shin), `armorReach`, and `detail::armorLayoutValid` with its static_asserts.
- `src/unbound/render/suit_mesh.hpp/.cpp`:
  - builders: `buildChevron` (`ChevronShape`, virtual box), `buildSurfaceChevron` (`SurfaceChevron`, 48 vertices), `buildFacetedSolid`, `ScaleMailShape` / `buildScaleMail` on `undersuitRings`, `TubeShellShape` / `buildTubeShell`, `podKeepOuts`, `podScaleKeepOuts`, `armorOvershoot`;
  - `buildSuitMeshes` → `{base, armor}` per part, whose Doxygen lists today's plates per kind and the `armorReach` envelope clause;
  - after compact-pods: `LoftRing`, `buildLoft` and `buildFacetedLoft` live in `render:loft_mesh`. The chest base is the surface nets of `chestBaseOutsideMm`. The `k_backpack` slot holds the mounts and sockets, with empty armour. The light harness (top and front strap runs, breast band, back runs, belt wrap) is the armour of `k_chest`.
- `unbound/modelling/suit/anatomy.hpp`: `anatomyHost`, `undersuitOutsideMm` (smin of host and muscles, a lower bound of the distance; every point inside lies inside the drawn part), `helmetEnvelopeOutsideMm`.
- `unbound/modelling/suit/body.hpp`: `drawnInflation` (half on the torso and limbs, full on head and foot, 0 on the pack), `envelopePart` (`inflatedPart(part, inflation)`; the pack itself).
- After PLAN-body-flow, torso boxes taper in depth (`taper_bottom_half_forward`), the hip ball hides inside the thigh, and the heavy's knee and calf are heavier. PLAN-body-flow left the armour on the old untapered rings and logged its overshoot and float as family (e) for this plan.
- `src/unbound/animation/thruster_mount.hpp` (compact-pods):
  - `ThrusterMount` (`center`, `axis`, `pan_inner_mm`, `pan_thickness_mm`, `pan_deg`, `connector`, `connector_radius_mm`, `fork_radius_mm`, `fork_tube_mm`), `thrusterMounts(suit)`, `mountOutsideMm`;
  - `ArmSocket`, `armSockets(suit)`, `armSocketOutsideMm`; after short-arm the utility socket sits on the yoke behind the neck;
  - `integratedPackPart(suit)`, `packBlendMm(suit)`, `chestBaseOutsideMm(suit, r, f, u)`.
  - Pods: `suitThrusters(suit)` (centre, radius), `thrusterMountKind`.
- `src/unbound/render/entity_effects.hpp`: `suitMeshDraws`, `thrusterPodPoses`. `src/unbound/animation/thruster_layout_check.hpp`: `thrusterCheckPoses()`.
- Bones: `k_pelvis` (root, joint at `hip_up`), `k_abdomen`, `k_chest`, `k_neck`, `k_head`, limbs. A part's armour is built in its bone's rest frame (`bodyPartBones`).
- ISSUES:
  - "Mannequin-skeleton leftovers" (f)(d): armour reach per part;
  - "Plate-second-pass leftovers": (a) the shin shell open at the back with a black interior; (b) black T-slits under the heavy chest cascade; (c) strap whiskers at the neck base; (d) spikes above the heavy's knee; (e) glow lips dotting at 1080p; (g) the heavy collar as a ring of spikes;
  - "Plate-redesign leftovers" (a)-(d);
  - PLAN-body-flow family (e).
  This plan rewrites the pieces behind (a), (b), (d), (g) and family (e). (c) and (e) are re-judged in the art round.

## Design

### Names

Per suit:

| symbol | meaning | light | medium | heavy |
|---|---|---|---|---|
| `δ` | `body_proportions.inflation` | 20 | 40 | 60 |
| `U` | `drawnInflation(chest, δ)`, the undersuit's furthest reach past the core | 10 | 20 | 30 |
| `t` | `plate_thickness` | 6 | 9 | 10 |
| `ts` | `scale_thickness` | 3 | 3 | 3 |
| `M` | `scale_mail ? 4 ts : 0`, the mail layer's reach | 0 | 12 | 12 |
| `e` | `scale_length * scale_overlap_percent / 100`, one row's lap | 32 | 32 | 32 |
| `ov` | `chevron_overlap_percent / 100` | 0.3 | 0.3 | 0.3 |

These are orientation values. Tests compute them from the tables, never from this table.

Frames: body frame at rest `(right, forward, up)`, mm, origin at the feet. Every placement function returns body-frame geometry for centre and right parts. `buildSuitMeshes` moves it into the bone's rest frame (local `(x, y, z) = (right, up, forward)`, origin on the bone's joint) and mirrors left parts as today.

### Cast solids (E3)

`mailCastOutsideMm(suit, i, p)` is the surface the armour of part `i` is laid on: the part's own surface united (`min`) with its neighbour below, so rows reach past a seam without falling off.

| part `i` | solid |
|---|---|
| `k_neck` | `min(U_neck, U_yoke)` |
| `k_yoke` | `min(U_yoke, chestBaseOutsideMm)` |
| `k_chest` | `min(U_chest, U_abdomen)` (the chest undersuit, not the chest base: the mail runs under the pack, E6) |
| `k_abdomen` | `min(U_abdomen, U_pelvis)` |
| `k_pelvis` | `min(U_pelvis, U_thigh_right, U_thigh_left)` (the skirt, R1') |
| `k_upper_arm`, `k_forearm`, `k_thigh`, `k_shin` | `U_i` |

`U_x` is `undersuitOutsideMm(suit, index of x, ·)` (the same side for limbs). Every term is a lower bound of the Euclidean distance, so the minimum is too. Casting therefore uses sphere tracing.

`castSurface(surface, s, θ)` returns the outermost point of the cast solid on the ray from axis point `x(s)`, perpendicular to the axis at angle `θ`. Rays are traced inward from `k_mail_cast_reach_mm` (500, engineering: past the heavy's widest cast solid, about 300 mm from any axis):
- step by `max(value, 0.25)` mm toward the axis until the value is `<= 0`;
- then bisect to 0.01 mm between the last outside and the first inside sample;
- nullopt when the axis is reached without an inside sample (e.g. between the legs below the crotch).

The normal is the unit central-difference gradient (0.05 mm) of the cast solid at the point.

`castSheet(suit, i, right, up, side)` does the same on the horizontal line `{(right, f, up)}`, traced from `f = side * k_mail_cast_reach_mm` toward `f = 0`, with `side` +1 for the front and −1 for the back. The stack and the light harness use it.

### Keep-outs (E6)

`armorKeepOutMm(suit, p)` is the minimum, at rest in the body frame, of:
- for every pod `q` of `suitThrusters(suit)`: `|p - c_q| - ρ_q`, with `ρ_q = pan_inner_mm + pan_thickness_mm` for `k_pan_only`, or `r_q + 6 + t` when `pan_deg == 0`, and `fork_radius_mm + 1.5 fork_tube_mm` for `k_yoked`. This is compact-pods C5's bound, so the turning yoke never meets armour.
- `mountOutsideMm(m, p)` for every mount `m` (pans and connectors);
- `armSocketOutsideMm(s, p)` for every socket `s`.

### Mail (R1', E3; `scale_mail` suits)

**Mailed parts.** `scaleMailCovers` becomes: neck, yoke, chest, abdomen, pelvis, upper arm, forearm, thigh, shin.

**Axes and ranges** (`MailSurface {from, to, s_begin, s_end, part, zero}`). The axis is the line `x(s) = from + s * unit(to - from)`. Scales point toward increasing `s`.
- Torso parts: a vertical line through the part's core centre `(0, a.forward, ·)`, `from` at the top. Ranges are joint spans, each extended by `e` downward:

  | part | `from.up` | `s_begin` | `s_end` reaches down to |
  |---|---|---|---|
  | `k_yoke` | yoke top face | 0 | yoke bottom face − `e` |
  | `k_chest` | `shoulder_up` | 0 | `chest_joint_up − e` |
  | `k_abdomen` | `chest_joint_up` | 0 | `abdomen_joint_up − e` |
  | `k_pelvis` | `abdomen_joint_up` | 0 | `crotch_up − e` (the skirt) |

- `k_neck`: `from` at `j[k_head]`, `to` at `j[k_neck]`, range `[0, |to - from| + e]`. No trim at the head; the helmet covers it.
- Limbs: `from = a`, `to = b` of the core capsule; `s_begin` and `s_end` trimmed by `f_j = k_joint_draw_share * r_joint + k_flex_ring_mm` at a flex end.
  - Flex ends: upper arm `a` (shoulder) and `b` (elbow); forearm `a` (elbow); shin `a` (knee) and `b` (ankle); thigh `b` (knee). `r_joint` is the core radius of that joint part.
  - The forearm's wrist end and the thigh's top are not flex ends. The thigh's `s_begin` is the arc length at which `x(s).up == crotch_up` (the thigh descends at rest), so the pelvis skirt laps over it by `e`.
- `zero`: body `forward` made orthogonal to the axis, or body `up` made orthogonal when `|axis · forward| > cos 30°`. Angles grow toward `right` on right and centre parts.

`k_flex_ring_mm = 12` (engineering: a ring a scale-layer deep). `k_mail_cast_reach_mm = 500`.

**Rows.** As today's rule, on the range length `S = s_end - s_begin`: `p = scale_length (1 - scale_overlap_percent / 100)`, `m = round((S - scale_length) / p)` (half up), `f = S / (scale_length + m p)`, `L' = f scale_length`, `p' = f p`, `R = S >= scale_length ? m + 1 : 0` rows, row `i`'s tips at `s_i = s_begin + L' + i p'`.

**Columns.**
- `C_i` is the length of the closed polyline through the casts at `s_i - L'/2` and 64 equal angles. A nullopt cast breaks the polyline: only consecutive successful casts add their distance.
- `ρ_i = C_i / 2π`.
- `n_i = max(3, round(C_i / scale_width), ceil(π / acos(ρ_i / (ρ_i + ts))))`. The last term is the flat-seat term: on a circle of radius `ρ_i` a scale's corners stand at most `ts` off.

**Scale `j` of row `i`:**
- `θ = 2π (j + (i odd ? 1/2 : 0)) / n_i`;
- tip `T = castSurface(s_i, θ)`, trailing point `B = castSurface(s_i - L', θ)`; the scale is left out if either is nullopt;
- `toward = unit(T - B)`, `length = |T - B|`, `normal` = the gradient at `T` made orthogonal to `toward`;
- `width = (C_i / n_i) (1 + 2 k_surface_chevron_point_share)`;
- `thickness = ts`, `lift = 2 ts` (0 on row 0), `tone = lip_tone = k_primary`, default point share.

**Left out:**
- E6 hidden: every vertex of the scale's `buildSurfaceChevron` mesh has `chestBaseOutsideMm < 0` (torso parts only);
- E6 keep-out: any vertex has `armorKeepOutMm < 0` (every part).

Left parts mirror their right twins.

**Layer bound.** Every mail vertex has `mailCastOutsideMm <= M + 0.5`, so the mail never stands more than `4 ts` off its surface.

### Coverage (E4)

Samples of part `i`:
- `castSurface(surface, s, θ)` for `s` every 5 mm over `[s_begin, s_end]`, and `θ` every `5 / ρ(s)` radians, `ρ(s)` from the 64-angle perimeter at `s`;
- kept when all of these hold:
  - the normal is within 45° of horizontal (tops and undersides are hidden by the neighbouring parts);
  - for limbs, the point is not within `f_j` of a flex joint's centre;
  - `chestBaseOutsideMm(point) >= -0.5` (torso parts: not hidden by the chest base);
  - `armorKeepOutMm(point) >= scale_length` (the cut edge around orbs, mounts and sockets is excluded).
- A kept sample is covered when it lies under some mail scale of the part: projected along that scale's `normal` onto its tip plane, it falls inside the scale's V outline (the across and along polygon of `buildSurfaceChevron`'s inner face).

Only mail counts as cover; the stack and plates do not (R2').

### Frontal stack (R2'; `chest_chevrons > 0`)

- `n = chest_chevrons + abdomen_chevrons + pelvis_chevrons`. `pelvis_chevrons` is new in `ArmorLayout`: 0 / 4 / 4 (planner: the pelvis joint span is about the abdomen's on the medium and heavy, so it gets the same count).
- Run: from `y_top = shoulder_up - t_c` (the first chevron's trailing ends) down to `y_bot = crotch_up + pelvis.rounding` (the last chevron's tip, where the pelvis's straight front wall ends; body-flow's `u0`).
  - Uniform pitch `q = (y_top - y_bot) / (n + ov)`, length `L_c = q (1 + ov)`.
  - Chevron `k` (0 at the top) has its tip at `y_k = y_bot + (n - 1 - k) q`.
- Host part of chevron `k`: chest if `y_k >= chest_joint_up`, else abdomen if `y_k >= abdomen_joint_up`, else pelvis. Its corners are cast with that part's `castSheet` (`side = +1`) and it is built into that part's armour mesh.
- Span `σ(k)`:
  - chevron 0: `neck_chevron_span_percent / 100`;
  - other chest chevrons: `chest_chevron_span_percent / 100`;
  - abdomen chevrons: linear in `y_k` from `abdomen_top_span_percent / 100` at `chest_joint_up` to `abdomen_bottom_span_percent / 100` at `abdomen_joint_up`;
  - pelvis chevrons: `abdomen_bottom_span_percent / 100`.

  Width `w_k = 2 σ(k) W(y_k)`, with `W(y)` the host's core box half width at height `y` (linear between its bottom and top faces). On the pelvis the width narrows with the V toward the crotch: the codpiece.
- Each chevron is a `DrapedChevron` pointing down, with `K = k_chevron_facets` pieces per wing.
  - `d = k_run_chevron_point_share * L_c`.
  - Corner `m = 0..2K` across `a_m = w_k (m / 2K - 1/2)`. Leading height `y_k + d |2 a_m / w_k|`; trailing height that plus `L_c - d`.
  - Each corner is `P + (M + λ t_c) n`, with `P, n = castSheet(host, a_m, height, +1)`, `λ` 0 on the leading row and 1 on the trailing row. So the leading edge rests on the mail's reach and each trailing edge stands `t_c` further out, over the next chevron's tip.
  - Thickness `t_c`. Lips `k_emissive` on all but chevron 0, every other face `k_primary`.
  - A chevron with a nullopt corner, or with any corner having `armorKeepOutMm < 0`, is left out.
- `t_c = armorPieceThickness(suit, k_stack)`. The stack stands at most `2 t_c` proud of the mail's reach: 4 mm on the medium and 6 mm on the heavy. That is the developer's "just few mm taller".
- The mail under the stack is not cut (R2').
- The virtual-box cascades (`buildChevron` on chest and abdomen) are deleted.

### Other pieces (E2, E5; all suits)

- **Pauldron** (`k_shoulder_joint`, right): `shoulder_chevrons` draped chevrons on the core joint sphere (centre `c`, radius `r_j`), seated on it (offset 0).
  - Sphere direction `d(α, β) = cos β (cos α up + sin α right) + sin β forward`: `α` runs down the outer meridian from the top, `β` is across.
  - Step `σ_p = 2π / 12` (a twelfth of the circumference). Chevron `k`'s tip at `α = σ_p (1 + ov) + k σ_p`, pointing toward larger `α`. Along length `σ_p (1 + ov)` in angle; across `β ∈ [-0.6, 0.6]` rad (width `1.2 r_j` on the sphere). Corners at radius `r_j + λ t_p` along `d`.
  - `t_p = armorPieceThickness(suit, k_pauldron)`. Lips `k_emissive` on all but the first.
- **Forearm shell**: `buildTubeShell` from `a` to `b - min(r/2, L/3) u` (today's end).
  - Conic: `radius = r_a + δ`, `end_radius = r_b' + δ`, with `r_b'` the core radius at the shell's end. So its outer face lies on the envelope.
  - `thickness = armorPieceThickness(suit, k_forearm_shell)`, so the inner face clears `U + M`.
  - Today's `side`, `arc = 1/2`, `facets = 6`, `k_primary`.
  - `start_point = r_elbow / 2` (a knob in [0, r_elbow]; A1 decides).
- **Shin chevrons**: `shin_chevrons` draped chevrons on the shin's mail surface (`mailSurface` of the shin with its range replaced by `[0, L - f_ankle]`, the cast surface the shin's), pointing up (toward smaller `s`).
  - Tips: chevron 0 at `s = 0` (the knee centre, a guard over the knee ring), uniform pitch over the range as the stack (`q = range / (n + ov)`).
  - Across `θ ∈ [-asin(0.8), asin(0.8)]` from `zero`, 2K + 1 corners.
  - Corners `castSurface + (M + λ t_s) n`, `t_s = armorPieceThickness(suit, k_shin_chevrons)`. Lips on all but the first.
  - Keep-out as the stack.
- **Shin shell**: `buildTubeShell` from `a + R u` to `b`, conic as the forearm's (`r + δ` at both ends), `arc = 3/4` at the back (`side` = rear), 8 facets, `start_point = -R`, `thickness = armorPieceThickness(suit, k_shin_shell)`.
  - Its inner face lies on or outside the mail, so no hollow shows: this closes "Plate-second-pass leftovers" (a).
  - The shell's front edges (±45° from the front) lie under the chevron wings (±53°), so the chevrons tuck under the shell.
  - Keep-out spheres: each pod's `ρ_q` ball, plus every connector sampled every 2 mm as spheres of radius `connector_radius_mm + 1`.
- **Boot** (base layer, `k_foot`): the faceted loft's ring points are placed on the rounded box `envelopePart(core foot, δ)` instead of the sharp box.
- **Light harness**: compact-pods' runs, band and wraps keep their set of chevrons and their along and across positions.
  - Each tip moves onto the chest by `castSheet(chest, tip.right, tip.up, ±1)` (front runs and band `+1`, back runs `-1`); the belt wrap's flank columns use the chest's `castSurface` at the tip's angle about the chest axis. `toward` and `normal` are recomputed as for mail.
  - Thickness `armorPieceThickness(suit, k_harness)`, lift = thickness.
- **Helmet** (`k_head`): unchanged.

### Thickness (E2)

`armorPieceThickness(suit, piece) = min(cap, floor((δ - seat) / laps))`:

| piece | seat | laps | cap | light / medium / heavy (orientation) |
|---|---|---|---|---|
| `k_stack` | `U + M` | 3 | `floor(t / 3)` | — / 2 / 3 |
| `k_pauldron` | 0 | 4 | `t` | 5 / 9 / 10 |
| `k_forearm_shell` | `U + M` | 1 | `t` | 6 / 8 / 10 |
| `k_shin_chevrons` | `M` (the shin's front has no muscle) | 4 | `t` | 5 / 7 / 10 |
| `k_shin_shell` | `U + M` | 1 | `t` | 6 / 8 / 10 |
| `k_harness` | `U` | 3 | `t` | 3 / — / — |

`floor(t / 3)` is the planner's reading of "just few mm taller". Integer arithmetic; `U = drawnInflation(k_chest, δ)` for every piece (every non-head, non-foot kind halves alike).

### Bounds (E1)

`armorBoundOutsideMm(suit, i, p)` is the minimum of `bodyPartOutsideMm(envelopePart(core h, δ), p)` over the hosts `h` of part `i`, plus the pack term where listed:

| part | hosts |
|---|---|
| neck | neck, yoke |
| yoke | yoke, chest; pack |
| chest | chest, abdomen; pack |
| abdomen | abdomen, pelvis; pack |
| pelvis | pelvis, both thighs; pack |
| shoulder joint | itself |
| forearm | forearm, elbow joint |
| shin | shin, knee joint, ankle joint |
| foot and every other part | itself |
| `k_head` | `helmetEnvelopeOutsideMm` instead |

The pack term is `bodyPartOutsideMm(integratedPackPart(suit), p) - M` (mail tucked under the pack, and the light harness, which compact-pods buries in it).

`armorEnvelopeExcessMm(suit, i)` is the largest bound value over the part's armour vertices (body frame) of `buildSuitMeshes(suit)[i].armor`, plus the boot's base for `k_foot`, or `-infinity` without vertices. E1 promises `<= 0.5` for every part.

### Meshes (S4; `buildSuitMeshes` armour per kind)

Order within a part's armour: mail, then plates. Armour is empty exactly when the rule adds nothing.

| kind | armour |
|---|---|
| neck, yoke, upper arm, thigh | mail (none on the light) |
| chest | mail, then its stack chevrons (medium, heavy); or the re-seated harness (light) |
| abdomen, pelvis | mail, then its stack chevrons (none on the light) |
| shoulder joint | the pauldron |
| forearm | mail, then the conic shell |
| shin | mail, then the shin chevrons, then the conic shell |
| head | unchanged |
| foot | base only (boot) |
| jaw, hand, the other joints, backpack | none |

Every piece is moved into the part's bone rest frame; left parts mirror as today.

Vertices (developer 2026-10-06): "do not hard limit vertexes (we still have medium details for smaller machines) … just do not waste vertexes for where no visual gain is added."
- There is no armour vertex budget. `k_suit_mesh_vertex_max` (24000) now applies to the base layer only, and `buildSuitMeshes`' Doxygen says so.
- No waste, by rule:
  - fully hidden scales are left out (E6);
  - mail and the harness stay 48-vertex planar pieces;
  - only the plates the draft asks to fit tighter are draped, at `k_chevron_facets` pieces per wing;
  - nothing is subdivided beyond this Design.
- The armour vertex count per part and suit, and the start-up build time of all three suits, are measured and reported.

### Deletions

- `undersuitRings`, `ScaleMailShape`, `buildScaleMail`, `torsoRings` and the chest and abdomen cascades.
- The `buildChevron` pauldron and shin paths, `armorOvershoot`, `podScaleKeepOuts` and `armorReach` (modelling), each with its tests. `podKeepOuts` too if no user remains.
- `buildChevron` / `ChevronShape` stay (helmet brow).
- The `render_sim` envelope check (`tests/render_sim/suit_mesh_step_world_test.cc`) is rewritten to `armorEnvelopeExcessMm`.

### Dependencies (update `scripts/dependency_rules.txt`; run `scripts/dependency-graph.sh --check`)

- `render:plate_mesh` (`plate_mesh.hpp/.cpp`) → `render:entity_vertex`. If `render:loft_mesh` calls `buildFacetedSolid`, it gains `→ plate_mesh`.
- `render:armor_fit` (`armor_fit.hpp/.cpp`) → `plate_mesh`, `//unbound/modelling:suit` (anatomy, body, body_solid, armor, suit_geometry, skeleton), `animation:thruster_mount`.
- `render:suit_mesh` → `armor_fit`, `plate_mesh`. `suit_mesh.hpp` includes `plate_mesh.hpp`, so existing callers compile unchanged.
- Render → animation and render → modelling edges already exist. No edge from modelling or animation to render.

### Tuning knobs (art round; log every move)

- `k_flex_ring_mm` in [6, 20];
- the stack cap `floor(t / 3)` → any whole value in [2, `floor((δ - U - M) / 3)`];
- pauldron across half-angle in [0.5, 0.7] rad and step `2π / n`, `n` in [10, 14];
- shin chevron across span `asin(s)`, `s` in [0.7, 0.9];
- forearm `start_point` in [0, r_elbow];
- `scale_width` in [40, 50] and `scale_thickness` in [2, 3] (`ArmorLayout` data; the static asserts must hold);
- the column lap factor `1 + 2 k_surface_chevron_point_share` in [1.1, 1.4].

Not knobs: the cut rules, the coverage rule, `M`'s definition, E2's structure.

### Public API sketch

```cpp
// src/unbound/render/plate_mesh.hpp  (new leaf target render:plate_mesh)
// Moved verbatim from suit_mesh.hpp: FacetedFace, buildFacetedSolid, SurfaceChevron,
// buildSurfaceChevron, k_surface_chevron_point_share, k_run_chevron_point_share (contracts as today).

/// \brief A chevron draped on a surface: `leading` and `trailing` are its inner-face corner rows
///   (mm), `2 K + 1` each, across from one wing end through the tip column (index `K`) to the
///   other; `leading_normal` / `trailing_normal` the unit outward normals at those corners;
///   `thickness` how far the outer face lies out along each corner's normal.
struct DrapedChevron {
    std::vector<std::array<float, 3>> leading, trailing, leading_normal, trailing_normal;
    float thickness = 0.0f;
    MeshTone tone = MeshTone::k_primary;
    MeshTone lip_tone = MeshTone::k_primary;
};

/// \brief `2 K` closed hard-edged pieces, piece `m` between corner columns `m` and `m + 1`.
/// \pre the four rows have equal odd length `>= 3`; normals unit; `thickness > 0`. Returns an empty
///   mesh when the rows differ in length, are shorter than 3 or even, or `thickness <= 0`.
/// \detail Piece `m`'s eight corners: inner `leading[m]`, `leading[m+1]`, `trailing[m]`,
///   `trailing[m+1]`, outer each plus `thickness` times its normal. Its six sides are each two
///   triangles of their own vertices with flat normals, wound outward (36 vertices, 12
///   triangles); the trailing side (the two triangles through the trailing inner and outer
///   corners) has `lip_tone`, the rest `tone`. `vertices = 72 K`, lip vertices `12 K`. Every vertex
///   is a corner or a corner plus `thickness` times its normal (1e-4 mm). Deterministic.
[[nodiscard]] EntityMeshData buildDrapedChevron(DrapedChevron const& chevron);
```

```cpp
// src/unbound/render/suit_mesh.hpp  (changed)
// TubeShellShape gains `float end_radius = 0.0f;` (0: equal to `radius`). The shell is conic:
//   the circle radius at along-coordinate `x` is `radius + (end_radius' - radius) * x / L`
//   (`end_radius'` = `end_radius` or `radius` when 0); every documented bound of buildTubeShell
//   holds with that interpolated radius in place of `radius`. \pre gains `0 < thickness <
//   min(radius, end_radius')`.
// Deleted: ScaleMailShape, buildScaleMail, undersuitRings, armorOvershoot, podScaleKeepOuts.
// buildSuitMeshes \detail: the armour per kind is PLAN-armor-refit Design §Meshes; the envelope
//   clause becomes "armorEnvelopeExcessMm(suit, i) <= 0.5 for every part"; the per-layer
//   vertex limit as stated there; every other clause (closed pieces, tones, mirror, hard edges,
//   determinism, base layer) as today.
```

```cpp
// src/unbound/render/armor_fit.hpp  (new target render:armor_fit; pure, deterministic)

inline constexpr double k_flex_ring_mm = 12.0;
inline constexpr double k_mail_cast_reach_mm = 500.0;

/// \brief The solid the armour of part `i` of `suitCoreBody(suit)` is laid on (body frame, mm,
///   negative inside), per PLAN-armor-refit Design §Cast solids: the part's undersuit united
///   with its lower neighbour's (neck: yoke; yoke: the chest base; chest: abdomen; abdomen:
///   pelvis; pelvis: both thighs), the limbs' own undersuit. A lower bound of the Euclidean
///   distance. \pre `suit` valid; `hasAnatomy(kind of i)`.
[[nodiscard]] double mailCastOutsideMm(suit::SuitType suit, std::size_t i,
                                       std::array<double, 3> const& p);

/// \brief A mailed part's axis line `x(s) = from + s * unit(to - from)`, the range `[s_begin,
///   s_end]` (may extend past `to`), the part index, and the unit zero-angle direction `zero`
///   (orthogonal to the axis).
struct MailSurface { std::array<double, 3> from, to; double s_begin, s_end; std::size_t part;
                     std::array<double, 3> zero; };

/// \brief Part `i`'s mail surface per Design §Mail (torso: vertical through the core centre,
///   joint span extended by `e` down; neck: head joint to neck joint plus `e`; limbs `a -> b`
///   trimmed by `f_j` at flex ends; the thigh starting where its axis passes `crotch_up`), or
///   nullopt when the suit has no `scale_mail` or `!scaleMailCovers(kind)`. A left part's is its
///   right twin's mirrored across `right == 0`. \pre `suit` valid; `i < suitCoreBody(suit).size()`.
[[nodiscard]] std::optional<MailSurface> mailSurface(suit::SuitType suit, std::size_t i);

/// \brief A cast point and the cast solid's unit gradient there.
struct SurfacePoint { std::array<double, 3> point, normal; };

/// \brief The outermost point of `mailCastOutsideMm(suit, surface.part, ·)` on the ray from
///   `x(s)` perpendicular to the axis at angle `theta` from `surface.zero` (toward `right` on right
///   and centre parts), traced inward from `k_mail_cast_reach_mm`; nullopt when the ray reaches
///   the axis without entering the solid. `|mailCastOutsideMm(point)| <= 0.01`; every ray point
///   farther out is outside. `s` may lie anywhere (no range check). \pre `surface` from
///   `mailSurface(suit, ·)` or as Design §Other pieces states for the shin plates.
[[nodiscard]] std::optional<SurfacePoint> castSurface(suit::SuitType suit,
                                                      MailSurface const& surface, double s,
                                                      double theta);

/// \brief As `castSurface` on the horizontal line `{(right, f, up)}` from `f = side *
///   k_mail_cast_reach_mm` toward `f = 0`, on part `i`'s cast solid. \pre `side` is +1 or -1;
///   `hasAnatomy(kind of i)`.
[[nodiscard]] std::optional<SurfacePoint> castSheet(suit::SuitType suit, std::size_t i,
                                                    double right, double up, int side);

/// \brief The keep-out field of Design §Keep-outs at body-frame point `p` (mm, negative inside):
///   the minimum over every pod's bound ball (`rho_q` as stated there), every
///   `mountOutsideMm`, every `armSocketOutsideMm`, at rest. \pre `suit` valid.
[[nodiscard]] double armorKeepOutMm(suit::SuitType suit, std::array<double, 3> const& p);

/// \brief Every mail scale of part `i` (Design §Mail), body frame, row by row (increasing `s`),
///   column by column (increasing angle), after the hidden rule (torso parts: left out when every
///   vertex of its `buildSurfaceChevron` mesh has `chestBaseOutsideMm < 0`) and the keep-out rule
///   (left out when any vertex has `armorKeepOutMm < 0`). Row `i` has the documented `n_i` columns
///   before the cuts. Every tip satisfies `|mailCastOutsideMm| <= 0.01`; every vertex
///   `mailCastOutsideMm <= 4 ts + 0.5`. Empty when `mailSurface` is nullopt. \pre as `mailSurface`.
[[nodiscard]] std::vector<SurfaceChevron> mailScales(suit::SuitType suit, std::size_t i);

/// \brief The required coverage samples of part `i` (Design §Coverage) that lie under no scale
///   of `scales`. Empty means gapless. `mailGaps(suit, i) == mailGapsOf(suit, i, mailScales(suit,
///   i))`. Empty when `mailSurface` is nullopt. \pre as `mailSurface`.
[[nodiscard]] std::vector<std::array<double, 3>> mailGapsOf(suit::SuitType suit, std::size_t i,
                                                            std::span<SurfaceChevron const> scales);
[[nodiscard]] std::vector<std::array<double, 3>> mailGaps(suit::SuitType suit, std::size_t i);

/// \brief The plate pieces whose thickness E2 sets.
enum class ArmorPiece : std::uint8_t { k_stack, k_pauldron, k_forearm_shell, k_shin_chevrons,
                                       k_shin_shell, k_harness };

/// \brief `min(cap, floor((delta - seat) / laps))` (mm, integer) with `delta` the suit's
///   inflation, `U = drawnInflation(k_chest, delta)`, `M = scale_mail ? 4 scale_thickness : 0`,
///   `t = plate_thickness`, and per piece (seat, laps, cap): stack (U + M, 3, floor(t / 3));
///   pauldron (0, 4, t); forearm shell (U + M, 1, t); shin chevrons (M, 4, t); shin shell
///   (U + M, 1, t); harness (U, 3, t). Pure. \pre `suit` valid.
[[nodiscard]] MilliMeterI32 armorPieceThickness(suit::SuitType suit, ArmorPiece piece);

/// \brief A draped chevron and the index of the part whose armour mesh carries it.
struct PlacedPlate { DrapedChevron chevron; std::size_t part; };

/// \brief The frontal stack (Design §Frontal stack), body frame, top to bottom: `chest_chevrons +
///   abdomen_chevrons + pelvis_chevrons` before the keep-out cut; empty without `chest_chevrons`.
///   Tips on `right == 0`, at heights `y_bot + (n - 1 - k) q`; the host part by the seam rule;
///   width `2 sigma(k) W(y_k)`; every leading corner at `M` and every trailing corner at `M +
///   t_c` along its normal from `castSheet(host, right, up, +1)` (1e-3 mm); thickness `t_c =
///   armorPieceThickness(suit, k_stack)`; lips `k_emissive` on all but the first. \pre `suit` valid.
[[nodiscard]] std::vector<PlacedPlate> frontStack(suit::SuitType suit);

/// \brief The right pauldron (Design §Other pieces), body frame, top first: `shoulder_chevrons`
///   draped chevrons on the core right shoulder-joint sphere; corners at distance `r_j + lambda
///   t_p` from its centre along `d(alpha, beta)`. \pre `suit` valid.
[[nodiscard]] std::vector<DrapedChevron> pauldronPlates(suit::SuitType suit);

/// \brief The right shin's chevrons (Design §Other pieces), body frame, top first, after the
///   keep-out cut; corners at `M + lambda t_s` along the normal from the shin's `castSurface`.
///   \pre `suit` valid.
[[nodiscard]] std::vector<DrapedChevron> shinPlates(suit::SuitType suit);

/// \brief The armour bound of part `i` at `p` (Design §Bounds): the minimum over the part's hosts
///   of their full-inflation envelope's `bodyPartOutsideMm`, with the pack term `(integrated pack)
///   - M` for yoke, chest, abdomen and pelvis; `helmetEnvelopeOutsideMm` for `k_head`. Pure.
[[nodiscard]] double armorBoundOutsideMm(suit::SuitType suit, std::size_t i,
                                         std::array<double, 3> const& p);

/// \brief The largest `armorBoundOutsideMm(suit, i, v)` over the armour vertices `v` of part `i`
///   of `buildSuitMeshes(suit)` moved into the body frame (for `k_foot` its base, the boot);
///   `-infinity` without vertices. E1 promises `<= 0.5` for every part.
[[nodiscard]] double armorEnvelopeExcessMm(suit::SuitType suit, std::size_t i);
```

```cpp
// unbound/modelling/suit/armor.hpp  (changed)
// ArmorLayout gains `U8 pelvis_chevrons` after `abdomen_chevrons` (light 0, medium 4, heavy 4);
//   its \brief: "the frontal stack's chevron count is chest + abdomen + pelvis chevrons
//   (render/armor_fit.hpp frontStack)". armorLayoutValid gains: `pelvis_chevrons == 0 ||
//   abdomen_chevrons > 0`; the light static_assert gains `pelvis_chevrons == 0`.
// scaleMailCovers: true for k_neck, k_yoke, k_chest, k_abdomen, k_pelvis, k_upper_arm, k_forearm,
//   k_thigh, k_shin; its \brief cites PLAN-armor-refit R1'.
// armorReach: deleted (E1, render:armor_fit replaces it).
```

## Acceptance criteria

Each holds for every suit unless stated otherwise. Mail and stack criteria hold for the medium and heavy.

- A1 E1: `armorEnvelopeExcessMm(suit, i) <= 0.5` for every part `i`.
- A2 E4: `mailGaps(suit, i)` is empty for every mailed part.
- A3 Flex rings and skirt:
  - no mail vertex of a limb lies within `f_j` of its flex joint's centre;
  - the hip is no flex end: the thigh's mail range starts where its axis passes `crotch_up`;
  - the pelvis mail reaches `crotch_up - e` (some scale tip at or below `crotch_up - e + 1`).
- A4 Stack:
  - `frontStack` has `chest + abdomen + pelvis chevrons` chevrons, tips on `right == 0`, with one pitch over all three parts (1e-3);
  - the corners stand at `M` and `M + t_c` along the cast normal;
  - there is no `ChevronShape` cascade on the torso;
  - the mail under the stack is uncut: `mailScales` cuts only by its two documented rules (hidden, keep-out), and A2's samples include the stack's footprint, so mail alone covers the front.
- A5 Pieces:
  - thicknesses per `armorPieceThickness`, every piece's at least 2 mm;
  - the forearm and shin shells are conic with their outer faces on `r + δ`;
  - the shin shell's inner face is on or outside `mailCastOutsideMm = M`, sampled at its facet corners;
  - the light harness tips are on the chest (`|mailCastOutsideMm| <= 0.01`).
- A6 Flames (R5): the measurement test runs and logs per suit the count and the list `(pose, exhaust, pod, part)`. It asserts nothing about the count.
- A7 Unchanged:
  - every assertion of compact-pods (A2-A9, A12), short-arm and body-flow (A5-A8), and look-pitch's promises;
  - no sim change: `k_kernel_identity_hash` is unchanged;
  - body and capsule draws are unchanged;
  - the helmet's two layers are byte-identical to `main`.
- A8 Deletions done: no `undersuitRings`, `buildScaleMail`, `ScaleMailShape`, `armorReach`, `armorOvershoot`, `podScaleKeepOuts` in `src/`, `unbound/`, `tools/`, `tests/`.
- A9 Vertices, no hard limit (developer):
  - every base layer stays within `k_suit_mesh_vertex_max`;
  - the armour vertex count per part and suit, and the start-up mesh build time of all three suits, are measured and reported;
  - the reviewer checks the no-waste rules of Design §Meshes by reading.
- A10 `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass. The four scene scripts write 720p shots.
- A11 Art (critic, 720p, standing):
  - no undersuit shows on the hips, waist, flanks, back or neck of the medium and heavy outside the four flex rings and the cut edges round orbs, mounts and sockets;
  - the stack reads as one column from throat to crotch, standing on the mail with no gap at its edges;
  - the mail meets the pack with no gap;
  - the pelvis flows into the thighs (no ring, no leotard edge).
  Clipping of plates when bent is accepted (R2').

## Test contract

Never pin a scale count, a column count, a thickness value, a pitch, a span or a vertex total as a literal. Pin the documented rules, A1-A5, symmetry and determinism. The tester computes `δ`, `U`, `M`, `t`, `e`, `ov` from `suitGeometry` and `armorLayout`.

- `buildDrapedChevron`:
  - classes: K = 1 and 4; flat rows; curved rows; mismatched, even or short rows (empty); `thickness <= 0` (empty);
  - vertex count `72 K` and lip count `12 K`;
  - every vertex is a corner or corner plus normal times thickness;
  - each piece closed with positive volume;
  - deterministic.
- `TubeShellShape::end_radius`: the existing `buildTubeShell` classes rerun with `end_radius` 0 (identical to today, bit for bit) and with a conic shell. Outer vertices lie on the interpolated circle (1e-3).
- `mailCastOutsideMm`: equals the documented `min` of the named terms at random points per part, and is never larger than either term.
- `castSurface` / `castSheet`:
  - the point has `|value| <= 0.01`;
  - it lies on the documented ray or line (1e-6 off it);
  - points 1, 5 and 20 mm farther out along it are outside;
  - the normal is unit;
  - a ray between the legs below the crotch (pelvis surface, `s` past `crotch_up`, zero angle) gives nullopt;
  - on the neck (no muscles) the point equals the host capsule's surface point (1e-2).
- `armorKeepOutMm`: negative at each pod centre, at each connector's midpoint and at each socket root; equals the documented `min` at random points; positive far from the body.
- `mailSurface`:
  - nullopt for the light, for unmailed kinds and joints;
  - the torso ranges reach the documented heights (joint span plus `e`);
  - limb trims equal `f_j` at flex ends only;
  - the thigh starts at `crotch_up` height;
  - mirror rule; `zero` unit and orthogonal.
- `mailScales`:
  - the row pitch is uniform;
  - before cuts, `n_i` equals the formula from the sampled perimeter: the tester recomputes it with `castSurface`, and checks the count via the column indices of the surviving scales, which fit the angle grid;
  - every tip satisfies `|value| <= 0.01`;
  - every vertex has `mailCastOutsideMm <= 4 ts + 0.5`;
  - no vertex has `armorKeepOutMm < 0`;
  - no torso scale has every vertex at `chestBaseOutsideMm < 0`;
  - left mirrors right; deterministic.
- `mailGaps`:
  - empty per suit and mailed part (A2, `size = "large"` allowed);
  - `mailGapsOf` with one whole interior row removed is non-empty, and every reported point lies within that row's `s` range;
  - with no scales it is non-empty on every mailed part;
  - every reported point satisfies the documented sample filters.
- `armorPieceThickness`: the formula per piece and suit, built in the test from the tables; every value at least 2 on the shipped suits.
- `frontStack`: A4 relations, the host seam rule, the span rule from the documented `W` and the span fields, emissive lips; empty on the light.
- `pauldronPlates`: corner distances from the joint centre equal `r_j` (leading) and `r_j + t_p` (trailing) (1e-3); tips at increasing `alpha`; count `shoulder_chevrons`.
- `shinPlates`: corners at `M` and `M + t_s` along the cast normal; no corner with `armorKeepOutMm < 0`; at most `shin_chevrons`.
- `armorBoundOutsideMm`: equals the documented min at random points; inside every host's envelope it is `<= 0`.
- `armorEnvelopeExcessMm`: A1 for every part and suit; `-infinity` for `k_backpack`, `k_jaw`, `k_hand`.
- `scaleMailCovers` (modelling): every kind per the new list. `ArmorLayout`: the static clauses (relations), not the values.
- `buildSuitMeshes`: per part, the armour is exactly the documented pieces in order. Counts come from `mailScales`, `frontStack`, `pauldronPlates`, `shinPlates` and the tube shells (`48` per scale, `72 K` per draped chevron). Left mirrors right; the helmet is unchanged against a stored hash of its vertex data computed on `main` at step 0.
- R5 measurement (`tests/render_sim/armor_flame_measure_test.cc`): per suit, for every pose of `thrusterCheckPoses()` and each of the 26 world exhausts, build `thrusterPodPoses` and `suitMeshDraws` (mesh, armour on). A firing pod's flame (sampled as compact-pods §Fired flames: `p_j`, `f_j`) hits part `i`'s armour when some posed armour vertex of `i` lies within `f_j` of some `p_j`. Log every `(pose, exhaust, pod, part)` and the count per suit. Assert only that the run is finite and deterministic.
- Smoke (`tests/render_sim`, through `stepWorld`): one medium and one heavy agent stand, walk, crouch and look to −89° and +89° for one second each. On every frame:
  - `suitMeshDraws` (mesh, armour on) gives one draw per part with armour where `buildSuitMeshes` has it;
  - every frame is finite and orthonormal;
  - at the standing rest frame, every posed armour vertex lies within 0.5 mm of its part's bound carried by the same bone.
- Must not be tested: counts as literals, thickness values, colours beyond tones, glow levels, armour vertex totals, the R5 counts, timing.

## Playtest steps

Settings: `./play --host`, `testbed`, 1280×720, graphics `suit_model = mesh`, third person (`Z`); Medium, then Heavy, then Light.

1. Standing, orbit each suit at about 1.5 m.
   - Correct:
     - Medium and heavy are mailed from the neck to the ankles. Narrow dark rings show only at the elbows, knees, ankles and armpits.
     - The pelvis mail laps over the thigh tops with no line at the hip.
     - One thin chevron column runs from the throat to the crotch, a few mm proud of the mail, with mail visible right up to its edges.
     - Pauldrons hug the shoulder; shin shells are closed at the back with no black inside.
     - The mail runs under the pack edge.
     - The light looks as before with thinner, tighter plates.
   - Wrong: bare undersuit at the hips, waist, flanks or neck; a gap or a cut-back strip of bare suit beside the stack; a step in the stack at the waist or the hip; plates standing off the body; scales through an orb, pan, strut or the arm's socket.
   - Over-corrected: mail so thick the suits read bulkier than mid detail; the stack too faint to read; the codpiece larger than the hand.
2. Walk, crouch, ski, and look fully down and up.
   - Correct: the scales move with their limbs and the rings open and close at the joints. The stack is one column again when upright.
   - Accepted: plates clipping into each other while bent over.
3. Jet in every direction. Note any flame passing through mail or a plate (R5: measured, reported, not a blocker).

## Sequencing

Every step builds and passes `tools/run_tests.sh` on its own. The plan cannot run in parallel with any plan touching `render/suit_mesh*`, `render/plate_mesh*`, `render/armor_fit*`, `render/loft_mesh*`, `animation/thruster_mount*`, `unbound/modelling/suit/armor.hpp` or `tests/render_sim/suit_mesh*`.

0. **Preconditions.** The five plans are on `main`. Note the kernel hash and store the helmet layers' vertex hash for A7.
1. **Plate leaf (no behaviour change).** `render:plate_mesh` with the moved builders, `suit_mesh.hpp` including it, and the BUILD and dependency rules updated. Add `DrapedChevron` / `buildDrapedChevron` and `TubeShellShape::end_radius` (0 default, identical meshes). Tests.
2. **Fit basics and baseline.** `render:armor_fit` with:
   - `mailCastOutsideMm`, `castSurface`, `castSheet`, `armorKeepOutMm`, `armorPieceThickness`;
   - `armorBoundOutsideMm`, `armorEnvelopeExcessMm`;
   - `MailSurface` / `mailSurface`, using the new mailed list as a local rule until step 3 flips `scaleMailCovers`.
   Log (do not assert) `armorEnvelopeExcessMm` of today's armour per part as the baseline. Tests.
3. **Mail and coverage.**
   - `mailScales`, `mailGaps(Of)`; `scaleMailCovers` adds yoke and pelvis; `buildSuitMeshes` lays mail through `mailScales`.
   - Delete `buildScaleMail`, `ScaleMailShape`, `undersuitRings`, `torsoRings` and `podScaleKeepOuts`.
   - Assert A2 and A3, and A1 for neck, yoke, upper arm and thigh. Keep logging the others, which still carry old plates.
4. **Stack.** `pelvis_chevrons` (data and static asserts), `frontStack`, the stack in chest, abdomen and pelvis armour; the cascades deleted. A4; A1 for abdomen and pelvis.
5. **Pieces.**
   - Pauldron, forearm shell, shin chevrons and shell, boot, and the harness re-cast.
   - Delete `armorOvershoot` and `armorReach`; rewrite the `render_sim` envelope check.
   - Assert A1 for every part, and A5.
6. **Measurement and smoke.** The R5 test and the smoke. A9 measured and reported.
7. **Scene scripts and art round.**
   - Scripts in `tools/scene_viewer/scenes/`, each writing `/tmp/unbound_sv/armor-refit/<script>/<camera>_1280x720/` with `--size 1280x720 --suit-model mesh --mesh-armor on --at 100`:
     - `armor_a_mail.sh`: medium and heavy; cameras front, side, back, third; `--distance 1500`, `--weapons melee,none,none,none,none,none`; mail and skirt.
     - `armor_b_stack.sh`: medium and heavy; front and side; `--distance 1500`; once more with `--do 0:look:0,-89@0` (bent) and once with `--fov 30`.
     - `armor_c_light.sh`: light; front, side, back; `--distance 1500`.
     - `armor_d_motion.sh`: as `anatomy_d_motion.sh` with `--mesh-armor on`, per suit.
   - Knobs only (Design §Tuning knobs); log every move.

Stop conditions (stop, commit the WIP on the branch, report to the orchestrator):
1. A1 fails for a piece whose thickness is at 2 mm with its knobs at their limits. Report part, vertex and value.
2. A2 cannot be made empty with the knobs. Report the parts, the gap samples and pictures.
3. A7 breaks, in particular any kernel-hash change (the armour is presentation only).

## Out of scope / follow-ups

- Heavy armour plates (draft: after the medium and light are done).
- Texture-based scale mail (draft: once the renderer can).
- A graphics split into "ultra" (this plan's full armour) and "high" (a reduced set), for smaller machines (developer 2026-10-06). Medium detail already serves them meanwhile.
- Flames through armour, if R5's log shows visible cases (an armour term in compact-pods' check, or a pod re-search).
- Plate clipping when bent (accepted, R2'), glow-lip dotting at 1080p ((e), a shading matter), and strap whiskers at the neck base ((c)) if the art round still sees them.
- The helmet pass: V-form eyes, the heavy's third eye (run log O2), crest and chin plate tones (O12 (a)).
- Auxiliary arms and the hand-over (step 5).

## Open questions

None. The developer's answers of 2026-10-06 are recorded above: R1' skirt, R2' stack to the crotch on uncut mail, R4' ridge dropped, R5 flames measured. With the approval came one more: no hard vertex limit, no waste (Design §Meshes, A9).

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source:
  - `ArmorLayout` and `suitGeometry` values;
  - E2's formula and the planner's `floor(t / 3)` stack cap (developer "few mm");
  - engineering: `k_flex_ring_mm`, `k_mail_cast_reach_mm`, the trace step and tolerances; no vertex budget (developer);
  - planner: `pelvis_chevrons = 4`, the pauldron step and width (kept from the 2026-10-05 plan).
- [x] No new dependency edge violates MAP.md: `render:plate_mesh` is a leaf; `render:armor_fit` goes to render, modelling and `animation:thruster_mount`; no cycle (E7).
- [x] Simulation invariants hold: no sim change, presentation only; a kernel-hash change is a stop.
- [x] Acceptance criteria and test contract cover every "In" scope line: S1 tests and A5; S2 A1-A4; S3 tests; S4 A1, A4, A5, A9; S5 A8; S6 A6, A10, A11.
- [x] Open questions empty.
