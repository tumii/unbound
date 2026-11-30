# PLAN-backside-handover: hand-over paths clear of the new back (umbrella)

Status: draft (umbrella; sub-plans below; 9a, 9b1, 9b2, 9b3 and 9c done; 9e: `PLAN-handover-pivot` and `PLAN-handover-left-grip` done, `PLAN-handover-large-hang` ready; 9d2 waits)
Pair: per sub-plan
Backlog source: docs/backlog/final-backside-redesign.md (series step 9 of 9): "handover animations should not be blocked or clip, the place between hip and arm should suffice for all weapons, the arm can be animated outwards (lift right arm for handover taking the gun etc.)"
Concept sources: `guidance/unbound - armors - public summary.csv` row "arm array,(...) when weapon is inactive they hold it on the armors back, reload with help of the smaller arms, when active the gun is held such that the human arms can aim it (...)".

## Series state

Steps 1–8 of the backlog draft have landed (last: `PLAN-backside-heavy-bends`, 4e36cf5). The closing follow-ups are `PLAN-backside-finish` (render art residuals) and `PLAN-backside-slide-rows` (own-cluster blocked mains, slide-table rename).

## Decided with the developer

- Every tube gun's switch path (stow, swing, hand-over beside the right hip, take-over, hand-back, swing-back) clears the body, the main and waist orbs, the ridge thruster trunks, the spine ridge and the other stowed guns; the right arm may lift outward while it takes or hands back a gun.
- Gun against gun on switch paths (ISSUE 26-11-17-12, two guns stowing at once, outgoing through incoming, stow path through the large gun being drawn) belongs to this step (developer, 2026-11-26).
- ISSUE 26-10-19-02 (tube clearance residuals) stays with this step; the developer removes it from `docs/backlog/clear-arm-ready-paths.md`.
- Also touched here: ISSUE 26-11-24-11 (DEEP tube roots stand off the ridge; it sits on `k_tube_rows`), 26-11-23-08 (tubes through ridge trunks), 26-11-23-09 (tube tangent turn off pitch 0), nit 26-11-17-04 (heavy large gun swings up during a tube switch), nit 26-11-16-18 (hand-over leftovers).

## Current state (probes handover-1 and handover-2, BASE fe5095d, `generated/probe/handover-{1,2}/`)

The production report (`bazel run //tools/arm_layout:search -- --tubes --report`) still gives the `k_tube_rows` Doxygen figures to 0.1 mm (S1). The probe harness reproduces them exactly on the report's 2 ms grid (handover-2 S2'), so the finer figures below are the same measure, sampled finer. ISSUE 26-10-19-02 (a) is stale against the header (heavy medium body -1.3 / waist -22.3 there, -2.6 / -26.4 in the header and the report).

Least clearance (mm; gun box folded, grown by 5 mm; negative = overlap). Guns: 11 `chaingun_s`, 12 `chaingun_m`, 15 `disc_launcher_m`, 17 `shuriken_launcher_s`, 20 `impaler_s`, 21 `impaler_m`, 26 `grenade_launcher_s`, 27 `grenade_launcher_m`.

| measure | light S | medium S | medium M | heavy S | heavy M |
|---|---|---|---|---|---|
| gun vs main orbs, report (2 ms) | 29.0 | 0.0 | 149.1 | -42.7 | 76.1 |
| gun vs main orbs, 0.25 ms | 1.11 | -23.63 | 142.56 | -60.51 | 74.21 |
| gun vs waist orbs, 1 ms | – | – | – | -1.41 | -26.43 |
| gun vs ridge trunks (rest), 1 ms | 6.28 | -0.16 | 157.75 | -46.34 | -11.43 |
| gun vs drawn spine ridge, off the stow (>50 mm from it) | 17.42 | 18.87 | 26.51 | 24.95 | 9.06 |
| gun vs right upper arm, incoming | -14.38 | -33.70 | -64.83 | 15.41 | -79.77 |
| gun vs right forearm (elbow half), incoming | -16.73 | -19.96 | -50.65 | 13.57 | -62.88 |
| gun vs other stowed tube gun (raw) | – | – | -11.66 | – | 58.40 |
| small↔medium swap, gun vs gun (raw, fresh switch) | – | – | 381.74 | – | 461.53 |
| tubes vs ridge trunks, stowed | 52.50 | 52.99 | 52.99 | 45.39 | 45.39 |
| tubes vs ridge trunks, switch path | -35.73 | -30.49 | 52.99 | -40.11 | -2.72 |

