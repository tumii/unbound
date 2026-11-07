# PLAN-runway: planning runway (not a plan)

Status: runway (never run: no coder, tester or reviewer works from this file)

The planner's ranking of `docs/backlog/` for the next planning sessions. It is named `PLAN-` only because that is the one path the planner may write; the planner rewrites it when a draft is planned, lands or changes.

## Run report

- **Sessions 11-06/07 (with the developer): the damage model series ("push part + yield", one contact rule).**
  - Merged: parts 1, 2, 3a-3d, 4a (contact probe), 4b1 (surfaces, crashes and round bounces by contact; `86a99e0`, kernel hash `0xb3dac865516e2a2f`) and 5 (melee yields).
  - 4b3 (ski approach field) merged at `22a10a0`, hash unchanged, mergeable at first review. Its probe rows matched round 7.
  - 4b2 merged at `63a0570` (hash unchanged; 614 unit + 2 smoke tests green). **The series is complete; no damage-model plan is pending.**
  - Nit from 4b2: the comments "well below" / "between 0.3 and 0.6 of `surfaceLethalClosingSpeed`" beside the literal scenario speeds 37.1 and 39.75 m/s (rubber and force-damage tests) are true today (0.41, 0.44), but no assertion checks them. Fold an assertion into the next plan touching those tests.
  - The probe results (`tools/course_dims/probe_results/part4.txt`, rounds 1-7) exist only on the probe branch. The orchestrator should archive them, for example in a `docs/reports/` entry, before deleting the branch.
  - Reviewer notes on 4b3, for later plans:
    - The field's step 1 takes the nearest surface, so a wall beside a floor landing can take the field for a tick. This is in P-MOV-26 as an observation; if play shows it, the follow-up is choosing the surface along the path instead.
    - Lesson: step-level test figures in a test contract (15 ± 0.1 m/s, ≤ 1 hp, > 90 % speed, 2 % at 90°, 1 m/s tick-phase spread) were plan literals, not header promises. Put such figures into a header's `\detail`, or phrase them as relations.
    - Lesson: name the tutorial or course cases a physics plan must keep green in the test contract, and say where a measured quantity is read (e.g. "closing speed at the first sample within 600 mm").
  - The decisions, probe rounds 1-7 and lessons are in `PLAN-damage-model-handover.md` until the orchestrator retires it.
  - Small points left (none planned):
    0. `PLAN-damage-model-1-blasts.md`'s remaining follow-ups (the file is trimmed to them):
       - rename `Explosion::explosive_damage` to a yield name (one small plan, pair low; touches `//unbound/common:weapon`, about 900 dependents, so keep it a step of its own);
       - the developer's deviation file for the impulse payload;
       - the conc'd flag drop distance item.
    1. Info page JSON key `hit_impulse` (`tools/info_stats/info_stats.cpp`, read by `make_info_page.py` as the "force" column): rename it, because it now carries the nominal contact push (`nominalDirectHitImpulse`). Small and cosmetic; plan it on request (pair low).
    2. Developer, by hand: a deviation file for `guidance/unbound - weapons - public summary.csv`'s kinetic row ("half damage, same knockback"), which the push-plus-yield model no longer follows.
    3. Orchestrator housekeeping:
       - archive the probe results, then delete the probe branch `worktree-agent-a64e02b4157daf43d`;
       - move the open follow-ups of `PLAN-damage-model-handover.md` and the trimmed `PLAN-damage-model-1-blasts.md` into issues or the backlog, then delete both files;
       - file the reviewer nits: `melee_table_test` `SpeedLanceSwingsExactlyAsTheBlade` still says "same Melee"; 4a's test-contract relations, which are recorded as lessons in the handover.
    4. 4b3 merged with its tests green. Whether a test pins the 1 m/s tick-phase spread is not confirmed; if a later change trips it, adjust the bound, not the rule.
    5. Issue `low-26-10-01-09`: only its dash-overcharge item is open, and it is unrelated to the damage model. Developer: "Overcharge is coupled to dash, naturally". Close it on his word, or fold it into the collision tuning draft below.
  - After that: playtesting. P-WPN-63 to 66 cover blasts, round masses, direct hits and melee; P-MOV-24 to 26 cover explosive jumps, landings and crashes, and the ski field. They decide the tuning of κ, the yields, the field's 400°/s and its 2 m depth.
