# Playtest triage

Scope: every step in `docs/PLAYTEST.md` (932 steps, 687 KB) at the start of the triage.
Question from the developer: the list outgrows the human time to play it; (a) remove what is outdated or already tested, (b) find what machines could check and what the setup needs for that.
Method: seven read-only agents, one per group of headings, gave every step one verdict with evidence (a commit, a status sentence, a superseding step, a test file and line). Every drop was then re-checked against the tree before it was applied: the commit exists and says what was claimed, the test exists and asserts the step's criterion, the step text matches. A script independently checked every path, scene script, config key, flag, chat command, map, issue ID and step cross-reference the steps name.
Per-step tables: `2026-12-11-playtest-triage-tables.md` beside this report (line numbers there are from before the cleanup).

## 1. Summary

| | Steps |
|---|---|
| Steps at the start | 932 |
| Dropped: already asserted by an existing test | 52 |
| Dropped: obsolete (the feature was reworked since) | 21 |
| Dropped: superseded by a newer step | 17 |
| Proposed but kept (cited by a plan or the backlog, or rewritten by the developer the day before) | 5 |
| Steps after the cleanup | 842 |
| Remaining steps with a machine-checkable criterion (some only in part) | about 590 |
| Remaining steps that need a human throughout | about 240 |
| Remaining steps flagged for a partial rewrite (stale bullet, setup that no longer runs) | about 100 |
| Steps holding a "judge", "acceptable?" or "decide" question | about 150 lines; about 60 steps are mainly a decision |