Where:
- Main-orb minima lie in the first and last 2 ms of the path (light small 1.11 at ms 149.5 out; medium small -23.63 at ms 149.75 out; heavy small -60.51 at ms 149 out). A gun leaving its stow moves its centre about 50 mm per ms there, so the report's 2 ms grid steps over the dip (light small: 31.0 at 0 ms, 4.1 at 0.75 ms, 29.0 at 2 ms).
- The arm overlaps happen on the incoming leg toward the hand-over at 26–39 ms (`impaler_s` and `impaler_m`, `grenade_launcher_m`). The heavy small slot already clears; every other slot needs the outward lift.
- The drawn spine ridge is cleared everywhere off the stow; at the stow the guns lie on it (-0.25 to 2.51, accepted by the ridge plan).
- A fresh small↔medium swap clears by 38 cm or more. ISSUE 26-11-17-12's crossings come from interrupted or overlapping switches and the large gun, which the probe did not measure.

## Architecture constraint

The ridge trunks live in `render/thruster_root` (on `render:pack_ridge`). `scripts/dependency_rules.txt` allows `animation -> modelling` and `tools/arm_layout -> animation|game|kinematics|modelling|state` only. So neither the tube key search nor `tube_layout` can see a trunk today.

## Sub-plans (proposed, in order)