- **Session 11-05 (with the developer): `fix-muzzle-and-aim-line.md` planned as four plans.**
  - Part 1, `PLAN-muzzle-origin.md`, **merged** (`895d995`; kernel hash now `0x4178274220f46938`).
    - Fires, projectile throws and flag throws launch from the tick-start pose (`tickStartLaunchBasis`).
    - 26-10-31-04 (rounds converge on a 10 m scene aim point) and 26-10-28-07 (the heavy's ballistic aim follows the laser mark) are closed as explained.
    - Its plan file still carries uncommitted follow-up edits naming the three plans below.
  - Developer decisions:
    - fix the moving origin now, not with shooter-authored shots;
    - include throws and flag throws;
    - document 26-10-28-07 rather than change the ballistic aim;
    - in a clamped world the steep aim band follows the slice end on the cursor's side, so the facing flips at the vertical;
    - chaingun barrels anchored to the slot cooldown, accepting a 20 Hz re-phase of remote rings on a joined client (judged in P-WPN-59).
- **Session 11-04 (netcode, several parts):**
  - the net series was planned and run from net-1 to net-21;
  - the developer's choices were "delta, then parts" for the snapshot cut and "keep `k_fields`, add a host memo";
  - Welcome: "not no world at all", a reduced world plus merge.
- **Session 11-03/04:** `improve-the-flags.md` and `some-additional-nits.md` planned and landed.

## Ready, waiting to run

Every net plan (net-1 to net-21), `PLAN-minimap-followed-heading`, `PLAN-remote-short-rounds`, `PLAN-remote-thrown-flag`, `PLAN-spawn-reservation-identity`, `PLAN-net-test-gaps`, `PLAN-stress-input-lead` and `PLAN-muzzle-origin` have merged (`main` `895d995`).

Queued:

- `PLAN-side-view-aim-sim.md` (normal; kinematics, physics, one preview line). Its prerequisite `PLAN-muzzle-origin` has merged.
  - `weaponAim`, `weaponAimOf` and `weaponAimForLook` take an optional clamp plane (`detail::steepBlendYaw`); the launch bases, `spawnFromBasis` and the grapple rope end pass the world's plane. `weapon_pose.hpp` (334 dependents) changes alone in step 1.
  - Closes 26-09-29-20.
  - The plan's line numbers are from `60cbfb8`; muzzle-origin moved some in `world_step.cpp`, `action_gate.*` and `projectile.cpp`.
- `PLAN-side-view-aim-draw.md` (`low`; render, shell, two app files; after the sim plan): `FrameScene::aim_clamp`, passed at the 8 render and 4 overlay aim calls. Closes 26-09-29-19. P-ARM-45.
- `PLAN-chaingun-barrel-phase.md` (`low`; animation, one doc line in modelling): the ring's full-spin phase follows the slot cooldown. Closes 26-10-18-14. P-WPN-59 (P-WPN-58 is muzzle-origin's moving-muzzle step). Disjoint from both side-view plans, so it may run beside them.
- **Session split: closed** (`main` 1b1cbb2; plans 0 to 10, 7b and 9b merged; 599 unit + 2 smoke tests).
  - Every session thread main and its helpers live in `//src/unbound/session` (assertion 20: never `app`, SDL or ImGui); `app/session.*` is gone.
  - Issues closed on the way: 26-11-05-01 (input lead; on-time 0/200 before, 200/200 after), 26-11-03-14 (vote paths), 26-09-26-11 (Welcome and generation rule, now `session/joiner_link`, shared with the stress client).
  - 26-09-30-37 (a) narrowed to the thread level.
  - Follow-ups are ranked below.
  - Lessons for later move or rename series:
    - Every plan sentence the tester will pin must be checked against the moved body and against the other headers it relies on.
    - Each action has exactly one owner.
    - A plan with a bulk rename makes the coder rerun every acceptance grep after the last commit and paste the output.
    - A sentence the coder adds beyond the sketch states its boundary with the same operator as the rule it qualifies.

Parked:

- `PLAN-stress-host-profile.md` (draft, held back by the developer). It injects `//unbound/profile` into `server:game_host`, which structural assertion 15 forbids. A revision needs another seam (a scope hook the harness fills) or the developer's word to narrow the assertion. The next host-cost cut waits on it.

## Ranked (to plan next)

