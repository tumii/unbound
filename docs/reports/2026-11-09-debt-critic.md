# Debt-critic run 2026-11-09

Previous run: 2026-10-31. Audited at main 9d521dc. Full report delivered in the orchestrator session; the points below are what stands for the developer.

## Overdue

1. No PLAYTEST step has been confirmed since IDs began (513 steps, 277 added on or before 10-26). The v0-gating netcode steps (P-NET-01, -13, -18 to -22, P-WIN-05) and the net series' two-machine steps (P-NET-24 to -37) are unrun; one two-machine session covers about 25 NET steps.
2. Damage-model follow-ups live only in `PLAN-damage-model-handover.md` and `PLAN-damage-model-1-blasts.md` (no issues filed): the `Explosion::explosive_damage` to yield rename, the info-page `hit_impulse` key, the conc'd-flag drop distance, the `SpeedLanceSwingsExactlyAsTheBlade` nit, the 4b2 assertion nit. Probe results `tools/course_dims/probe_results/part4.txt` exist only on branch `worktree-agent-a64e02b4157daf43d`; branch `worktree-agent-a659e884c23a00177` waits on deletion.
3. Decide issues 26-09-06-02, 26-10-01-09 (b) (answered in the runway, issue still open), 26-10-25-03; high issues without plan 26-09-29-10, 26-09-28-14, 26-11-03-17, 26-11-01-01, 26-11-01-08; `PLAN-stress-host-profile` parked on structural assertion 15.
4. Stale: `ship-v0-and-packaging.md` row 10 (26-10-26-01 closed), `REDO-BROKEN--add-gamemode-slice-wars.md`, the runway's collision-tuning move; 9 orphan issues (26-09-03-06, 26-09-05-03, 26-09-16-06, 26-09-29-09, 26-09-29-12, 26-09-30-07, 26-09-30-41, 26-10-06-03, 26-10-31-07).

## Decided without a decision

1. Impulse-grenade flag drop ticked as fixed in `playtest-findings-11-04.md`, open in the blasts plan (`k_flag_conc_speed_mm_s` still fixed).
2. Kinetic payload: the two weapon CSVs disagree and the code (pure push, yield 0) follows neither; no deviation file.
3. `guidance/under-playtest-dash-energy.md` states 500/1300/3200; the code has 600/1400/3200 and `k_dash_gravity_loss_share = 0.5`.
4. `FIX-verify-map-editor-js.md` was put first in line by the developer; the runway files it under "Not now".
5. `deviation-netcode-exact-sim.md` drafted in the runway, never confirmed.

## Clusters proposed as backlog items (pending the developer)

- `polish-faction-suits.md` (CORE head budget, faction armour leftovers; decide the 5 m reading bar)
- `blend-arm-switch-motion.md` (transitions blend from the current pose; decide presentation memory vs per-transition clocks)
- `unify-match-flow-local-and-hosted.md` (local play vs GameHost match flow; decide whether local play runs the host's flow)
- `rework-thruster-trunks-and-pack.md` (trunk thickness rule vs the 0.75 root share)
- `fix-classic-maps-and-flagstands.md` (map orientation and terrain sources first)

Accepted: none yet. Dismissed: none yet. Issue cross-references wait on acceptance.

## Acted on by the orchestrator

- `PLAN-small-6-flag-reach-head-clearance.md` (untracked, parked) committed on main so it cannot be lost.
