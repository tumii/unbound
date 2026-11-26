# PLAN-backside-handover: hand-over paths clear of the new back (umbrella)

Status: draft (umbrella; sub-plans below; 9a and 9b1 done, 9b2 ready, the next to plan is 9b3)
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
- **9c `backside-handover-tubes`**: tube shapes routed clear of the trunks (26-11-23-08), and the tangent-turn bound (26-11-23-09).
- **9d `backside-handover-overlap`**: gun against gun on interrupted and overlapping switches and against the large gun (26-11-17-12 (a)–(e), 26-11-17-04). It starts with a measurement of those scenarios.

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
  - **9b3 `backside-handover-rekey`** comes next. The tube search scores the trunks, the other stowed guns, the fine stow ends and the right arm (through a key-parametric arm), the rows are re-keyed, residuals are recorded as deviations, and the DEEP tube roots (26-11-24-11) are fixed. Left for it after 9b2 (probe delay-1):
    - heavy small main -57.3, trunks -42.0, stowed -72.4 (the hanging large gun, 141–147 ms out);
    - heavy medium waist -27.8 and trunks -12.8 (mid-path, 28.5 ms in), stowed -90.6;
    - medium medium stowed -12.3;
    - the elbow flip and the heavy's high elbow noted below.

## Open questions

- None for the umbrella; each sub-plan settles its own.

- 9b1 (arm lift) has landed. For the re-key: the art critic saw a probable elbow flip at the hand-over on every suit (side to back between the 340 and 350 ms shots of a 300 ms draw, the same at 840 to 850), and the heavy's elbow at shoulder height with the hand still forward at 820 to 830; the least forearm margins are 14.1 mm (medium medium) and 14.6 mm (heavy medium), impaler M at 44.5 ms, and `measureTubeRightArm >= 0` is now asserted.
- 9b2 (stow turn) has landed: the gun holds its stow orientation next to the stow; the hold lasts a few milliseconds and is visible only in tests, not in 10 ms shots or a 25 % replay.