1. **`playtest-findings-11-04.md`** (new; noted on net-17): about 20 findings across movement, rendering, rules, flag, dash, animation and melee naming. Its own PRIO1: "downhill skiing is BROKEN, steep hills lock sideways". Plan in areas, ski first; several items need a "decide first" with the developer:
   - after warmup, respawn everyone in their spawn-hold capsule;
   - flag damping;
   - impulse-grenade flag drop;
   - light and medium dash strength;
   - melee renames and the 1.5 m reach.

   Check each item against the issues first: the map-switch hang and the mine desync may already be filed.
2. **Session-split follow-ups** (each small; none started):
   - Issue 26-11-05-10: a bot added after a `/mode` in the same drained batch may sit on a team the new mode lacks. Both add-bots paths (`addRosterBots` in `session/host_commands.cpp`, `addLocalBots` in `session/local_commands.cpp`) resolve the team against the running `team_count`, with one test each. It changes behaviour.
   - Issue 26-11-04-15: the receiver loadout cache, shared by the joining client and the stress client. It is the natural next joiner-link leaf.
   - Namespace pass: the `app::` types `shell` and `session` took from `app` (`app::TimeScale`, `app::LocalDeathTracker`, `app::HostPortMapping`, `app::ProfileInstall`, ...). Decide the target namespaces first. `live_profile` might then move to `//unbound/profile`.
   - Nit: `src/unbound/session/BUILD.bazel` comments over 100 columns (l.106 from 9b, older ones before it).
3. **Netcode review leftovers:**
   - `LATER-revisit-event-handling.md` (shooter-authored shots, more events, ego datum review; interactive, see its text). The muzzle origin it waited on has landed; the origin is shared by client and judge via `tickStartLaunchBasis`.
   - The host-cost cut once `PLAN-stress-host-profile` is unparked.
4. **`clear-arm-ready-paths.md`**: two highs (26-10-20-03, -04), animation and art; decide the clearance rule (hard assert vs. measured graze depth) first.
5. **`finish-tutorial-for-v0.md`**: blocked on one full developer run (its "Decide first").
6. **`ship-v0-and-packaging.md`**: re-derive the open rows; Linux tarball (`dist/` has only the Windows zip) and Windows verification (P-WIN-05) remain.

## Netcode review: decisions and measurements (kept for the next netcode plans)

Decided with the developer:

- **Scale.** 32 players for playtests now; nothing in the design may block 64 (no fragmented snapshot). Every client still gets every agent (Tribes visibility; enemy knowledge stays client-local).
- **Remotes.** A remote is extrapolated to the present with its carried controls (net-16, net-17).
- **What travels.**
  - Whatever a client can rebuild by integer rules from reliable events and ticks stays off the wire. Whatever it derives from the double physics is a prediction and needs a correction path.
  - Armour and shield travel exactly (u16).
  - Field classes: public every snapshot (field-wise delta), public by event fold, reliable on change, owner only.
  - Remote aim target is owner-only; only `laser_mark` travels.
