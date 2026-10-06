# PLAN-armor-refit: gapless scale mail on the muscled undersuit, one delicate frontal chevron stack, every plate inside the armour envelope, the pack ridge re-laid

Status: ready (waits for PLAN-pack-mounts, which is blocked since 2026-10-06, D25)
High pair: yes (the scale-mail generator is rewritten from loft rings to the anatomy surface with a coverage proof; every plate builder is re-seated under a hard envelope; the pack ridge must clear stows and flames)
Backlog source: docs/backlog/remodelling-prompt.md, "Step 4: Revisit the high model", item 4b (plan 4 of 4 of step 4; after PLAN-pack-mounts)
Concept sources: `csvs/unbound - armors - public summary.csv` row ",differences,""silhouette of light/medium/heavy armor is distinct, notable difference in size ..."""; the draft, quoted below.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

The draft, quoted (4b, the parts this plan delivers):
- "meshes where they are now, adapted to new shape and sizes BUT"
- "- medium: alpha: scale mail shall not have any gaps (e.g., hips) -> I guess in the next refactor (once the rendering system is able to), the mail _could_ be done via textures for performance and convenience? beta: frontal armor chevrons shall be more delicate, fitting tighter to the armor and the full front shall read as ONE stack of chevrons when standing upright."
- "- heavy: shall get a set of heavy armor plates in addition to medium, postponed once more until medium and light are done." (The heavy keeps the medium's armour layout here.)
- Step 1 draft: the inflation gives "room for the armor/suit meshes keeping a similar visual mass in both modes".

Inherits PLAN-anatomy-mesh (S1 to S6, P1 to P5), PLAN-utility-arm-mesh (U1, U2, M1 to M4) and PLAN-pack-mounts (S3, S4, K1 to K3, Q1 to Q5). Steps 1 to 3 are frozen. Restated where this plan acts on them:
- P2 (PLAN-anatomy-mesh): the undersuit fits inside the drawn part (half inflation); the armour fits inside the envelope (`envelopePart`, full inflation). This plan makes the armour half a promise.
- Q1 (PLAN-pack-mounts): no armour may change a single firing.
- K2 (PLAN-pack-mounts): the ridge was dropped there; R4 below re-lays it.

## Developer decisions (planning session 2026-10-05)

- R1 Mail runs up to every joint and leaves a narrow bare flex ring (dark undersuit) at each joint, so limbs bend without scales crossing. The shoulder stays under its pauldron. Mail covers every anatomy part: neck, yoke, chest, abdomen, pelvis (hips included), upper arm, forearm, thigh and shin.
- R2 The frontal chevron stack replaces the mail under it. One lapping cascade runs from the neck base down the front centre to the abdomen's bottom, laid on the undersuit. The scales stop at its edges.
- R3 The heavy keeps the medium's armour layout (plates postponed by the draft). The light has no mail and no stack (unchanged).
- R4 The pack's dorsal ridge is re-laid on the new pack, light, medium and heavy alike. It is one chevron run down the pack's rear centre line with glowing lips, clear of stows, hanging guns and flames.
- Textures for the mail wait for a renderer that has them (draft).

Planner decisions (engineering):
- E1 **Hard envelope.** Every armour vertex of part `i` lies inside `envelopePart(core part i, inflation)` within 0.5 mm. The exceptions are the light's harness and the ridge, which belong to the pack (PLAN-pack-mounts A6; R4 below). This closes ISSUES "Mannequin-skeleton leftovers" (f)(d) for every part.
- E2 **Thickness from the room left.** A piece's plate thickness is `t_piece = min(plate_thickness, floor((δ − seat) / laps))`.
  - `δ` is the inflation. `seat` is how far what lies under the piece may reach past the core: the undersuit `U = drawnInflation(kind, δ)` where a muscle can lie under it, 0 over the bare core, plus the mail layer `M = 4 · scale_thickness` where mail lies under it.
  - `laps` is 4 for a lapped cascade with lift `2 t`, 3 for a surface-chevron stack with lift `t`, and 1 for a single slab.
  - The tests then check E1 directly; the formula is the first pass, not the promise.
- E3 **Mail is laid by ray casting onto the undersuit**, not on loft rings. Each mailed part gets an axis polyline. Rows step along it; each scale's tip is where a ray from the axis, perpendicular to it, meets `undersuitOutsideMm == 0`, and its normal is that solid's gradient. Scales then hug the muscles. `undersuitRings` and `buildScaleMail` are deleted with their last users.
- E4 **"No gaps" is a coverage promise on surface samples.** It covers every undersuit surface point of a mailed part whose normal is within 45° of horizontal (tops and undersides are hidden by the neighbouring parts), outside the flex rings, the stack band, pod keep-outs and mount footprints. Each such point must lie under the footprint of some scale or stack chevron.

## Goal

The medium and heavy read as armoured all over: mail with no gaps from neck to shins, a single tight chevron stack down the front, pauldrons and shells that fit the new body. All of it stays inside the volume the step 1 to 3 clearances were proven on, so no flame, arm or gun promise moves. This finishes the high-detail refit of step 4.

## Scope

- In:
  - The ray-cast mail generator (`MailSurface`, `buildSurfaceMail`), the mailed parts and ranges (R1), the flex rings, and the coverage check `mailGaps`.
  - The frontal stack (R2): placements, continuity across the chest/abdomen seam, the mail cut-out.
  - Re-seating of every other armour piece (pauldron, forearm shell, shin chevrons and shell, boot, the light's straps and band) under E1 and E2.
  - The pack ridge (R4): placements, its stow and flame filter, its mesh.
  - Deletions: `undersuitRings`, `buildScaleMail`, `armorReach`, the old torso cascade path, the gluteal remnants if any.
  - Scene scripts `armor_a` to `armor_d` and the art round.
- Out (do not add): heavy plates (R3); textures; mid or capsule changes; anything the step 1 to 3 plans or the three earlier step 4 plans fix (body, undersuit, helmet, hands, arm, mounts, harness topology); new config or keys.

## Current state

- `unbound/modelling/suit/armor.hpp`: `ArmorLayout` (`plate_thickness` 6/9/10; `scale_thickness` 3, `scale_width` 50, `scale_length` 80, `scale_overlap_percent` 40, `scale_mail`; `strap_band_rows`, `chest_chevrons` 5, `abdomen_chevrons` 4, `chevron_overlap_percent` 30, spans, `shoulder_chevrons`, `shin_chevrons`, `helmet_optics`, `helmet_crest_plates`), `scaleMailCovers`, `armorReach`.
- `src/unbound/render/suit_mesh.hpp/.cpp` after PLAN-anatomy-mesh and PLAN-pack-mounts:
  - `buildSuitMeshes` returns `{base, armor}` per part. The armour layer is today's plates: the scale mail on `undersuitRings`, the torso cascades (`buildChevron` in a virtual box), the pauldron, the forearm `buildTubeShell`, the shin chevrons and shell, the boot (base layer), the light's straps, band, back runs and belt wrap.
  - Builders: `buildSurfaceChevron` (`SurfaceChevron`), `buildChevron` (`ChevronShape`), `ScaleMailShape`/`buildScaleMail`, `TubeShellShape`/`buildTubeShell`, `podKeepOuts`, `podScaleKeepOuts`, `armorOvershoot`.
- `unbound/modelling/anatomy.hpp`: `undersuitOutsideMm`, `anatomyHost`, `hasAnatomy`. `animation:thruster_mount`: `thrusterMounts`, `mountOutsideMm`, `integratedPackPart`, `chestBaseOutsideMm`, `thrusterMountStaticViolations` (with `MountPart`). `animation:arm_layout`: stow solids, `armGunSet`, hanging guns.
- ISSUES "Mannequin-skeleton leftovers" (f)(d) (mesh-mode reach overshoot per part); "Plate-second-pass leftovers": (a) the shin shell is open at the back and shows a black interior; (b) a comb of black T-slits under the heavy's chest cascade; (c) strap whiskers at the neck base; (d) forward spikes above the heavy's knee; (e) glow lips break into dots at 1080p; (g) the heavy's collar reads as a ring of spikes. (b), (d) and (g) come from the plates this plan rewrites and are re-judged in its art round.

## Design

### Names

- Per suit: `δ = inflation`, `t = plate_thickness`, `ts = scale_thickness`, `U(kind) = drawnInflation(kind, δ)`, `M = scale_mail ? 4 ts : 0`.
- Part `i`'s envelope is `Env_i = envelopePart(core part i, δ)`.

### Mail (R1, E3; medium and heavy, `scale_mail`)

- Mailed parts: `k_neck`, `k_yoke`, `k_chest`, `k_abdomen`, `k_pelvis`, `k_upper_arm`, `k_forearm`, `k_thigh`, `k_shin`. `scaleMailCovers` gains `k_yoke` and `k_pelvis`.
- Axis polyline and range per part, body frame at rest:
  - limbs: `a → b` of the core capsule, trimmed by `f_j` at each end that lies on a flex joint (shoulder, elbow, hip, knee, ankle);
  - neck: neck joint → head joint (no trim at the head; the helmet covers it);
  - yoke, chest, abdomen, pelvis: the vertical line through the part's centre, from its top face to its bottom face, each extended by one row overlap (`p' · scale_overlap_percent / 100`) into the part below so the rows of the two parts lap at rest (waist and hips).
- Flex ring: `f_j = k_joint_draw_share · r_joint + k_flex_ring_mm`, `r_joint` the core joint radius, `k_flex_ring_mm = 12` (engineering: a ring about as wide as a scale is thick ×4).
- Rows: as today's rule (`m`, `f`, `L'`, `p'`, row `i`'s tips at `s_i = L' + i p'`), with `S` the trimmed axis length.
- Columns:
  - `n_i = max(3, round(C_i / width), seat term)`, `C_i` the perimeter of the cast section at `s_i − L'/2`, sampled at 64 angles;
  - the seat term is today's with `rho_i = C_i / 2π`;
  - half-column offset on odd rows as today.
- Scale `j` of row `i`:
  - angle `t_ij = 2π (j + (i odd ? ½ : 0)) / n_i`;
  - tip `T = cast(s_i, t_ij)`, the first point along the ray from the axis point at `s_i`, perpendicular to the axis at angle `t_ij` (zero angle = body `forward`, positive toward `right` for right parts, mirrored for left), where `undersuitOutsideMm` reaches 0 (bisection to 0.01 mm from the axis outward to the drawn part's bound);
  - `toward` = unit(`T − cast(s_i − L', t_ij)`); `length` = their distance; `normal` = the solid's unit gradient at `T`, made orthogonal to `toward`;
  - `width = C_i / n_i · (1 + 2 · k_surface_chevron_point_share)`, so neighbours lap across;
  - `thickness = ts`, `lift = 2 ts` (0 on row 0), tone `k_primary`, no lip.
- Left out, whole scales: every scale with a vertex inside a pod keep-out (`podScaleKeepOuts`), a mount solid (`mountOutsideMm < 0`, chest and shin), the integrated pack (chest), or the stack band (R2).
- A left part's mail is its right twin's mirrored, as today.

### Frontal stack (R2; medium and heavy)

- `n = chest_chevrons + abdomen_chevrons` chevrons on the front centre line, one cascade from the chest's top face `− t_c` to the abdomen's bottom face `+ 3 t_c`, with a uniform pitch `q` across the chest/abdomen seam.
- Chevron `k`:
  - tip `T_k = cast_front(y_k)` with `y_k` its height (the forward ray at `x = 0` onto the chest or abdomen undersuit, whichever part `y_k` lies in), pointing down along the surface;
  - `toward` and `normal` as for mail;
  - `length = q · (1 + chevron_overlap_percent / 100)`;
  - `width = 2 · span_k · W(y_k)`, `W(y)` the host's core half width at that height, `span_k` linear from `neck_chevron_span_percent / 100` (k = 0) through `chest_chevron_span_percent / 100` (k = 1) to `abdomen_bottom_span_percent / 100` (k = n − 1);
  - `thickness = lift = t_c = min(t / 2, floor((δ − U) / 3))` (E2, `laps` 3);
  - `point_share = k_run_chevron_point_share`; lips of all but chevron 0 `k_emissive`.
- Chevron `k` belongs to the chest's armour mesh if `y_k >= chest_joint_up`, else to the abdomen's. Each is in its bone's frame, so at rest they form one stack.
- Stack band: the union of the chevrons' footprints grown by `ts` sideways. No mail scale has a vertex inside it.
- Today's virtual-box cascades (`buildChevron` with `ChevronShape` on chest and abdomen) are deleted.

### Other pieces, re-seated (E1, E2; all suits)

- **Pauldron** (`k_shoulder_joint`): `shoulder_chevrons` surface chevrons in a cascade over the upper-outer cap of the core joint sphere, seated on it.
  - Tips along the great circle from the sphere's top toward `unit(+x − y)` (down-outward), stepping `2π r_j / 12` (engineering: a twelfth of the circumference).
  - Width `1.2 r_j` (planner: wider than the upper arm), length `step · (1 + chevron_overlap_percent / 100)`.
  - `t_p = min(t, floor(δ / 4))`, `lift = 2 t_p`; lips of all but the first `k_emissive`.
- **Forearm shell**: `buildTubeShell` with a new `end_radius` (conic):
  - radii `r_a + δ` and `r_b' + δ` at its ends, `r_b'` the core radius at the shell's far end;
  - thickness `min(t, δ − U − M)`;
  - otherwise today's arc, facets and start point.

  Its outer face then lies on the envelope.
- **Shin**:
  - front chevrons seated on the mail surface (cast at `x = 0`, front), `t_s = min(t, floor((δ − M) / 4))`, today's count and lapping;
  - the rear shell conic as the forearm's, thickness `min(t, δ − U − M)`, arc closed to `1` (closes "Plate-second-pass leftovers" (a): no open back), cut by `podKeepOuts` and the ankle mount solids.
- **Boot** (base layer, `k_foot`): the faceted loft's ring points placed on the envelope's rounded box (`Env_foot`) instead of the sharp box, so its corners no longer overshoot.
- **Light straps, band, back runs, belt wrap**: unchanged placement; thickness `min(t, floor((δ − U) / 3))` with lift `t` (the harness becomes a stack, not a lapped layer).
- **Helmet**: done in PLAN-anatomy-mesh; unchanged.

### Pack ridge (R4)

- Placements `packRidge(suit)`: surface chevrons on the integrated pack's rear centre line (`x = 0`, the rear face), pointing down.
  - From `L.backpack_top − ts` to `L.backpack_bottom + scale_length`.
  - `scale_length` long, `scale_width` wide, pitch `scale_length · (1 − scale_overlap_percent / 100)`, uniform rescaled to fill exactly as the mail rows.
  - `thickness = ts`, `lift = 2 ts`; lips of all but the first `k_emissive`.
- Filter: a chevron is left out (whole) when its bounding box (along × across × `lift + thickness`) meets:
  - any stow solid of the suit's maximal stow set (every stow position occupied by the largest gun of its class, `animation:arm_layout`'s stow solids), or a hanging arm gun;
  - or a flame of `thrusterMountStaticViolations`' rule (a new `MountPart::k_ridge` in that check).
- The surviving count is logged per suit. Zero survivors is not a stop: it is reported at the art round.
- The ridge is part of the `k_backpack` armour layer.

### Deletions

- `undersuitRings`, `ScaleMailShape`, `buildScaleMail`, the virtual-box torso cascades, `armorReach` and `armorOvershoot` (E1 replaces them), each with its tests.
- `ArmorLayout` keeps its fields. `scaleMailCovers` changes as above.

### Public API sketch

```cpp
// src/unbound/render/armor_fit.hpp  (new target render:armor_fit; pure)

inline constexpr double k_flex_ring_mm = 12.0;

/// \brief Where a part's mail is laid: the axis polyline `axis` (body frame, mm, rest), the
///   arc-length range `[s_begin, s_end]` along it, the part (`suitCoreBody` index) whose
///   `undersuitOutsideMm` the rays are cast onto, and the zero-angle direction `zero` (unit,
///   orthogonal to the axis at every point; `forward` for every part, its mirror rule as Design).
struct MailSurface { std::vector<std::array<double, 3>> axis; double s_begin; double s_end;
                     std::size_t part; std::array<double, 3> zero; };

/// \brief The mail surface of part `i` per Design §Mail (axis, range with flex trims and the
///   one-row extension into the part below), or nullopt when the suit has no mail or the part is
///   not mailed. \pre `suit` valid; `i < k_body_part_max`.
[[nodiscard]] std::optional<MailSurface> mailSurface(suit::SuitType suit, std::size_t i);

/// \brief The point where the ray from axis point `s`, perpendicular to the axis at angle `t`
///   from `surface.zero`, first meets `undersuitOutsideMm(suit, surface.part, ·) == 0`, and the
///   solid's unit gradient there. Bisection to 0.01 mm. Pure.
/// \pre `s` within the range; the axis point inside the undersuit.
struct SurfacePoint { std::array<double, 3> point; std::array<double, 3> normal; };
[[nodiscard]] SurfacePoint castSurface(suit::SuitType suit, MailSurface const& surface, double s,
                                       double t);

/// \brief Every mail scale of part `i` (Design §Mail) as `SurfaceChevron`s in the body frame,
///   row by row, column by column, after the keep-out, mount, pack and stack-band filters.
///   Empty when `mailSurface` is nullopt. Deterministic. \pre as `mailSurface`.
[[nodiscard]] std::vector<SurfaceChevron> mailScales(suit::SuitType suit, std::size_t i);

/// \brief The frontal stack (Design §Frontal stack) as `SurfaceChevron`s in the body frame, top
///   to bottom, each with the index of the part (chest or abdomen) whose armour mesh carries it.
///   Empty for a suit without `scale_mail`. Tips at `right == 0`; heights strictly decreasing with
///   one pitch (1e-3) across the seam; widths by the documented span rule. \pre `suit` valid.
struct PlacedChevron { SurfaceChevron chevron; std::size_t part; };
[[nodiscard]] std::vector<PlacedChevron> frontStack(suit::SuitType suit);

/// \brief Every surface sample of part `i`'s undersuit that E4 requires covered and that lies under
///   no mail scale's and no stack chevron's footprint (the point projected along the chevron's
///   `normal` falls inside its V outline). Samples: `castSurface` at `s` every 5 mm over the
///   range and `t` every `5 / rho` radians, kept when the normal is within 45 degrees of
///   horizontal and the point is outside the flex rings, the stack band, every pod keep-out and
///   every mount solid. Empty means gapless. Pure. \pre as `mailSurface`.
[[nodiscard]] std::vector<std::array<double, 3>> mailGaps(suit::SuitType suit, std::size_t i);

/// \brief As `mailGaps`, with `scales` (body frame) in place of `mailScales(suit, i)`; the stack
///   chevrons still count as cover. `mailGaps(suit, i) == mailGapsOf(suit, i, mailScales(suit,
///   i))`. Pure. \pre as `mailSurface`.
[[nodiscard]] std::vector<std::array<double, 3>> mailGapsOf(suit::SuitType suit, std::size_t i,
                                                            std::span<SurfaceChevron const> scales);

/// \brief The plate thickness of `piece` on `suit` per E2 (`min(plate_thickness, floor((delta -
///   seat) / laps))`). Pure. \pre `suit` valid.
enum class ArmorPiece : std::uint8_t { k_stack, k_pauldron, k_forearm_shell, k_shin_chevrons,
                                       k_shin_shell, k_harness };
[[nodiscard]] MilliMeterI32 armorPieceThickness(suit::SuitType suit, ArmorPiece piece);

/// \brief The ridge chevrons on the pack (Design §Pack ridge), top to bottom, after the stow and
///   flame filters; and how many the filter left out. \pre `suit` valid.
struct PackRidge { std::vector<SurfaceChevron> chevrons; std::size_t left_out; };
[[nodiscard]] PackRidge packRidge(suit::SuitType suit);

/// \brief How far (mm) the farthest armour vertex of part `i` of `buildSuitMeshes(suit)` lies
///   outside `Env_i` (negative: all inside), with the light's harness and the ridge measured
///   against `Env_i` united with the integrated pack. E1 promises `<= 0.5` for every part. Pure.
[[nodiscard]] double armorEnvelopeExcessMm(suit::SuitType suit, std::size_t i);

// render/suit_mesh.hpp: TubeShellShape gains `float end_radius` (0: equal to `radius`; the shell
//   is conic from `radius` at start to `end_radius` at end; every documented bound of
//   buildTubeShell holds with the radius interpolated along the segment). ScaleMailShape,
//   buildScaleMail, undersuitRings, armorOvershoot deleted. buildSuitMeshes armour per kind:
//   mail scales (mailScales) for mailed kinds; the stack chevrons on chest/abdomen; the pauldron,
//   forearm, shin and harness per Design §Other pieces; the ridge on k_backpack; every piece
//   built with buildSurfaceChevron / buildTubeShell in the part's bone frame.
// animation/thruster_mount.hpp: MountPart gains k_ridge; thrusterMountStaticViolations includes
//   the ridge placements of packRidge before filtering (packRidge filters with it).
// modelling/suit/armor.hpp: scaleMailCovers adds k_yoke and k_pelvis; armorReach deleted.
```

## Acceptance criteria

Each holds for every suit unless stated otherwise (medium and heavy for mail and stack).

- A1 E1: `armorEnvelopeExcessMm(suit, i) <= 0.5` for every part `i`.
- A2 E4: `mailGaps(suit, i)` is empty for every mailed part.
- A3 Flex rings: no mail vertex lies within `f_j` of a flex joint's centre.
- A4 The stack: `frontStack` gives `chest_chevrons + abdomen_chevrons` chevrons, tips on `right == 0`, one pitch across the seam (1e-3), each lapping the next by `chevron_overlap_percent`. No mail scale enters the stack band. No `ChevronShape` virtual-box cascade remains on the torso.
- A5 Pieces: thicknesses per `armorPieceThickness`; the forearm and shin shells are conic; the shin shell is closed at the back (`arc == 1`).
- A6 Ridge: no surviving chevron meets a stow solid, a hanging gun or a flame (the static check with `k_ridge` stays empty). The survivor count is logged per suit.
- A7 Unchanged: every step 1 to 3 assertion, PLAN-pack-mounts A2 and A3 (mounts, clearance bits, strict fields, coverage), no sim change, `k_kernel_identity_hash` unchanged.
- A8 Deletions done: no `undersuitRings`, `buildScaleMail`, `ScaleMailShape`, `armorReach`, `armorOvershoot` in `src/`, `unbound/`, `tools/`, `tests/`.
- A9 Budget: the armour layers of one suit total at most `k_armor_suit_vertex_max = 200000` vertices (engineering: about four times today's ~50k heavy mail, room for pelvis and yoke). The start-up mesh build of all three suits is measured and reported.
- A10 `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` pass; the four scene scripts write 720p shots.

## Test contract

Never pin a count of scales, a thickness value, a pitch or a span as a literal. Pin the documented rules, A1 to A6, and symmetry.

- `mailSurface`:
  - nullopt for the light, for unmailed kinds and for joints;
  - limb trims equal `f_j` at flex ends;
  - the torso ranges extend one row overlap into the part below;
  - mirror rule.
- `castSurface`: the returned point has `|undersuitOutsideMm| <= 0.01`; it lies on the documented ray; the normal is unit; on a part without muscles (neck) the point equals the host capsule's surface point (1e-2).
- `mailScales`:
  - row and column rules (row pitch uniform; `n_i` per the formula from the sampled perimeter);
  - every tip on the undersuit (0.01);
  - no scale vertex inside a keep-out, mount, pack or stack band;
  - left mirrors right;
  - deterministic.
- `mailGaps`: empty (A2) per suit and part, `size = "large"` allowed. `mailGapsOf` with one whole row of `mailScales` removed is non-empty, and every reported point lies within that row's along-range; with no scales at all it reports every required sample outside the stack band.
- `frontStack`: A4 relations; the chevron's part follows the seam rule; widths by the span rule (from the documented `W`).
- `armorPieceThickness`: the E2 formula per piece and suit, built in the test from `ArmorLayout`, `drawnInflation` and the seat rule.
- `buildTubeShell` with `end_radius`: the existing classes rerun with a conic shell; outer vertices on the interpolated circle (1e-3).
- `packRidge`: survivors clear stows, hanging guns (sampled solids) and flames; survivors + `left_out` equals the unfiltered count.
- `armorEnvelopeExcessMm`: A1 for every part and suit.
- `buildSuitMeshes`: per part, the armour layer is the documented pieces (counts of chevrons from the placement functions, 48 vertices each); left/right mirror.
- Smoke (stepWorld): the PLAN-anatomy-mesh smoke rerun with the new armour; `suitMeshDraws` counts and frames unchanged in structure.
- Must not be tested: scale or chevron counts as literals, thickness values, colours beyond tones, glow levels, vertex totals under the budget.

## Playtest steps

Settings: `./play --host`, `testbed`, `suit_model = mesh`, third person; Medium and Heavy (then Light). 1280×720.

1. Standing, orbit each suit closely.
   - Correct:
     - Medium and heavy are mailed everywhere, with no undersuit showing on the hips, waist, flanks or neck. Narrow dark rings show only at the elbows, knees, hips and ankles.
     - One thin chevron stack runs from the throat to the belly and reads as a single column.
     - Pauldrons hug the shoulder; the shin shells are closed at the back.
     - A chevron ridge runs down the pack (where the stows leave room).
     - The light is unchanged except slimmer plates.
   - Wrong: gaps in the mail at the hips or waist; a step or gap in the stack at the chest/abdomen seam; plates standing off the body; scales poking through the stack; a ridge chevron under a stowed gun.
   - Over-corrected: mail so thick the suits read bulkier than mid detail; the stack too faint to read.
2. Walk, crouch, ski and look up and down.
   - Correct: scales move with their limbs; the flex rings open and close at the joints; the stack bends at the waist and is one column again when upright.
3. Jet in every direction: no flame enters any plate or the ridge.

## Sequencing

1. **Envelope measurement first (green).** `armorEnvelopeExcessMm` over today's armour, logged (not asserted) to fix the baseline.
2. **Mail surface and casting (green).** `render:armor_fit` with `MailSurface`, `mailSurface`, `castSurface`, tests.
3. **Mail and coverage (green).** `mailScales`, `mailGaps`; `buildSuitMeshes` switches mail to `mailScales`; `scaleMailCovers` adds yoke and pelvis; `buildScaleMail`, `ScaleMailShape`, `undersuitRings` deleted; A2, A3.
4. **Stack (green).** `frontStack`, the band cut-out, the virtual-box cascades deleted; A4.
5. **Pieces (green).** `armorPieceThickness`; `TubeShellShape::end_radius`; pauldron, forearm, shin, boot, harness re-seated; `armorReach` and `armorOvershoot` deleted; A1 and A5 asserted.
6. **Ridge (green).** `MountPart::k_ridge`; `packRidge`; the ridge mesh; A6.
7. **Scene scripts and art round.** `armor_a_mail.sh` (medium, heavy: front, side, back, three-quarter, 1.5 m), `armor_b_stack.sh` (front, side, standing and crouched, looking down), `armor_c_light.sh` (light pieces), `armor_d_motion.sh` (as `mannequin_c_motion.sh`, mesh). Knobs: `k_flex_ring_mm` in [6, 20], the pauldron width and step shares ±20 %, the stack's `t_c` share (≥ 2 mm), `ts` for the mail in [2, 3] mm, `k_surface_chevron_point_share` overlap factor. Log every move.

Runs after PLAN-pack-mounts. Cannot run in parallel with any plan touching `render/suit_mesh*`, `render/armor_fit*`, `animation/thruster_mount*` or `unbound/modelling/suit/armor.hpp`.

Stop conditions (stop, commit the WIP on the branch, report to the orchestrator):
- (1) A1 fails for a piece whose thickness has reached 2 mm.
- (2) A2 cannot be made empty with the knobs (report the parts and pictures of the gaps).
- (3) A7 breaks.
- (4) A9: the budget is exceeded with the knobs at their coarsest.

## Out of scope / follow-ups

- Heavy armour plates (draft: after medium and light are done).
- Texture-based scale mail (draft: once the renderer can).
- A mesh LOD for the mail if the Windows box suffers (ISSUES "Plate-second-pass leftovers").
- The glow-lip dotting at 1080p (ISSUES "Plate-second-pass leftovers" (e)), a shading matter.
- Auxiliary arms and the hand-over (step 5).

## Open questions

None (developer approved 2026-10-05).

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (the `ArmorLayout` values, E2's formula, engineering flex ring and budget, planner pauldron shares).
- [x] No new dependency edge violates MAP.md (`render:armor_fit` → render, modelling, `animation:thruster_mount`, `animation:arm_layout`).
- [x] Simulation invariants hold: no sim change.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
