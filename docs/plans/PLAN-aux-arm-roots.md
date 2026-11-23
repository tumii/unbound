# PLAN-aux-arm-roots: auxiliary tube arms rooted on the ridge, gripping the stowed gun's upper edges in a tight U

Status: ready (continuation: a fresh coder continues on branch `worktree-agent-aa3c1757c2895cd95` after 25f7330 and e444ef3; do "Addendum: continuation steps" only)
Pair: normal (fully specified geometry rule taken from a measured probe; three modules, about a dozen existing tests to retarget)
Backlog source: none (the developer's planning-session request of 2026-11-23, quoted under Goal).
Concept sources: none (no guidance CSV row covers the auxiliary arms; no deviation or under-playtest file touches them). Art source: `docs/background/suit.md` table row "Auxiliary arms | Pairs (left and right) along the sides of the spine ridge, folded at rest, larger toward the top. The upper pairs carry weapons on the back, ...".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The developer's request (2026-11-23): "they shall originate from the back ridge, pointing straight to the sides. the roots shall be centrally below the weapons (below meaning hidden when looking from behind, i.e., at the weapons' vertical center, when they are stowed) they shall grap the stowed weapons on their upper edges (in weapon coordinates system, i.e., while they are stowed with their upper side against the stow: this is the vertical center, closest to the model at the extrem left and right points. Thus, by construction, the arms form a minimal u shape (with one longer leg hidden by the weapon and a short leg grasping the weapon. This should minimize any clipping with the weapon during all animations from the aux arms."
On motion: "The U is only the natural form of the tube in this position, shall move naturally from it (... opening the right U so the gun swings around and rotates, while the long leg extends a bit ...)". On rest: "'fold' into a single straight (grasper point outwards, this way they are fast at the handover points and minimized so that they are not in the way, and not visually distracting. todays rest poses are not good."

Today every stowed gun's tubes run through the gun: by 2 to 40 mm on every suit and slot (probe `aux-arm-roots-3`, run A). This plan changes three things: where the tubes are rooted, where they grip, and the shape rule of the tube curve. After it, the stowed U clears its gun by at least 4 mm on all 42 suit/slot/gun cases. The arms then read as the suit art describes them: pairs on the ridge, folded at rest.

## Addendum (after the first implementation)

The first implementation (commits 25f7330 and e444ef3 on `worktree-agent-aa3c1757c2895cd95`) did every step of the plan. 805 of 807 tests passed; three promises failed:
1. `thruster_root_test` on the heavy suit only: ridge trunks follow the lowered heavy small row (1280 → 1266).
2. Criterion 9: attached tube ends moved up to 37.5 mm per ms.
3. Criterion 8 on the medium and heavy incoming paths: `blendedDirection` lerps exactly opposite tangents (free rest `+x` against attached `box.forward = -x`), so the tube flips 180° mid-move.

The developer decided the three fixes below. All rest on probe `generated/probe/aux-arm-roots-7/` (BASE e444ef3; cumulative `probe.patch` over rounds 5–7). Every sanity line passed, the prober made no fixes, and 76 of 76 tests passed in `//unbound/modelling/...`, `//src/unbound/animation/...`, `pack_ridge_test`, `entity_effects_test`, `thruster_root_test`, `app:hand_carry_test` and `app:motion_relations_test`.

### A1. Heavy small row back to 1280; small-slot rows are a floor

- The heavy row's small `right_tube` becomes `base (60, −176, 1280)`, `rest_end (272, −176, 1280)`.
  - `forward −176` is the drawn-back rule of "Rows" evaluated at 1280; `right 60` is unchanged by its rule.
  - The light and medium rows are unchanged.
- `tubeArmFor` on the **small** slot sets `base.up = rest_end.up = max(tubeStowKey(...)->anchor.up, row base.up)`; on the **medium** slot, `anchor.up` as before.
  - On the light and medium small rows the row's up is the lowest gun centre, so nothing changes there.
  - A medium stow hangs from the top, so its row up is the *highest* centre. That is why the floor must not apply there; round 6 measured −5 to −18 mm own-stow clips when it did.
- `render/thruster_root.cpp` stays untouched. The ridge trunks follow the row, so on the heavy suit they return to exactly today's position, and `thruster_root_test` passes unchanged (39/39).
- Measured (round 7):
  - Only heavy small gun 26 (`grenade_launcher_s`) is lifted, from centre 1266 to root 1280. Its root-hidden margin is 18.0 mm (every other gun has root == centre, margin ≥ 32), its stow `bend_rad` 0.9948π and its own-stow clearance 3.8 mm.
  - Other heavy small guns: bend 0.9955π, own stow 4.3.
  - Stowed tube to ridge trunk, least: light +10.06, medium +10.26, heavy +2.05.
- Rejected (round 5): decoupling the trunks at today's heights, keeping the new rows. The trunks clip the lowered stowed tubes (light −0.8, medium −0.2, heavy −11.1) and a ridge-lane test fails.

### A2. Opposite tangents turn about the gun's up axis

- A moving end (the `moving` lambda in `tubeCurves`) keeps its lerped point. Its tangent is `turnedDirection(from.tangent, to.tangent, a, axis)`, where `axis` is `box.up` of whichever end is attached (each `moving` call has one attached end; `TubeEnd` gains `V axis`, set to `box.up` by `on`, zero at rest).
- `turnedDirection` (internal to `tube_switch.cpp`, next to `blendedDirection`) is this function, verbatim from the probe without its env switches:

```cpp
V turnedDirection(V const& a, V const& b, double s, V const& axis) {
    if (magnitude(axis) < 1e-9) return blendedDirection(a, b, s);
    V const u = normalized(axis);
    V const a_perp = a - (u * dot(a, u));
    V const b_perp = b - (u * dot(b, u));
    double const la = magnitude(a_perp);
    double const lb = magnitude(b_perp);
    if (la < 1e-9 || lb < 1e-9) return blendedDirection(a, b, s);
    V const ah = a_perp * (1.0 / la);
    V const bh = b_perp * (1.0 / lb);
    double phi = std::atan2(dot(u, cross(ah, bh)), dot(ah, bh));
    if (std::abs(phi) > std::numbers::pi - 1e-6) phi = std::numbers::pi;
    double const t = std::clamp(s, 0.0, 1.0);
    V const in_plane = rotatedAbout(ah, u, phi * t) * (la + ((lb - la) * t));
    V const along = u * (dot(a, u) + ((dot(b, u) - dot(a, u)) * t));
    V const mixed = in_plane + along;
    return magnitude(mixed) < 1e-9 ? b : normalized(mixed);
}
```

  with `rotatedAbout(v, u, angle) = v cos(angle) + (u × v) sin(angle) + u (u·v)(1 − cos(angle))` (Rodrigues).
- Exactly opposite in-plane tangents turn by `+π` about `axis` (right-handed).
  - Both signs pass every rule. The +1 sign keeps more room to the main thrusters on the only 8 lines that differ (for example heavy 37.0 against 14.2 mm).
- Measured (round 7, all 42 `TubeLayoutTest` lines): `shape_step − end_step` worst 6.4 mm (in), 1.8 (out), none above 20. Under the old lerp there were 12 failures, worst 25.9.

### A3. The end-speed promise covers free and blending ends

- At pitch 0, between consecutive 1 ms samples, a tube end that is **not attached at both samples** moves at most 20 mm. As today, the right tube's end on the outgoing tube leg while it chases the gun's rear is excluded.
- An end attached at both samples is not speed-bounded. It is asserted to lie on `tubeGraspPoint` (the test already does this), so it moves exactly as the gun's grip edge does. The grip sits `h.up − r` off the face centre the keys swing about.
- Measured (round 7): free or blending at most 15.41; attached at most 37.46.

### Issue for the orchestrator (not this plan's promise)

On the switch paths the tubes pass through ridge thruster trunks: least clearance light −36.5, medium −34.1, heavy −41.7 mm (probe 7 `[probe5] path least`, rest trunks). Both trunk placements measured this. Main was not measured. File it as an issue under area animation with these numbers. P-ARM-63 lists it as known.

### Addendum: continuation steps (on the branch, after e444ef3)

1. `unbound/modelling/suit/tube_arms.hpp` (178 rdeps, one commit):
   - the heavy small row;
   - `tubeArmFor`'s small-slot floor and its Doxygen (sketch below);
   - the `k_tube_rows` Doxygen sentence on the row heights (light/medium small and both medium rows: the slimmest gun's stowed centre; heavy small: 1280, above that centre).
   - Retarget `tube_arms_test`'s criterion-2 assertions.
   - Run `pack_ridge_test` and `thruster_root_test`: both must pass with no edit.
2. `src/unbound/animation/tube_switch.cpp`:
   - `TubeEnd::axis`, `turnedDirection`/`rotatedAbout`, and the `moving` lambda;
   - in `tube_switch.hpp` (176 rdeps, same commit), the `tubeCurves` Doxygen sentences on moving ends and on end speed (sketch below).
   - Retarget `TubeSwitchMatrixTest.TubeEndsAreContinuousAndHoldTheGunAtItsAttachPoints` to A3. Keep a `last_attached` per side; bound only steps that are not attached at both samples; keep the existing grip-point assertion. The probe's test diff in `generated/probe/aux-arm-roots-7/probe.patch` shows the shape; drop its `[probe5]` printf.
3. `src/unbound/animation/tube_layout.hpp`: replace the measured figures in `measureTubeClearance`'s Doxygen with round 7's (own stow min 3.8 at heavy small `grenade_launcher_s`, other lines 4.1–4.8; shape-step excess at most 6.4).
4. Gates: `bazel build //...`, `tools/run_tests.sh`, the three scripts.

Do not keep any `UNBOUND_PROBE_*` environment switch, and do not touch `render/thruster_root.cpp`.

## Scope

- In:
  - New tube roots: on the spine ridge's flank (small slots: against the drawn back), leaving straight sideways (`base_tangent (±1000, 0, 0)`), round (`base_flatten 1`), at the stowed gun's vertical centre (per gun; the row's height when the slot holds no gun; on the small slots never below the row's height, Addendum A1).
  - New grip: each tube's end on its gun's end face, flush with the top face (the upper edge at the vertical centre), arriving into the end face.
  - New tube shape: a straight-rooted leg plus a bend of radius `r + k_stow_gap / 2`, whose angle follows from where the root lies around the gun's axis. A full U (180°) in the stow; it opens as the gun swings out.
  - New rest pose: a free tube is a straight stub from its root along its root tangent, its end at `|right| = bodySilhouette(p).chest - r`.
  - Drawing of the two-span tube (striped and telescoping styles).
  - The layout measures: own-gun clearance (stow and paths), a shape-step measure, and the body measure without the `k_backpack` landmark.
- Out (non-goals and follow-ups):
  - The switch-path gun keys (`stow`, `swing`, `hand_over`, `take_over`, `hand_back`, `swing_back`) and their timing: unchanged; no `tools/arm_layout --tubes` re-search.
  - Re-pacing the free tube ends' paths. Two measured leftovers belong to this follow-up:
    - the released right tube's retreat-and-curl at the hand-over;
    - the right tube's reach back to the gun's free rear face on the outgoing tube leg.
  - The spine ridge's shape (render/pack_ridge): unchanged; the small-slot roots sit against the back because the ridge is only 2–3 mm proud there.
  - The medium stows' depth: unchanged; the drawn chest sinks 4 mm (medium) / 10 mm (heavy) into the medium-slot leg and stub (developer: accepted, measured).
  - `frontAttachTarget`'s Doxygen (hand_target.hpp) says "the barrel's top behind the muzzle" while it uses the muzzle face centre: follow-up, not touched here.

## Current state

- Tube rows: `unbound/modelling/suit/tube_arms.hpp` `k_tube_rows` (target `//unbound/modelling:tube_arms`). Per suit and slot, a `TubeSlotRow` holds `right_tube`, a `TubeArmGeometry {base, base_tangent, radius, base_flatten, rest_end}`; the left tube is its mirror (`tubeArm(suit, slot, side)`). Shipped values:
  - every `base_tangent` is `{940, -342, 0}` and every `base_flatten` is `2`;
  - bases light small `(40, -78, 1080)`, medium small `(50, -92, 1200)`, medium medium `(75, -110, 1475)`, heavy small `(60, -115, 1280)`, heavy medium `(95, -146, 1635)`;
  - rest ends "beside the back, below and behind", e.g. light small `(207, -225, 990)`;
  - radii 14 / 16 / 18 mm (light / medium / heavy).
- Stow rule: `tubeStowKey` (same header). The gun lies across the pack, barrel left (`forward (-1000,0,0)`), top face against the pack (`up (0,1000,0)`), its top face `k_stow_gap` (5 mm, `suit_geometry.hpp:176`) behind `backpack_rear`. The anchor is the rear face centre at the gun's vertical centre: `anchor.up` = `stow_floor_up + 5 + h.right` (small) or `medium_top - h.right` (medium).
- Grip today: `tubeAttachPoint(box, type, side)` (`src/unbound/animation/tube_switch.hpp:303`): the rear face centre (`tubeRearAttach`, right) and the muzzle face centre (`tubeMuzzleAttach`, left). `frontAttachTarget` (`hand_target.cpp:236`) also uses `tubeAttachPoint(..., k_left)` for the left palm.
- Curve today: `tubeCurves` (`tube_switch.cpp:561`) builds one cubic per tube, `(root, root + t0 k, end - t1 k, end)` with `k = |end - root| / 3`. The end tangent is `box.forward` (right) / `-box.forward` (left) when attached, and chest-forward at rest. `TubeCurve {control_mm[4], radius_mm, base_flatten, slot, side, attached}`; `tubeCurvePoint` evaluates it.
- Consumers of `TubeCurve`:
  - `tube_layout.cpp` `measureTubeClearance` (end step via `control_mm[3]`; body measured on `suitCoreBody` including `k_backpack`) and `tubeMaxStretch`;
  - `render/entity_effects.cpp`: `tubeDrawSegments` (16 pieces by `tubeCurvePoint`) and `addTubeArms` (the telescoping branch builds one `CubicSpan` from `control_mm`);
  - tests (below).
- `render/thruster_root.cpp:167-169` places the ridge thruster roots at `u_r = T.base.up - T.radius - k_root_tube_drop_mm`, with `T` = the small slot's `right_tube` row.
- Issues touched: 26-10-19-03 (a) "attached left tube runs straight along the barrel top ... not the Goal's U curl", (b) "free tubes hang as short straight diagonal stubs at the pack's lower corners ... flattened round tube"; 26-10-19-02 (b) tube-into-body numbers "the roots start 8 mm inside the core back and inside the undrawn `k_backpack` landmark"; 26-10-19-04 (c) "the released right tube's curling end crosses the rising gun"; 26-10-19-01 (outgoing right tube end speed). None closes fully (see Derived data).
- Blast radius numbers: below.

## Design

### Measured basis (probes)

All on BASE c95d995 / 3f6223d. Every sanity line passed, and the prober reported no fixes that could move a number.
- `generated/probe/aux-arm-roots-1/` (static):
  - backpack_rear −139 / −169 / −213;
  - slimmest tube gun in every slot `grenade_launcher_s` (h.right 50); the root at its centre is hidden behind every slot gun by ≥ 32 mm;
  - at the small-slot heights the spine ridge does not reach the U depth (`ridge_at_f1 -1`);
  - at the medium-slot heights its surface at depth `backpack_rear + r` lies at |right| 50.0 (medium) / 44.0 (heavy);
  - stub line clear of core body and orbs on every slot.
- `generated/probe/aux-arm-roots-3/` run A: today's tubes measured with the comparison test.
- `generated/probe/aux-arm-roots-4/` run B2: this plan's rule, rows and per-gun root height (`probe.patch` there is the reference implementation). Per suit/slot worst over the slot's guns, A → B2, mm:

| suit slot | stowed own gun | own gun, attached on a path | own gun, free on a path | body (no arms, no k_backpack) | main orbs | rest stub body / main | max stretch |
|---|---|---|---|---|---|---|---|
| light small | −29.6 → 4.7 | −29.6 → −23.2 | −29.6 → −33.3 | −17.1 → −1.0 | −23.0 → −41.5 | 11.2 / 86.5 | 2.54 → 4.78 |
| medium small | −26.2 → 4.1 | −26.2 → −24.9 | −26.2 → −34.0 | −18.4 → 9.0 | −30.8 → −17.5 | 20.8 / 56.4 | 2.47 → 3.80 |
| medium medium | −39.5 → 4.1 | −39.5 → −14.0 | −39.5 → −17.3 | −22.8 → −21.6 | 67.3 → 69.2 | 16.0 / 276.3 | 3.14 → 4.26 |
| heavy small | −22.0 → 4.3 | −22.0 → −20.9 | −24.6 → −35.8 | −19.6 → 10.8 | −16.3 → −47.8 | 30.1 / 60.0 | 2.49 → 3.33 |
| heavy medium | −34.7 → 4.6 | −34.7 → −13.5 | −34.7 → −19.1 | −27.0 → −29.1 | 54.3 → 56.0 | 20.1 / 354.1 | 3.02 → 3.39 |

The table is the pre-addendum B2 measure. Where it differs (heavy small row, tangent rule, own stow 3.8), the Addendum's round-7 figures hold.

Further B2 results:
- Stowed tube vs body: ≥ 12.9 on every gun.
- Shape step (Hausdorff distance between the 33-point polylines of consecutive 1 ms samples): never more than 1.5 mm above that sample pair's end step.
- `stow own` 4.1 to 4.8 on every one of the 42 lines.

The developer accepted the two transient small-slot regressions (free-tube release around 55–60 ms of a draw; the right tube against the mains at about 120–128 ms of a stow) as measured, with a follow-up. Fixed root heights (run B1) clip the stowed gun by up to 18 mm and were dropped.

### Modules and files

- `//unbound/modelling:tube_arms` (`unbound/modelling/suit/tube_arms.hpp`): new rows; `tubeGraspOffset`; `tubeArmFor`; Doxygen of `TubeArmGeometry` and `k_tube_rows` (the rule). The measured figures move out of this header to `measureTubeClearance`'s Doxygen, so later re-measures do not touch a header 178 targets include.
- New leaf `//src/unbound/animation:tube_shape` (`src/unbound/animation/tube_shape.hpp`, `.cpp`): `TubeShape`, `tubeShapeBetween`, `tubeShapePoint`. Deps: `//unbound/common:vec3` only. A pure curve rule, so its tests need no suit.
- `//src/unbound/animation:tube_switch`:
  - `TubeCurve` now holds a `TubeShape`;
  - new `tubeBendRadiusMm` and `tubeGraspPoint`;
  - `tubeCurves` uses `tubeArmFor`, the grasp and `tubeShapeBetween`;
  - `tubeCurvePoint` delegates;
  - the `tubeAttachPoint` Doxygen is reworded (its value is unchanged: it stays the keys' driven point and the left palm's reference);
  - new dep `:tube_shape`.
- `//src/unbound/animation:tube_layout`: `TubeClearance` gains `own_stow_mm`, `own_gun_mm`, `shape_step_mm`; `body_mm` skips `k_backpack`; the end is `shape.bend_mm[3]`; the measured figures move here.
- `//src/unbound/render:entity_effects`: `tubeDrawSegments` draws 16 leg pieces plus `k_tube_bend_draw_segments` (8) bend pieces; the telescoping branch samples both spans.
- Dependency direction: unchanged. `tube_shape` is a new animation leaf below `tube_switch`, with no new cross-module edge (`animation → common` exists). The orchestrator adds `tube_shape.hpp` to MAP's Arms line.
- No sim, wire, thread or config change. Presentation only: the kernel hash, snapshot and replay versions do not move (no sim code reads `k_tube_rows`; consumers are animation, render and tools).

### Rows (engineering, from probe 1; `r` the row's radius)

Every row gets `base_tangent {1000, 0, 0}`, `base_flatten 1`, and `rest_end = (bodySilhouette(p).chest - r, base.forward, base.up)`. The row's `base.up` is the stowed centre of `grenade_launcher_s` (the slimmest tube gun): `stow_floor_up + k_stow_gap + 50` (small) or `medium_top - 50` (medium).

| suit slot | base (right, forward, up) | rest_end | rule for right / forward |
|---|---|---|---|
| light small | (40, −114, 1065) | (171, −114, 1065) | small: `right` = smallest multiple of 5 ≥ `spineRidgeHalfWidthMm(suit, up)`; `forward` = `-(torsoHalfForwardAt(p, up) + inflation / 2) - r - k_stow_gap` (5 mm off the drawn back on the mirror plane) |
| medium small | (50, −140, 1186) | (219, −140, 1186) | as light small |
| medium medium | (50, −153, 1505) | (219, −153, 1505) | medium: `forward = backpack_rear + r` (the U's leg depth); `right` = smallest multiple of 5 ≥ the first `x >= 0` where `spineRidgeOutsideMm(suit, x, forward, up) > 0` (the ridge surface at that depth) |
| heavy small | (60, −176, 1280) | (272, −176, 1280) | as light small, but `up` = 1280 (today's), above the slimmest gun's centre 1266 (Addendum A1) |
| heavy medium | (45, −195, 1665) | (272, −195, 1665) | as medium medium |

The rows' radii stay 14 / 16 / 16 / 18 / 18.

### Grip

`tubeGraspOffset(type, side, radius)` is `(0, -h.forward, h.up - radius)` (right) or `(0, h.forward, h.up - radius)` (left), weapon frame about the folded envelope's centre, with `h = weaponFoldedHalfExtents(type)`. The tube's end ball sits on the end face at the vertical centre, its rim flush with the top face: it covers the upper edge. `tubeGraspPoint` places it on a box the way `tubeAttachPoint` does. When attached, the arrival tangent is `box.forward` (right) or `-box.forward` (left), into the end face.

### Shape rule (`tubeShapeBetween`; the rule of probe 4 B2)

Inputs: root `R`, unit root tangent `t0`, end `A`, unit end tangent `t1` (the travel direction at `A`), bend radius `ρ > 0`. Let `rel = R - A` and `p = rel - t1 (rel·t1)`, with `b = |p|`.
- If `b < 1e-9`: `θ = 0`.
- Else:
  - `n = p / b`, `a = -(rel·t1)`, `o = b - ρ`, `M = hypot(a, o)`;
  - `raw = atan2(o, a) + asin(M > ρ ? ρ / M : 1)`;
  - `folded = π (1 - cos raw) / 2`;
  - `s = clamp(b / ρ, 0, 1)`;
  - `θ = folded s² (3 - 2 s)`.

Knee and spans:
- `K = A + n ρ (1 - cos θ) - t1 ρ sin θ`, knee direction `d = t1 cos θ - n sin θ` (with `θ = 0`: `K = A`, `d = t1`);
- `arm = (4/3) tan(θ/4) ρ`, `L = |K - R|`;
- `leg_mm = (R, R + t0 L/3, K - d L/3, K)`;
- `bend_mm = (K, K + d arm, A - t1 arm, A)`;
- `leg_share = L / (L + ρ θ)`, or 1 when `L + ρθ <= 1e-9`;
- `bend_rad = θ`.

Geometry: the bend is a circular-arc approximation of radius `ρ` in the plane of `t1` and the root's side `n`, ending at `A` along `t1`. `raw` is the angle at which the leg from the root's projection is tangent to that circle. The fold keeps the angle in [0, π] without a jump. The smoothstep shrinks the bend to nothing as the root nears the end's line, so the side flip there is continuous.

In the stow, `rel ⟂ t1` and `b = 2ρ` on the medium slots (root at the leg depth, root height = grip height), so `θ = π` exactly and `K = A + 2ρ n`: the long leg lies `r + k_stow_gap` in front of the top face and its back surface is `k_stow_gap` off it. On the small slots `b > 2ρ` (root against the back), so `θ` is just below π: 3.138 / 3.136 / 3.126 rad (light / medium / heavy, ≥ 0.99π). `ρ = tubeBendRadiusMm(r) = r + k_stow_gap / 2` = 16.5 / 18.5 / 20.5 mm.

`tubeShapePoint(shape, t)`:
- `t <= leg_share`: the leg cubic at `t / leg_share` (`leg_mm[3]` when `leg_share == 0`);
- else: the bend cubic at `(t - leg_share) / (1 - leg_share)`.

Bernstein form, as `tubeCurvePoint` today.

### `tubeCurves` ends (otherwise as today)

For each tube, `G = tubeArmFor(suit, slot, side, w)`, where `w` is the slot's tube gun (`k_none` when the slot has none). The root is `P(G.base)` and the root tangent `D(G.base_tangent)`.
- An attached end: `A = tubeGraspPoint(B, w, side, G.radius)`, tangent `B.forward` (right) / `-B.forward` (left).
- A free end at rest: `A = P(G.rest_end)`, tangent `D(G.base_tangent)` (the gripper points outward).
- Moving ends: the same point lerps as today between these. The tangent is `turnedDirection` about the attached end's `box.up` (Addendum A2), not `blendedDirection`.
- The released right tube's retreat curve: as today.

The shape is `tubeShapeBetween(root, root tangent, A, tangent, tubeBendRadiusMm(G.radius))`.

### Drawing

`tubeDrawSegments(curve, flatten)` returns `k_tube_draw_segments + k_tube_bend_draw_segments` (16 + 8) pieces:
- pieces `i < 16` run along the leg cubic from `i/16` to `(i+1)/16`;
- the next 8 run along the bend cubic in eighths;
- zero-length pieces when `θ = 0`: kept, and handled as today's sub-1e-9 rule.

Frames and flattening as today; `base_flatten` is now 1, so the root is round. The telescoping branch passes `{leg span, bend span}` to `sampleTube` when `bend_rad > 0`, and the leg span alone otherwise.

### Numbers and where they live

- `k_tube_rows` rows: table above (tube_arms.hpp).
- `k_tube_bend_draw_segments = 8` (entity_effects.hpp; engineering: 22.5° per piece on a full U).
- The bend radius is a rule (`tubeBendRadiusMm`), not a constant.
- No new tuning constant.

### Public API sketch

`unbound/modelling/suit/tube_arms.hpp`:

```cpp
/// \brief A tube's root on the back and its section, body frame.
/// \detail `base` is the root on the spine ridge's flank at the row's height (the stowed
///   vertical centre of the slot's slimmest tube gun), `base_tangent` the direction it leaves in
///   (straight out to its side), `radius` its round section's radius, `base_flatten` the root
///   section's width : depth ratio (1 on every row: round), and `rest_end` the free tube's end:
///   the root moved along `base_tangent` to `|right| = bodySilhouette(p).chest - radius`, same
///   `forward` and `up` (a straight folded stub, gripper outward).
struct TubeArmGeometry { /* fields unchanged */ };

/// \brief Light, medium and heavy rows (indexed by `suit::SuitType`) ...
/// \detail Every right tube: `base_tangent (1000, 0, 0)`, `base_flatten 1`, `rest_end` as
///   `TubeArmGeometry` says; `base.up` the stowed centre of `grenade_launcher_s` in that slot
///   (`tubeStowKey(...)->anchor.up`); small slots: `base.right` the smallest multiple of 5 at or
///   past `spineRidgeHalfWidthMm` at `base.up`, `base.forward` the drawn back on the mirror plane
///   at `base.up` (`-(torsoHalfForwardAt + inflation / 2)`) less `radius + k_stow_gap`; medium
///   slots: `base.forward = backpack_rear + radius` (the depth of the stowed U's leg) and
///   `base.right` the smallest multiple of 5 at or past the spine ridge's surface at that depth
///   and height. Measured figures: `measureTubeClearance` (animation/tube_layout.hpp).
inline constexpr std::array<TubeSuitRow, 3> k_tube_rows{ /* rows of the table */ };

/// \brief Where a tube of `radius` on `side` grips `type`, weapon frame (right, forward, up)
///   about the folded envelope's centre: on the end face at the vertical centre, the ball's rim
///   flush with the top face: `(0, -h.forward, h.up - radius)` for `k_right` (the rear face),
///   `(0, h.forward, h.up - radius)` for `k_left` (the muzzle face), `h =
///   weaponFoldedHalfExtents(type)`. Pure.
[[nodiscard]] constexpr FrameOffsetMm tubeGraspOffset(weapon::WeaponType type, TubeSide side,
                                                     MilliMeterI32 radius);

/// \brief The tube of `suit`'s `slot` on `side` while the slot's tube gun is `stowed`: `tubeArm`
///   with `base.up` and `rest_end.up` both set to `u`, where `c = tubeStowKey(suit, slot,
///   stowed)->anchor.up` (the gun's stowed vertical centre) and `u = max(c, tubeArm(...).base.up)`
///   on `k_small`, `u = c` on `k_medium` -- the small row's height is a floor, so the root hides
///   behind the gun and never drops below the row; `tubeArm` unchanged for `stowed == k_none`;
///   nullopt exactly when `tubeArm` is. Every other field equals `tubeArm`'s. So
///   `tubeArmFor(s, k, side, k_grenade_launcher_s) == tubeArm(s, k, side)` on every row.
/// \pre `suit` valid.
[[nodiscard]] constexpr std::optional<TubeArmGeometry> tubeArmFor(suit::SuitType suit,
                                                                 StowSlot slot, TubeSide side,
                                                                 weapon::WeaponType stowed);
```

`src/unbound/animation/tube_shape.hpp` (new leaf):

```cpp
/// \brief A tube's centre line as two cubic Bezier spans (mm): `leg_mm` from the root to the
///   knee, `bend_mm` from the knee to the end; `bend_mm[0] == leg_mm[3]`. `leg_share` is the
///   parameter share of the leg in `tubeShapePoint` (in (0, 1]; 1 when there is no bend),
///   `bend_rad` the bend's angle in [0, pi].
struct TubeShape {
    std::array<Vec3<double>, 4> leg_mm;
    std::array<Vec3<double>, 4> bend_mm;
    double leg_share;
    double bend_rad;
};

/// \brief The tube from `root` (leaving along `root_tangent`) to `end` (arriving along
///   `end_tangent`) with a bend of radius `bend_radius_mm` at its end, turned toward the root.
/// \pre `root_tangent`, `end_tangent` unit (within 1e-9); `bend_radius_mm > 0`; every input finite.
/// \detail The rule of the plan's "Shape rule", stated in full here. Classes:
///   - straight: `end = root + l root_tangent` (`l > 0`), `end_tangent == root_tangent`:
///     `bend_rad 0`, `leg_share 1`, every bend point on `end`, the leg on the segment;
///   - U: `end_tangent == -root_tangent`, `root - end = -l end_tangent + 2 rho n` (`n` unit,
///     orthogonal to `end_tangent`, `l > 2 rho`): `bend_rad == pi` (within 1e-9), knee
///     `end + 2 rho n`, the leg on the straight line from `root` to the knee;
///   - root further to the side (`b > 2 rho`, `a < 0`): `0 < bend_rad < pi`;
///   - root on the end's line (`b < 1e-9`): `bend_rad 0`, the leg arrives along `end_tangent`.
///   Always: `leg_mm[0] == root`, `bend_mm[3] == end`; `leg_mm[1] - leg_mm[0]` along
///   `root_tangent` (non-negative multiple); the last non-degenerate control leg arrives along
///   `end_tangent`; `|knee - end| == 2 rho sin(bend_rad / 2)`; `bend_rad` and every control point
///   continuous in `root`, `end` and the tangents (the fold and the smoothstep), so a smooth input
///   path gives a smooth shape. Pure, deterministic.
[[nodiscard]] TubeShape tubeShapeBetween(Vec3<double> const& root, Vec3<double> const& root_tangent,
                                         Vec3<double> const& end, Vec3<double> const& end_tangent,
                                         double bend_radius_mm);

/// \brief The point of `shape` at `t` in [0, 1]: the leg at `t / leg_share` for `t <=
///   leg_share`, else the bend at `(t - leg_share) / (1 - leg_share)` (Bernstein form). `t = 0`
///   the root, `t = 1` the end. Pure.
[[nodiscard]] Vec3<double> tubeShapePoint(TubeShape const& shape, double t);
```

`src/unbound/animation/tube_switch.hpp`:

```cpp
/// \brief One drawn tube: its two-span shape (world mm), its radius and root flattening, its slot
///   and side, and whether its end holds a gun.
struct TubeCurve {
    TubeShape shape;
    double radius_mm;
    double base_flatten;
    StowSlot slot;
    TubeSide side;
    bool attached;
};

/// \brief The bend radius of a tube of `radius`: `radius + k_stow_gap / 2` (mm), so a full U's two
///   legs lie `k_stow_gap` apart. Pure.
[[nodiscard]] constexpr double tubeBendRadiusMm(MilliMeterI32 radius);

/// \brief The point of `box` (a box of `type`) a tube of `radius` on `side` grips:
///   `tubeGraspOffset(type, side, radius)` in the box's frame about its centre (`center + right *
///   o.right + up * o.up + forward * o.forward`), folded extents as `tubeAttachPoint`. Pure.
[[nodiscard]] Vec3<Length> tubeGraspPoint(WeaponBoxPose const& box, weapon::WeaponType type,
                                          TubeSide side, MilliMeterI32 radius);

/// \brief The face-centre attach of `box`: `k_right` the rear face centre (`tubeRearAttach`, the
///   point the switch keys drive), `k_left` the muzzle face centre (`tubeMuzzleAttach`, the left
///   hand's reference); the tubes grip `tubeGraspPoint`. Value unchanged. Pure.
[[nodiscard]] Vec3<Length> tubeAttachPoint(WeaponBoxPose const& box, weapon::WeaponType type,
                                           TubeSide side);

/// \brief The tubes of `state` at `now` ... (order and count unchanged)
/// \detail With `T`, `C`, `P(o)`, `D(d)` as today and `G = tubeArmFor(suit, slot, side, w)` (`w`
///   the slot's tube gun, `k_none` without one): root `P(G.base)`, root tangent
///   `D(G.base_tangent)`; an attached end `tubeGraspPoint(B, w, side, G.radius)` arriving along
///   `B.forward` (right) or `-B.forward` (left); a free end at rest `P(G.rest_end)` along
///   `D(G.base_tangent)`; holder phases, moving ends' lerped points and the released right
///   tube's retreat as today; a moving end's tangent turns from the one end's tangent to the
///   other's about the attached end's `box.up`: the angle between their components orthogonal
///   to that axis is covered linearly in the share (exactly opposite components turn by +pi,
///   right-handed about the axis), the orthogonal length and the axial component are lerped, and
///   the result is normalised (a linear blend when either orthogonal component vanishes); `shape = tubeShapeBetween(root, root tangent,
///   end, end tangent, tubeBendRadiusMm(G.radius))`. Consequences, asserted: stowed (both
///   attached) the medium slots' `bend_rad == pi` (1e-6) and the small slots' `bend_rad` in
///   [0.99 pi, pi]; at rest `bend_rad == 0` and the leg lies on the root's tangent line; at pitch
///   0, an end not attached at both of two consecutive 1 ms samples moves at most 20 mm between
///   them (except the right tube's end on the outgoing tube leg while it chases the gun's rear);
///   an attached end lies on `tubeGraspPoint` and moves with the gun, unbounded. Pure.
[[nodiscard]] std::vector<TubeCurve> tubeCurves(/* unchanged */);

/// \brief `tubeShapePoint(curve.shape, t)`. Pure.
[[nodiscard]] Vec3<double> tubeCurvePoint(TubeCurve const& curve, double t);
```

`src/unbound/animation/tube_layout.hpp`, in `TubeClearance`:

```cpp
/// \detail ... `body_mm`: the core body without the human arm parts and without `k_backpack`
///   (an undrawn landmark on the ridge suits, inside MERC's drawn panel). `own_stow_mm`: the
///   stowed state (current slot melee, no switch): the least clearance of the measured gun's two
///   tubes to that gun's folded stow box. `own_gun_mm[i]`: the same over the path's 1 ms samples
///   against the gun's current box (`tubeSwitchPoses` while on its path, its stow box while
///   stowed, none while drawn), attached or free. Both sample `tubeCurvePoint` at 33 even
///   parameters and skip samples within `k_tube_root_skip` radii of the root and within 2 radii
///   of the end (the grip). `shape_step_mm[i]`: the largest symmetric Hausdorff distance between
///   a tube's 33-point polylines at consecutive samples. Measured figures on the shipped rows: the
///   probe table of the plan, updated from the test log.
struct TubeClearance {
    std::array<double, 2> body_mm;
    std::array<double, 2> main_mm;
    std::array<double, 2> gun_mm;
    std::array<double, 2> end_step_mm;
    double own_stow_mm;
    std::array<double, 2> own_gun_mm;
    std::array<double, 2> shape_step_mm;
};
```

`src/unbound/render/entity_effects.hpp`: `k_tube_bend_draw_segments = 8`; `tubeDrawSegments` Doxygen as under Drawing; the `addTubeArms` telescoping clause as under Drawing.

### Blast radius

Of 1564 targets:

| Header | Target | rdeps |
|---|---|---|
| `tube_arms.hpp` | `//unbound/modelling:tube_arms` | 178 |
| `tube_switch.hpp` | `//src/unbound/animation:tube_switch` | 176 |
| `tube_layout.hpp` | `//src/unbound/animation:tube_layout` | 13 |
| `entity_effects.hpp` | `//src/unbound/render:entity_effects` | 23 |
| `tube_shape.hpp` | new | dependents only through `tube_switch` |

- `tube_arms.hpp` and `tube_switch.hpp` are each edited in exactly one sequencing step (1 and 2).
- Re-measured figures live in `tube_layout.hpp` (13).

Size:
- 9 source files (tube_arms.hpp, tube_shape.hpp/.cpp, tube_switch.hpp/.cpp, tube_layout.hpp/.cpp, entity_effects.hpp/.cpp) plus two BUILD files;
- 3 modules (modelling, animation, render);
- existing tests to retarget: `tube_arms_test`, `tube_switch_test`, `tube_hold_test`, `interrupted_switch_test`, `pack_ridge_test`, `entity_effects_test`, `app/hand_carry_test`, `app/motion_relations_test`, `tools/scene_viewer/tube_switch_scene_test`;
- about 120 coder turns.

### Derived data

- `k_tube_rows`: replaced (this plan). Gun keys and stow keys: unchanged. Kernel hash, snapshot version, replay version, `.fpsmap`, hold tables, arm-layout yields: unchanged (presentation only; no sim reader).
- Thruster trunk roots on the ridge (`render/thruster_root.cpp:167`) follow the small row's `base.up - radius - k_root_tube_drop_mm`. They move down 15 / 14 / 0 mm (1080→1065, 1200→1186, heavy stays 1280 per Addendum A1), intended: they stay just below the small tube. `thruster_root_test` relations bind: run them; no value there is re-pinned.
- Measured figures in the `k_tube_rows` Doxygen (tube stretch "at most 3.14", tubes' clearance): move to `measureTubeClearance`. Stretch is now up to 4.78 (light small).
- Issues (orchestrator):
  - 26-10-19-03 (a) and (b) are done (the U, the straight stubs by the developer's decision) and (f) gets re-checked against the round root;
  - 26-10-19-02 (b) is rewritten with the new body and own-gun figures;
  - 26-10-19-04 (c) and 26-10-19-01 stay, plus a new item for the right tube against the main orbs on the small slots' outgoing tube leg (light −41.5, heavy −47.8; today −23.0 / −16.3).
- `docs/status/animation.md` gains a tube sentence (orchestrator); MAP gains `tube_shape`.

## Acceptance criteria

1. `k_tube_rows` holds exactly the table's five rows: `base`, `rest_end`, `base_tangent {1000, 0, 0}`, `base_flatten 1`, radii unchanged (tube_arms.hpp).
2. `tubeArmFor(s, k, side, w).base.up` equals `max(tubeStowKey(s, k, w)->anchor.up, tubeArm(s, k, side)->base.up)` on `k_small` and `tubeStowKey(s, k, w)->anchor.up` on `k_medium`, for every suit and every gun of `tubeSlotGuns(s, k)`. It equals `tubeArm` for `k_grenade_launcher_s` and `k_none` (test). Root differs from centre only on heavy small `k_grenade_launcher_s` (1266 → 1280).
3. Every root stays hidden behind its gun: for every suit/slot/gun, the root's ball `[up - r, up + r]` lies inside the gun's stowed vertical extent (margin ≥ 0 asserted; measured ≥ 32 mm everywhere except heavy small `k_grenade_launcher_s`, 18.0 mm, Addendum A1; test).
4. Small-slot roots: `base.right` is the smallest multiple of 5 at or past `spineRidgeHalfWidthMm(suit, base.up)`, and `base.forward` equals the drawn back on the mirror plane at `base.up` less `r + k_stow_gap`. Medium-slot roots: `base.forward == backpack_rear + r`, and `base.right` is the smallest multiple of 5 at or past the ridge surface at that depth (pack_ridge_test, replacing `EveryTubeRootStandsOnTheBackAgainstTheRidgesFlankOnBothSides`).
5. `tubeShapeBetween` meets its Doxygen classes (tube_shape test).
6. Stowed (`tubeCurves`, current slot melee): every tube is attached, its end on `tubeGraspPoint`, arriving into the end face. `bend_rad == π` (1e-6) on the medium slots and ∈ [0.99π, π] on the small slots, for every gun of every suit (tube_switch_test).
7. Drawn: the slot's tubes are free with `bend_rad == 0`, end on `tubeArmFor(...).rest_end`, leg collinear with the root's tangent (tube_switch_test).
8. `measureTubeClearance` on every suit/slot/gun gives:
   - `own_stow_mm >= 0` (measured min 3.8, heavy small `grenade_launcher_s`; other lines 4.1–4.8);
   - `shape_step_mm[i] <= end_step_mm[i] + 20` (measured excess ≤ 6.4 with Addendum A2's tangent rule);
   - the drawn slot's stub against body and main orbs ≥ 0;
   - the stowed tubes against body ≥ 0 (measured ≥ 12.9).
   All asserted and logged; the other fields logged (tube_switch_test `TubeLayoutTest`).
9. Tube-end speed (Addendum A3), asserted in `TubeEndsAreContinuous...`:
   - at pitch 0 an end not attached at both of two consecutive 1 ms samples moves ≤ 20 mm (measured max 15.41), the outgoing right tube's rear chase excluded as before;
   - an end attached at both samples lies on `tubeGraspPoint` (measured speed up to 37.46, not bounded).
10a. Ridge thruster roots: `render/thruster_root.cpp` unchanged and `thruster_root_test` passes unedited (heavy trunks at today's height, light and medium 15 / 14 mm lower).
10. Drawing: `tubeDrawSegments` returns 24 pieces whose chain runs from `tubeCurvePoint(c, 0)` to `tubeCurvePoint(c, 1)` and whose piece ends lie on the curve (entity_effects_test). The telescoping draw samples both spans.
11. `tubeAttachPoint` values unchanged (existing `TubeAttachPointTest` passes untouched); `frontAttachTarget` unchanged.
12. `bazel build //...`, `tools/run_tests.sh`, `unused_deps.py --check`, `dependency-graph.sh --check`, `check_docs_refs.py --check` green.

## Test contract

- `tubeGraspOffset(type, side, radius)`:
  - classes: each side; a type with `h.up > radius` and one with `h.up <= radius` (the formula still holds);
  - relation: left is right with `forward` negated; `up` falls 1:1 with `radius`.
  - Do not pin weapon extents.
- `tubeArmFor`:
  - classes:
    - `k_none`;
    - the slimmest gun (equals `tubeArm`);
    - a taller gun on a medium slot (base and rest end at its centre, every other field equal);
    - a gun on a small slot whose centre is above the row (at its centre) and one whose centre is below it (at the row's up: heavy small `k_grenade_launcher_s`);
    - the light's medium slot (nullopt);
    - left mirrors right.
  - Relation, not literals: on `k_small`, `base.up >= tubeArm(...)->base.up` and `base.up >= anchor.up` with equality to one of them.
- `tubeShapeBetween`:
  - classes per its `\detail`: straight; exact U; root further out to the side; root on the end's line, inward and outward; root within `ρ` of the end's line (bend shrunk: `bend_rad` below the unshrunk value).
  - Invariants: endpoints, root tangent, arrival tangent, `|knee - end| = 2ρ sin(θ/2)`, `leg_share` in (0, 1].
  - Continuity: move `end` along a smooth path in 1 mm steps through a side flip (root crossing the end's line); consecutive shapes' 33-point Hausdorff distance stays at most a small multiple of the step.
  - Preconditions violated (non-unit tangent, `ρ <= 0`): undefined; do not test.
- `tubeShapePoint`: `t = 0` gives the root; `t = 1` the end; `t = leg_share` the knee; with `leg_share == 1`, every `t` is on the leg.
- `tubeBendRadiusMm`: `r + k_stow_gap / 2` relation (two radii).
- `tubeGraspPoint`: equals the offset in the box frame; moves with the box under translation and rotation.
- `tubeCurves`: criteria 6, 7, 9; plus `bend_mm[3]` is the end and `leg_mm[0]` the root for every tube in every state.
- `TubeClearance` new fields: criterion 8, plus `body_mm` no longer counts `k_backpack` (a point inside only `k_backpack` does not lower it; test through the stowed state's leg if practical, else document-only).
- Smoke: `tools/scene_viewer/tube_switch_scene_test` and `TubeSwitchMatrixTest` run every suit's switch with the new tubes, ends continuous.
- Must not be tested: the row constants' literal values (assert the rules of criterion 4 instead), measured clearance numbers beyond the promises of criterion 8, `k_tube_bend_draw_segments`'s value, the 4.78 stretch.

## Playtest steps

The orchestrator assigns P-ARM-62 and P-ARM-63 (next free in PLAYTEST.md).

- P-ARM-62 Stowed and resting tubes.
  - Settings: `./play`, local match, `suit_model mesh`, once per team (MERC 0, CORE 1, DEEP 2) and suit (light, medium, heavy), a loadout with a small and a medium gun; third person, F5 freelook around the back, the side and from above.
  - Correct: each stowed gun is held at both ends by a tube that leaves the ridge's side behind the gun, runs straight out, hooks round the gun's end and grips its upper edge in a tight U. From behind only the two hooks show. With the gun drawn, its two tubes lie as short straight stubs out along the back at the gun's height, grippers outward, inside the torso's outline.
  - Wrong: a tube through a stowed gun; a root visible above or below a gun; a stub sticking past the torso or through a thruster; a flat (2:1) root.
  - Over-corrected: hooks so large they read as handles, or stubs so short they vanish.
  - Known: on the medium suit's and heavy's medium slot the leg lies pressed about 4 / 10 mm into the drawn back (accepted); on the light and medium suits the ridge thruster trunks start about 15 mm lower than before (heavy unchanged).
- P-ARM-63 Tubes through a switch.
  - Settings: run `tools/scene_viewer/scenes/tubes_a_switch.sh` (shots at 250–950 ms, 10 ms multiples), then `./play` with each suit's fullest hand-held loadout, switching 1, 2, 1 in a replay at 25 %.
  - Correct: drawing, the right U opens as the gun swings back about its right end, and the long leg stretches to the hand-over by the right hip. Stowing, the left tube's U closes as the gun swings back onto the pack. No frame where a whole tube jumps.
  - Wrong: a tube passing through its own gun while holding it; a tube flipping sides in one frame.
  - Over-corrected: the U staying closed and the gun dragging a rigid hook.
  - Known: tubes pass through the ridge thruster trunks during a switch by up to about 40 mm (Addendum, issue for the orchestrator); the released right tube crosses the rising gun just after the hand-over (26-10-19-04 (c)); on the small slots the right tube passes the main thrusters while reaching for the gun at the end of a stow; the outgoing right tube's end chases the gun (26-10-19-01).

## Sequencing

1. Rows and modelling helpers (one commit; the only edit of `tube_arms.hpp`, 178 rdeps):
   - the new rows and the `TubeArmGeometry` and `k_tube_rows` Doxygen;
   - `tubeGraspOffset`, `tubeArmFor`;
   - remove the measured figures from that Doxygen (step 3 re-adds them in tube_layout.hpp).
   Today's single-cubic `tubeCurves` keeps working on the new rows, so the tree builds. Retarget `tube_arms_test` and `pack_ridge_test`'s root test to the new rules. Run `thruster_root_test`.
2. Shape and curve (one commit; the only edit of `tube_switch.hpp`, 176 rdeps):
   - add `tube_shape.hpp/.cpp` and its BUILD target;
   - `TubeCurve`, `tubeBendRadiusMm`, `tubeGraspPoint`, the `tubeAttachPoint` and `tubeCurves` Doxygen, `tube_switch.cpp` (ends, `tubeArmFor`, `tubeShapeBetween`), `tube_switch` BUILD dep;
   - in the same commit, the minimal consumer edits so everything compiles: `tube_layout.cpp` reads `shape.leg_mm[0]` and `shape.bend_mm[3]`; `entity_effects.cpp` draws via the 16+8 pieces and two spans; `k_tube_bend_draw_segments`; retarget the listed tests.
3. Layout measures (tube_layout.hpp/.cpp, 13 rdeps):
   - `own_stow_mm`, `own_gun_mm`, `shape_step_mm`;
   - `body_mm` without `k_backpack`;
   - the Doxygen with the measured figures from `TubeLayoutTest`'s log;
   - extend `TubeLayoutTest`'s asserts and logs for criterion 8.
4. Gates: `bazel build //...`, `tools/run_tests.sh`, the three scripts.

Steps 1–3 are sequential. The plan shares no file with PLAN-classic-ta-shape-fit, PLAN-structure-tilt or PLAN-view-through-geometry, so it can run beside them. It must not run beside a plan that edits `tube_switch.*`, `tube_arms.hpp` or `entity_effects.*`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (probe 1 rows, probe 4 B2 measures, `k_stow_gap`), and every criterion was recomputed from them (θ on small slots from probe 2's raw angles through the fold; medium θ = π from `b = 2ρ`).
- [x] Every "Current state" claim is cited from code read for this plan (tube_arms.hpp, tube_switch.hpp/.cpp, tube_layout.cpp, entity_effects.hpp/.cpp, thruster_root.cpp, hand_target.cpp, pack_ridge.hpp).
- [x] Geometric premises carry probe results (`generated/probe/aux-arm-roots-1`, `-3`, `-4`; sanity lines passed); derived data is listed.
- [x] Playtest IDs free (P-ARM-61 is the last); issue IDs exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge across modules; no include cycle (`tube_shape` depends on `common:vec3` only).
- [x] Blast radius filled in; each shared header is edited in one step of its own; the plan fits the size limit.
- [x] Simulation invariants untouched (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