- **Host cost** (session 11-04e). The host must also run on a cheap machine, possibly as a listen host on the dev machine during playtests. Every netcode plan states a host-cost bar for the 32- and the 64-client run.
  - Reference marks (recorded, not blocking; planner's unmeasured conversion): about 25 % Budget at 64 on the dev machine for a small VPS, about 15 % for a Pi-class board. An aarch64 build is unverified.
- **Countdowns to deadlines in the sim:** later and optional ("deadlines later, wire first"); net-5 took the wire gain with expiry ticks.

Measurements:

- Before the series (32 clients, 15 s, `drop`): about 355 KB/s out and 42 KB/s in per client.
- After net-15 (`c74104c`):

  | Clients | Budget | Parts per tick | Applied at `--loss 5` |
  |---|---|---|---|
  | 32 | 8.7 % | 1.41 | 94.9 % |
  | 64 | 34.8 % | 2.71 (max 8) | 94.8 %, 7.4 % of ticks partial |

  The worst gap under loss is about 200 ms. STATUS "Netcode" has the current per-client bandwidth (about 41 KB/s out at 32).
- Cheap host: 32 clients fits both marks; 64 needs about 1.4x (VPS) or 2.3x (Pi) less. Where the 64-client tick goes is unmeasured until the host profile runs.
- Deferred by the planner:
  - owner-first part packing (negligible at 32, about 90 % instead of 95 % applied at 64 under 5 % loss);
  - roster slot indices on the wire (an unchanged u64 id costs nothing in a record delta).
- Plan-writing lessons:
  - a cost bar names the 64-client run;
  - write probe criteria as "a commit message on the branch", not "the last commit".

### Deviation draft for the developer: `guidance/deviation-netcode-exact-sim.md`

`guidance/` is human-owned; the planner drafts, the developer adds the file. It pins the doctrine row of `unbound - netcode.csv` (the info page build checks the pin).

```markdown
# The server runs the exact simulation, not a Bayes filter

CSV: `unbound - netcode.csv` — "updates a bayes-filter-based algorithm on the server"
Code: the server steps the same deterministic fixed-point `stepWorld` every client runs, and its state is the truth. Clients send their stamped controls every tick and their discrete actions (fire with its launch basis, slot switch, reload, melee, arm, grapple, dash, jump) as reliable, client-authored messages that the server applies at their own tick or late within `k_action_late_window_ticks`. The doctrine's sanity check ("last state + dt gives reachable next state") is the action gate: an authored origin must lie within `k_action_origin_tolerance_mm` of the server's own. Clients predict, reconcile to server snapshots (a no-op when the prediction was right) and smooth the ego's correction so nothing warps. Where: `src/unbound/physics/action_gate.hpp`, `unbound/state/controls.hpp`, `src/unbound/server/game_host.hpp`, `src/unbound/client/game_client.hpp`
Why: an exact simulation gives one answer that every machine can replay (replays, kill-cam, reconciliation), and because the sim rounds its state to the wire grid every tick, a snapshot transfers the server's state exactly; a probabilistic filter gives none of that and makes hit detection depend on tuned uncertainties. The doctrine's other rows stand: frequent small updates plus occasional correction, the client's local estimate fed by its own input and server data, and no warping.
Confirmed by the developer: 
```

## Still open from the open-decisions review

For the orchestrator, on the developer's word (not yet done on `main`):

- Delete `docs/issues/low-26-10-01-02-suit-look-taste-decisions.md` (no code link; superseded by the 11-02 armour notes).
- Delete `guidance/deviation-boom-blaster-push-only.md`; rename `guidance/deviation-dash-energy.md` to `guidance/under-playtest-dash-energy.md`.
- STATUS "Current versions" names kernel hash `0x719ebbdc10effc3b`; `kernel_identity_test.cc` pins `0x4178274220f46938` since muzzle-origin.

For the developer by hand:

- `configs/tester2.server.cfg` line 17 `shockwave_damage_percent = 0` (removed key; gitignored file).
- Move the collision-tuning draft into `docs/backlog/`.
  - Partly superseded by the damage model series: part 4 decided one contact rule for agent-agent and agent-surface contacts, with a 15 m/s dead zone and a dash into a wall paying the contact demand. What is left of the draft is the dash strength and the dash overcharge.
  - It absorbs 26-10-01-09; delete that issue and its link (after 4b2: `physics/vitals_step.hpp`) when its plan lands. `playtest-findings-11-04.md`'s dash item ("dash for light/med too weak") belongs with it. The text:

  ```markdown
  # Collision tuning: player/player, player/ground, dash

  Player/player and player/ground collisions get one fine-tuning pass; the dash is handled in it too.

  ## Absorbs
  - 26-10-01-09: surface impact damage above 15 m/s costs armour on ski grabs and landings;
    a heavy dash head-on into a wall costs 13-19 % armour, and every dash overcharges
    1.6 / 2.13 / 3.2 s (light/medium/heavy), disarming the arm and dropping a carried flag.

  ## Decide first
  - One impact rule for agent-agent and agent-surface (today: `impactHitpoints` with the 15 m/s
    dead zone for crashes, a linear rule without dead zone for surface landings), or two?
  - Does a dash into a wall cost armour at all, and does the dash overcharge stay?
  ```

## Not now

- `MUCH-LATER-proximity-voice-chat.md`, `REDO-BROKEN--add-gamemode-slice-wars.md`, `ZZZ-housekeeping.md`: not asked for now.
- `watch-git-lock-and-worktrees.md`: a watch item, not work.
- `FIX-verify-map-editor-js.md`: low issues only.
- Fully planned; the developer may delete these drafts:
  - `fix-muzzle-and-aim-line.md` once the side-view and chaingun plans merge;
  - `fix-match-rules-and-lives.md`, `open-decisions-review.md`, `playtest-findings-10-28.md`, `improve-the-flags.md`, `some-additional-nits.md`, `commands-and-voting.md` and `carry-remote-presentation.md`, if still present.