Kept despite a drop verdict: P-PERF-09 (the mesh LOD plan's measurement input), P-REN-23 and P-ARM-05 (cited by the backlog draft `clear-arm-ready-paths.md`), P-REP-65 (cited by the advent learn runway), P-FUNNEL-24 (rewritten the day before).

Inflow against outflow, from the file's history: about 970 steps added since October, about 40 removed, so about 4 % of all steps ever left the list, and it grew by about 100 steps a week.

## 2. Why steps went stale

1. **Reworks did not retire the steps they replaced.** The back, thruster and boot art went wings, ridge cut, ridge foot, heel orbs; the side-arm link went ring to fork; carrier arms became tubes; the shoulder laser went always-on to a toggle; the chat grammar went name-first to command-first with `/list`; the tutorial gained the revolver, one orb on leg E and the catch tube. Each left steps that describe the old thing. 12 of the 16 REN drop proposals and most rewrites come from this.
2. **Steps duplicated tests written in the same commit.** About half the drops were covered from birth: the same plan wrote a test and a playtest step for one criterion (pouch, rubber, buckler, melee and flag lines, scoreboard and summary columns, event-log text, chat commands, map catalogue, warmup loadouts).
3. **Expectations relative to "before".** "As before", "than before", "every orb that lit on the previous build": unverifiable once the next change lands. P-MOV-18, P-REN-22/57, P-ARM-35/39 and the NET real-link group are examples.
4. **Re-tuned numbers.** Later plans re-tuned damage, dash, pellets, jump interval and flag damping without touching the steps that named the old numbers (P-WPN-12/23/30/36/45/48-51/55, P-MOV-05/08).
5. **Setup rot.** `/force map` on maps that are now internal, F8 spectate (now funnel digit 8), F1-F4 teams, N for the loadout screen (now L), `/kill` (never a command), `testbed.json` and `rock_garden.json` (now `ubdev_*.json`), replay fixtures with the refused `.ubreplay` suffix or an old snapshot version.
6. **Decisions parked as steps.** "Judge whether", "acceptable?", "Decide:" lines: TTK, landing cost, heavy flight, 400 deg/s ski field, tilt angles, mine arming time, kill feed duration, logo and icon taste. They never close by playing.
7. **The file lost its order.** Steps sit under foreign headings (56 of the 71 steps under PERF are MAP steps; REN under HUD; MOD under REP; REP under FUNNEL; MERC under COLOR) and some bullets sit under the wrong step (P-REN-97 inside P-REN-100, P-MOV-29 under P-MOV-33, P-MOD-71 after P-MOD-88, P-MAP-86/98/113, P-FUNNEL-19).

## 3. What machines could check

Steps by the route that could check them (a step can have more than one route; most keep a short human remainder):

| Route | Steps | Exists today |
|---|---|---|
| (a) `scene_trace` numeric check of a scripted scene | about 100 (most of MOV, WPN, map traversal) | trace yes; no expectation mode, so nothing fails |
| (b) `scene_viewer` stills judged by the art critic | about 250 (REN, ARM, HUD, MAP, COLOR) | yes; many steps restate their scene script's own "Correct:" comment |
| (c) scene_replay, route_replay, bench, capture frames | about 30 | yes, run by hand |
| (d) a unit or loopback test in an existing module | about 100 | yes; usually one extra case each |
| (e) a new capability | about 190 | no |

New capabilities by the steps they would unlock (counts summed over the seven areas):

| Capability | Steps |
|---|---|
| `scene_trace` expectations: a scene states its numbers and fails on them | about 100 (route (a) above) |
| Headless multi-client loopback harness: scripted input and chat per client, per-client dump of what it presents (HUD model, screen and funnel state, remote poses), UI input injection | about 75 |
| Headless browser and JS harness: `--configure` page, info page, map editor | about 45 |
| `scene_viewer` staging gaps: match summary screen, hit marker (and blocked), map-change panel, spot pings, role tags, FFA score and flag column, ImGui popups, funnel role step, map-load box, tutorial phase, energy override, 2D/3D swap, culling off | about 22 |
| Perf box with stored baselines and a fail threshold (bench, `compare.py`, `profile.sh`) | about 20 |
| Network impairment on the loopback harness (latency, loss, jitter, reorder) with soak counts | about 11 |
| Two-process smoke of `./play --serve`/`--host`/`--connect` and the launcher flags | about 9 |
| Audio render to WAV with event and level checks | about 6 |
| Frame and audio-level checks on capture output | about 4 |
| Docker packaging job (`tools/package-linux.sh` tarball, run in a clean container) | 4 |
| Windows CI runner | about 7 (not pursued) |

The runway `docs/plans/PLAN-RUNWAY-playtest-automation.md` sequences these (all but Windows CI).

What stays human: motion at frame rate (pops, jitter, flicker), feel and tuning (ski, dash, wall-run, flight, TTK), taste (silhouettes, colour, legibility in a fight), the iGPU and target machines, two real machines on a real link, sound perception, the advent videos as a whole.

## 4. Process changes made

`docs/ORCHESTRATION.md` ("PLAYTEST.md") now holds the playtest rules, mirrored in the orchestrator, planner and debt-critic agent files and the plan template:
- a step only for what no test, `scene_trace` run, critic-judged scene or bench threshold can check;
- absolute expectations, never relative to an earlier build;
- decisions become `Decide:` issues (or under-playtest files), not steps;
- setups that run on a fresh checkout, steps under their own heading;
- a merge greps for the parts, names, numbers, issue IDs and step IDs it replaced and retires those steps; plans list the steps they supersede;
- a target of 150 open steps, and no net growth while above it; the merge report gives the count;
- steps move to machines as routes appear; the debt critic puts steps older than three weeks to the developer;
- the post-merge report proposes a short session (about ten steps sharing a setup), not the whole list.

## 5. Open points

- O1: about 100 partial rewrites listed in the tables (stale bullets, F-key and `/force map` setups, re-tuned numbers, `.ubreplay` fixtures, closed-issue notes). They are the orchestrator's next PLAYTEST pass; the PLAYTEST check of the runway finds the mechanical half on its own.
- O2: the misplaced steps and bullets of section 2 item 7 need a reorder pass.
- O3: about 60 steps that are mainly decisions want to become `Decide:` issues; that needs the developer to go through them once (they are marked DECISION in the tables).
- O4: the replay fixtures in `replays/` and `generated/` that the REP and NET steps name must be re-recorded on the current game version before those steps can run.
- O5: during the triage, two reports appeared before their agents had finished, with invented step IDs and commits and no tables behind them; they were discarded and the real reports used. Evidence-checked hand-backs (commit exists, test exists, text matches) are the guard; keep it for any agent that proposes deletions.
- Follow-up, same day: O2 done (148 steps moved under their own headings, MERC got one); O1 and O3 done for the 172 steps the tables mark (167 rewritten, 3 deleted, 50 `Decide:` issues `26-12-11-12` to `-61`). Left for the PA-1 check: unmarked steps with relative wording or judge questions (P-MOV-30 is one), and lowercase `issue <id>` references to closed issues.