- **9a `backside-handover-measure`**: honest measurement, no behaviour change. The tube measure samples the stow ends finely, and reports the other stowed guns and the right arm. A public accessor for the ridge trunks' rest samples, with a render-side test that reports gun and tube against trunk. The `k_tube_rows` figures and ISSUE 26-10-19-02 are refreshed.
- **9b `backside-handover-paths`**: re-keyed switch paths (search with the trunks, the other stowed guns and the fine stow ends as obstacles), the right arm's outward lift on the hand-over legs, and the DEEP tube roots (26-11-24-11). Then the clearances are promised, or accepted residuals asserted. Nit 26-11-16-18 rides along.
- **9c `backside-handover-tubes`** is ready (low; probe trunks-1, BASE d6e568e): `docs/plans/PLAN-backside-handover-tubes.md`. Every trunk and main-orb crossing came from the outgoing right tube chasing the gun's free rear face. Its end now moves to the stow grip instead, so no tube-shape routing is needed. It closes 26-11-23-08, 26-11-23-09 and 26-10-19-01. Tubes vs trunks, out: -36.7 / -31.4 / 54.5 / -36.7 / 6.1 → 55.1 / 54.6 / 53.2 / 41.0 / 48.7. Main orbs, out: all → at least 56.4. Turn per ms: at most 4.6 deg (bound 6).
- **9d `backside-handover-overlap`**: gun against gun on interrupted and overlapping switches and against the large gun (26-11-17-12 (a)–(e), 26-11-17-04). It starts with a measurement of those scenarios.
  - Planner, 2026-11-26 (developer agreed): ISSUE 26-11-17-04 is not a defect. Its scene runs `switch:4@500`, which draws the mortar, so the swing is the mortar's own draw (P-ARM-06). The issue is closed in the cleanup plan. 9d is split into 9d1 (large-gun lift) and 9d2 (overlap).
  - **9d1 large-gun lift: measured and dropped.** Probes large-lift-1 and large-lift-2 (BASE b32e20b, `generated/probe/large-lift-{1,2}/`) posed the hanging large gun on 15 lifts in the body's mid-plane and 45 lifts that also swing out to the left. Results:
    - The stowing gun's rear end sweeps an arc behind the left end of the stows, on the way in at 129–149 ms and on the way out at 0.5–9 ms of every switch.
    - The mid-plane lifts leave -2.3 mm at best (a 441 mm rise).
    - Lifts that clear the arc (`SW2 WORST` >= 0) do all of these: they raise the gun's top 73–215 mm above the helmet's top (2140 mm); all but two reach 3.6–84 mm into the left shoulder thruster orb, and those two (segment 1 swung up and out 45 to 60° from vertical, segment 2 at 45° up and out) still reach 12 mm into it; and all but those two must reach full lift within 1–2 ms, because the arc is already hit 0.5 ms into the switch.
    - Decision (planner, by the probe's fixed rule; the developer was away): no lift. The heavy deviation (-72.6 / -90.4) stays recorded in `measureTubePaths`.
    - Left for the developer, as an alternative: a different final approach into the stow (new path keys) that avoids the arc. Out of this series.
  - 9d2 (ISSUE 26-11-17-12 (a)–(e)) is not planned yet. It changes path geometry, which needs the developer's direction now that the lift is off the table. The cleanup plan records the issue as open.
- **9e: the tube legs are redone (developer, 2026-11-27).** Today's turn about the gun's held end makes the far end flick behind the back at up to 784 mm per ms; that flick is the snap the developer saw and the arc the large gun could not leave. The developer's replacement: the gun pivots about the middle of the holding tube's U. Probes pivot-1..4 (BASE 8e7a322, `generated/probe/pivot-{1..4}/`) shaped it:
  - the gun pulls straight back behind the main thruster cluster: 90 mm on the light and medium, 195 mm on the heavy, the medium slot at least 151 mm;
  - it turns once about the body's forward axis;
  - it arcs round the hip, on 65 ms tube legs.
  Every clearance holds. The pivot peaks at 31.5 mm per ms (bound 35), the far end at 75. Three plans:
  - `PLAN-handover-pivot` (ready, high): the tube legs, keys and tool;
  - `PLAN-handover-left-grip` (ready, low): the left hand's fingers point to the gun's rear (lowering the left hand-over was measured and rejected);
  - `PLAN-handover-large-hang` (ready, normal; probes large-hang-1 and -2):
    - Both heavy weapon arms idle with both segments straight back (row `arm_hang` 90/90).
    - Every heavy tube path clears the large gun (least 8.0 mm) and the arm-slot gun (least 8.0; impaler S/EX S -15.0 recorded), and the heavy's hang rule is empty.
    - The light's and medium's arm-slot guns still clash with their tube paths (down to -88.4; an issue is to be filed).

## Decided (developer, 2026-11-26)

- Tools may depend on anything, as long as nothing depends on a tool: the tube report and search read the trunks through a render leaf (`render/thruster_trunk`, 9a).
- Clearances stay measured: 9b searches for the best result and records the unavoidable edge cases as deviations, with their depths, in `measureTubePaths`' Doxygen.
- 9a has landed: `measureTubePaths`, `measureTubeRightArm`, `render/thruster_trunk` and the tube report are the measure 9b searches against.
- 9b is split (planner, 2026-11-26):
  - **9b1 `backside-handover-arm-lift`** is ready (low; probes lift-1 and lift-2). The right elbow is held out on the incoming tube leg; the right-arm clearance becomes a promise (least 14.1 mm). The palm lift was dropped: 6 to 7 times today's wrist speed.
  - **9b2 `backside-handover-stow-turn`** is ready (low; probes pull-1..3, delay-1). The gun keeps its stow frame over the first 70 % of the segment that leaves the stow, and finishes its turn before the last 30 % on the way back. Every test target passes.
    - Fixed by it: medium small main -25.5 → 0.0, trunks -11.4 → 0.8; light main 0.7 → 30.7; both heavy body clashes → 0.
    - Eased by it: heavy small main -67 → -57, trunks -53 → -42.
    - A pull-off key was rejected: it overshoots the swing anchor into a hairpin, and the uniform-speed test fails under every pull table.
  - **9b3 `backside-handover-rekey`** is ready (low; probes rekey-1 and rekey-2). It is `docs/plans/PLAN-backside-handover-rekey.md`. Decided (developer, 2026-11-26):
    - the search moves only the swing anchors; `hand_over` and `take_over` stay, so the right arm in the score is exact;
    - ISSUE 26-11-24-11 (DEEP tube roots) moved to `PLAN-backside-finish`;
    - ISSUE 26-10-19-05 is closed by it.
    Results:
    - heavy small main -57.3 → 4.2, waist -1.7 → 19.4, trunks -42.0 → -4.0 (at the stow);
    - heavy medium waist -27.8 → 5.1, trunks -12.8 → 20.2;
    - medium medium stowed -12.3 → 6.0;
    - the right forearm least is 10.6.
  - Left after 9b3, for 9d:
    - the heavy's stowing gun against the gun on the large carrier, -72.6 (small) and -90.4 (medium), over the last 10 ms of the outgoing tube leg. The developer's direction for the fix: the large arm raises its hanging gun during a tube switch, as the utility arm lifts today (`k_switch_lift`). This is 9d's first item;
    - the heavy small stowed gun 4.0 mm into a rest trunk at its stow (recorded deviation);
    - the elbow flip and the heavy's high elbow noted below.

## Open questions

- None for the umbrella; each sub-plan settles its own.

- 9b1 (arm lift) has landed. For the re-key: the art critic saw a probable elbow flip at the hand-over on every suit (side to back between the 340 and 350 ms shots of a 300 ms draw, the same at 840 to 850), and the heavy's elbow at shoulder height with the hand still forward at 820 to 830; the least forearm margins are 14.1 mm (medium medium) and 14.6 mm (heavy medium), impaler M at 44.5 ms, and `measureTubeRightArm >= 0` is now asserted.
- 9b2 (stow turn) has landed: the gun holds its stow orientation next to the stow; the hold lasts a few milliseconds and is visible only in tests, not in 10 ms shots or a 25 % replay.
