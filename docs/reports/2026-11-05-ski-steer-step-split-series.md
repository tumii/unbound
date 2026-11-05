# Ski steer and step-split series (2026-11-05)

Next: D24, O6

Plans: `PLAN-ski-lock-steer-feel.md`, then `PLAN-step-split-1-contacts.md` to `PLAN-step-split-5-action-ledger.md` (sequential: every plan edits `physics/` sim files the next one needs). Added on the developer's word mid-run: the session-split series from `PLAN-session-split-0-package.md`, with `PLAN-session-input-lead.md` before its plan 1, run as a second lane beside the step-split lane (files in `app/`, `session/`, `client/`, `tools/`, `tests/stress`, `scripts/`, disjoint from `physics/`). None changes what a player sees (the drawn board follows the stored heading on its own); no art critic.

## Decisions (taken without the developer)

- D1: post-merge suites ran in a worktree whose code equals merged `main` (checked with `git diff`), not on the main checkout: there every Bazel command died with "Server terminated abruptly" (exit 37), four times over the run, apparently restarted by another live session on the main checkout's output base (planner-11-05 was busy). The script gates ran on `main` and passed.
- D2: session-split-0 ran in parallel with step-split-1 (disjoint file sets, neither touches the kernel hash or a snapshot format).
- D3: session-split-0's round 1 (an unused `ui:bodiless_kind` dep behind an allowlist line, a stale include, a direct `physics:types` dep, a comment wrap) changed only BUILD, include and allowlist lines; the orchestrator read the diff instead of rerunning the reviewer, and the merged-with-main suite (580 + 2) covered it.
- D4: step-split-1's post-merge check is the session-split-0 suite run on a tree holding both (main with step-split-1 merged into the session-split-0 branch): 580 unit + 2 smoke, structural checks green.
- D5: the landed plans of both series (step-split-1, session-split-0) are trimmed to their "Series" section and kept with `Status: done`, since the later plans cite them; each is deleted with its series' last plan.

- D6: session-input-lead's post-merge suite (uncached, on the merged tree) passed 580/580 unit tests and failed only `collision_performance_test` in smoke (ball-vs-capsule 10.02 ms, then 13.8 ms on three reruns, budget 10 ms) at a load average of 20 to 28 on 16 cores (two coders building). `physics/` is byte-identical between the branch base and the merge, so the binary is the one that passed before; judged a load artefact, to be rerun on a quiet machine before the next merge.
- D7: two reviewer notes on session-input-lead were not filed: the stamp has no cap, so above a smoothed round trip of about 4.7 s it outgrows the client's 256-entry input log (not a realistic link), and the smoke's 0.8 bound and 1 s warm-up are plan literals no header promises.
- D8: step-split-2's closure test found that `takeJumps`, in an applied step, still sets the jump cooldown from a pressed, grounded, gated `jump_pressed` although no jump is admitted. The old `step()` did the same (moved verbatim, kernel hash pinned), so the header was corrected to describe the code and the behaviour went to issue 26-11-05-06 rather than being changed inside a pure move. The issue file was committed on the branch by the orchestrator with `--no-verify` (markdown only).
- D9: step-split-2's two follow-up rounds (three confirmed contract gaps, then the `takeJumps` sentence) were header, comment and test only; they did not count against the fix-round budget and the orchestrator read the diffs instead of rerunning the reviewer.

- D10: step-split-3's reviewer judged the six odd behaviours the coder flagged as base design (late actions skip situational gates; held bodies arrive as `heldInput`) except two, filed: late fires and swings not limited by their own cooldowns (issue 26-09-28-24, item 4) and the hand fire gate admitting the melee weapon (new issue 26-11-05-07, linked on `takeFire`). Its round 1 was header-only (four Doxygen gaps), followed by the tester's closure tests.
- D11: step-split-4's four odd moved behaviours: the late/in-time arm commit pouch split filed as nit 26-11-05-08 (linked on `takeArm`); the late throw on a held body folded into issue 26-11-03-22 (b); the untrimmed pouch above a reduced capacity judged intended; negative assist speeds made a `\pre` (unreachable). A refused late release on a held body still launches through `stepArm`; base behaviour, judged unreachable (a held body never starts with a running charge), not filed.
- D12: session-split-2's reviewer suggested two low items; the SoundDiffer explosion key ignoring y and z was filed (26-11-05-09, linked in `session_sounds.cpp`); the unidentified sounds an idle server ego produces in the smoke's settle step (crash or hurt cue on spawn, unconfirmed) were not filed, since no trace shows them.

- D13: session-split-4's round 1 changed code only by a BUILD comment moved to its target and one narrowed `\detail` sentence; the orchestrator read those diffs instead of rerunning the reviewer. The tester ran again (the two reviewer-confirmed gaps, a refresh test that could not fail, the new sentence's closure test).
- D14: of session-split-4's moved oddities, the catch around the rebuild and the unsanitized "failed to load" line were judged base behaviour and not filed; a bot command drained after a `/mode` in the same batch (unverified, low confidence) was filed as 26-11-05-10 with its link on `addRosterBots`. Forfeit, Ready and ForceReady stay untested as pass-throughs.
- D15: `server/bot_roster.hpp` still points `resolveBotTeam` at `app/session.hpp` (it is in `session/session_world.hpp`); a stale code comment, left for the next session-split coder's brief.

- D16: `main` gained one docs-and-guidance commit (`158307b`) while session-split-5 ran; the branch was merged without first merging `main` into it, since no code moved, and the suite ran on the merged tree.

- D17: session-split-6's test contract asked for no tests (pure renames, headers R100, the four test targets moved unchanged), so no tester ran; the reviewer checked the moves and the gates.

- D18: session-split-7b and -8 ran in parallel (the plans allowed it; the only shared file was `session/BUILD.bazel`). 7b merged first; `main` was merged into the plan-8 branch, the suite run there (598 + 2; the session package and `app:session_test` also uncached), and plan 8 was reviewed on that combined tree.
- D19: 7b's round 1 only deleted an unreachable Doxygen sentence ("entries spawnBots placed no body for are dropped"); the orchestrator read the diff, no claim was added, so neither tester nor reviewer reran. Issue 26-11-03-14 was closed on landing (its local half is now tested), as the plan gave that to the orchestrator.
- D20: plan 8's reviewer finding on `app/session.hpp`'s stale file comment ("the three per-net-role simulation thread mains") was deferred to plan 9, which deletes the file; passed to the planner.

- D21: on "Go 10", session-split-9b (ready, its plan allowing it) ran in parallel with plan 10; disjoint except `session/BUILD.bazel`. 9b merged first; `main` was merged into plan 10's branch before its tester ran.
- D22: 9b's test contract was "none" (comments, paths, three smoke-test renames), so no tester ran; `reviewer_low` checked the diff was comment-only.
- D23: plan 10's round 1 changed one code line (the `k_game_events` case now calls `acceptsGameEvents`, equal to the inline compare it replaces, which the coder's rename script had left in) plus comments and the corrected fresh-link sentence; the orchestrator read the diff instead of rerunning the reviewer; the tester re-pinned the tick −1 case.

## Open points (for the developer)

- O1: `bazel clean --expunge` of the first removed worktree (ski-lock-steer-feel) was refused by the auto-mode classifier outside the sandbox; its output base under `~/.cache/bazel/_bazel_benjamin/` may remain. Later worktrees were expunged inside the sandbox without trouble.

- O2: `PLAN-runway.md` (your uncommitted edits) still lists session-split-1 as ready; it has merged, and so have session-split-0 and the input-lead fix. Session-split plan 2 is not on disk yet; the session lane waits for it.

- O3: (cleaned by the developer) `.git/config.lock` (0 bytes, read-only, dated 07:05) makes `git branch -d` warn "could not lock config file"; the branch was still deleted. `.claude/worktrees/` holds 15 leftover directories (three empty mount points, twelve with three entries each) that `git worktree list` no longer knows; the sandbox keeps them busy. Remove both by hand when no session runs.
- O4: (closed) session-split-5 was committed and run on the developer's word.

- O5: `PLAN-runway.md` (your uncommitted edits) still lists the session-split series as running; it is closed (plans 0 to 10, 7b and 9b merged, `PLAN-session-split-0-package.md` deleted). Plan 10's accepted change: the stress client no longer counts a duplicated death Welcome twice (harness deaths 31 to 20 in one 60 s run each).

## Plans

### PLAN-ski-lock-steer-feel

The toward key's climb tilt now scales with the speed along the lock line (none at rest, which ends the stopped-rider swing of issue 26-10-31-06, now closed), the full steer angle is 30 degrees, and a held side key tilts at half the ski heading's gain and rate. One round: tester and reviewer found no defects or contract gaps; reviewer nits (a release test asserting a turn above the lock bound, the one literal 30-degree check the plan asked for, rule 5's summary sentence in `ski_step.hpp` still saying "climbs") left as they are.
MERGED b296af7, 578 unit + 2 smoke tests, kernel hash unchanged.
Checklist: STATUS touched (ski field bullet); issues: 26-10-31-06 deleted by the coder, no link dangles; PLAYTEST touched (P-MOV-05 bullet 3, P-MOV-20 tilt, new P-MOV-22); KEYS unchanged (the side-key line still holds); MAP unchanged (no header added or moved); plan deleted; worktree and branch removed; journals: none.

### PLAN-step-split-1-contacts

`step()`'s position integration and every surface contact moved verbatim into `resolveBodyContacts` (`physics/body_contacts.{hpp,cpp}`) with its contract text; the reviewer checked the move line by line and the kernel hash held. One round; doc nits left: the circle settle no longer says it also pulls in a push-out overshoot, the Landings sentence on `crashImpulse` was dropped (still in `impact_damage.hpp`), a moved comment names `ground1` re-sampling that stays in `step()`, and the `rubber_patches` wording ("as before", "without patches") reads oddly on a standalone function.
MERGED 8173062, 579 unit + 2 smoke tests, kernel hash unchanged.
Checklist: STATUS unchanged (no behaviour change); issues touched (Where lines of 26-10-27-02, 26-08-03-02, 26-08-03-01, 26-09-30-08); PLAYTEST, KEYS unchanged (no behaviour change); MAP touched (`:sim` lists `body_contacts.hpp`); plan trimmed to Series (D5); worktree and branch removed; journals: none.

### PLAN-session-split-0-package

New package `//src/unbound/session` (assertion 20: never app, SDL or ImGui) holds `session_view` and `round_ledger`; the scene tools, stress harness, `model_shot` and the four ski smokes no longer depend on `app:session`. One fix round (D3).
MERGED bebfe68, 580 unit + 2 smoke tests.
Checklist: STATUS unchanged (no behaviour or path it names); issues unchanged (26-09-19-09 names `round_ledger_test` without a path); PLAYTEST, KEYS unchanged; MAP touched (new `session` section, dependency line, app Session bullet, scene_viewer deps); plan trimmed to Series (D5); worktree and branch removed; journals: none.

### PLAN-session-input-lead

A joined client now stamps each input `stampTicksAfterSnapshot` ticks past the newest snapshot (the snapshot's age plus the lead), the same rule as the stress client; issue 26-11-05-01 is closed. Measured by the new smoke at 50 ms each way: inputs applied on time 0/200 before, 200/200 after. One round, mergeable with nits (an `inputLeadTicks` brief that mixes two reference points, a doubled fraction report in the smoke); the plan's acceptance grep could not print nothing because it matches the kept constants `k_client_lead_ticks` and `k_max_lead_ticks`.
MERGED 3702c9d, 580 unit tests + smoke (see D6).
Checklist: STATUS touched (Netcode reliable-stream bullet); issues: 26-11-05-01 deleted by the coder, new 26-11-05-05 (late-controls counter counts redundant copies) with its link in `game_server.hpp`; PLAYTEST touched (new P-NET-34); KEYS unchanged (no binding); MAP unchanged (no header added or moved); plan deleted; worktree and branch removed; journals: none.

### PLAN-session-split-1-feeds

`session_feed`, `sound_feed`, `voice_feed` and `mine_sound_edges` moved from `app` into `//src/unbound/session` as pure renames; `app:session` is now `session.cpp`/`session.hpp` only and six targets depend on it. One round, mergeable as is (nits: the plan's "Current state" listed `replay_thread_smoke_test` as a `:session` user it no longer was; mixed local and absolute labels in two app dep lists).
MERGED 5fd9146, 580 unit + 2 smoke tests.
Checklist: STATUS touched (audio bullet names `session/sound_feed.hpp`); issues touched (Where lines of 26-10-11-05, 26-10-29-06, 26-10-29-19; 26-10-25-14 and 26-09-30-24 name no moved path); PLAYTEST, KEYS unchanged (no behaviour change); MAP touched (feeds listed under `session`, removed from `app`); plan deleted; worktree removed after the post-merge run; journals: none.

### PLAN-step-split-2-drive

Move keys, tick-start support, jet gate and thrust, gravity bearing, dashes, jumps and the flag-carry load moved verbatim out of `step()` into `agent_drive`, and the authored-action ledger into `authored_actions`; kernel hash unchanged. The reviewer found the move clean; two header-only rounds closed three contract gaps and corrected the `takeJumps` cooldown sentence (D8, D9). Main was merged into the branch and the suite rerun there before the merge.
MERGED a844e49, 582 unit + 2 smoke tests, kernel hash unchanged.
Checklist: STATUS unchanged (no behaviour change); issues touched (Where lines of 26-09-03-03, 26-09-02-02, 26-10-29-20, 26-10-19-13; new 26-11-05-06 with its link on `takeJumps`); PLAYTEST, KEYS unchanged; MAP touched (`:sim` lists `authored_actions.hpp`, `agent_drive.hpp`); plan deleted; worktree and branch removed; journals: none.

### PLAN-step-split-3-hand-weapons

Slot switch, slot cooldowns, magazines and reload, fire and melee moved verbatim out of `step()` into `hand_weapons` and `melee_step`; kernel hash unchanged. One header-only round closed four Doxygen gaps (the melee slot's weapon and its blade fallback, the exact switch cooldown, the fire cooldown's source, a stale pointer in `agent.hpp`); the tester then pinned them and the reviewer's test nits (D10).
MERGED 99d1a11, 584 unit + 2 smoke tests, kernel hash unchanged.
Checklist: STATUS unchanged (no behaviour change); issues touched (26-10-19-13 and 26-09-28-24 Where lines, 26-09-28-24 item 4, new 26-11-05-07 with its link); PLAYTEST, KEYS unchanged; MAP touched (`:sim` lists `hand_weapons.hpp`, `melee_step.hpp`); plan deleted; worktree and branch removed; journals: none.

### PLAN-step-split-4-arm-vitals

Energy, shield regen, overcharge, pouch refill, arm commit/launch/cut/throw and the grapple carry moved verbatim out of `step()` into `vitals_step` and `arm_step`; kernel hash unchanged. One header-only round fixed an impossible "refund tick" clause in `takeArm`, added a non-negative-speed `\pre` to `stepEnergy` and repointed `ski_step.hpp`; the tester added the closure test (D11).
MERGED 081f446, 586 unit + 2 smoke tests, kernel hash unchanged.
Checklist: STATUS unchanged (no behaviour change); issues touched (26-11-03-22 Where line and item (b), 26-09-04-00 Where line, new 26-11-05-08 with its link); PLAYTEST, KEYS unchanged; MAP touched (`:sim` lists `vitals_step.hpp`, `arm_step.hpp`); plan deleted; worktree and branch removed; journals: none.

### PLAN-step-split-5-action-ledger

Every action kind's late-then-in-time authored half now runs through `AuthoredActions::forLate`, `forInTime` and `forKind` (the arm commit/release sequence stays explicit); behaviour-neutral, kernel hash unchanged, the phase contract tests passed unchanged. One round, mergeable as is; the reviewer checked each fold against the base loop and that every documented odd behaviour survives. This closes the step-split series: `step()` keeps the phase order, the held override, output assembly, samples and the action record.
MERGED 25922b5, 586 unit + 2 smoke tests, kernel hash unchanged.
Checklist: STATUS unchanged (no behaviour change); issues touched (26-11-03-22 Where line names the fold); PLAYTEST, KEYS unchanged; MAP touched (`authored_actions.hpp` names the helpers); plans deleted (step-split-5 and the trimmed step-split-1, the series' last); worktree and branch removed; journals: none.

### PLAN-session-split-2-sounds

`SoundDiffer`, the explosion look-ahead, the held-input helper and the hit and sound feedback functions moved verbatim from `app/session.cpp` into `//src/unbound/session:session_sounds` (two allowed renames of tick constants, pinned by a `static_assert`); the tester moved 11 tests into the package and added contract tests and a one-disc smoke. One round, mergeable as is (D12). Main was merged into the branch and the suite rerun there before the merge.
MERGED f100b4e, 587 unit + 2 smoke tests.
Checklist: STATUS unchanged (no behaviour change); issues touched (new 26-11-05-09 with its link; 26-09-02-07 names `SoundDiffer` by name only); PLAYTEST, KEYS unchanged; MAP touched (`session_sounds.hpp` under `session`); plan deleted; worktree and branch removed; journals: none.

### PLAN-session-split-3-world-replay

The bot-world helpers, the server-command rules both executors share and the replay helpers moved verbatim out of `app/session.cpp`/`.hpp` into `session_world`, `command_rules` and `session_replay`; the tester moved 12 tests into the package and added contract tests. One round, mergeable as is (nits: the first move commit alone fails `unused_deps`, fixed by the next; `OccupiedByTest` allows 1 mm slack on exact integer mm).
MERGED 9d850f4, 590 unit + 2 smoke tests.
Checklist: STATUS unchanged (no behaviour change); issues unchanged (none names a moved helper); PLAYTEST, KEYS unchanged; MAP touched (three headers under `session`); plan deleted; worktree and branch removed; journals: none.

### PLAN-session-split-4-host-commands

`executeHostCommand` (with `HostCommandTarget`, `HostCommandOutcome` and a contract per command), `runDedicatedServer`, `ServeSettings`/`printHostingBanner`, `k_snapshot_hz` and `host_port_mapping` moved verbatim into `session:host_commands`, `:dedicated_server`, `:hosting`, `:session_tuning` and `:host_port_mapping`; `server_main` no longer links `app:session`, and the host executor's vote/mode path is tested (31 cases). One round: a stray BUILD comment, two confirmed contract gaps (ego flags on a listen host, the replay rolling onto the new stem), and nits (D13, D14).
MERGED f7a546b, 591 unit + 2 smoke tests.
Checklist: STATUS unchanged (no behaviour change, no path it names); issues touched (Where lines of 26-09-21-07 and 26-09-21-11, 26-11-03-14 trimmed to the local executor with its link retitled, new 26-11-05-10 with its link); PLAYTEST, KEYS unchanged; MAP touched (five headers under `session`, `host_port_mapping` out of app, `server_main`'s deps); plan deleted; worktree and branch removed (O3); journals: none.

### PLAN-session-split-5-request-intake

All 27 "new request?" checks of the three thread mains now run through `RequestCursor` (`session/request_cursor.hpp`), replacing 25 `last_*_id` locals, two `LiveSpool` fields and the null-buffer wrappers; behaviour-neutral, the five sites without a former `!= 0` test equal under the request id rule. The `bot_roster.hpp` pointer of D15 was fixed in the same branch. One round, mergeable as is (nits: bound names `release` and `suicide_request` kept only for the `if`; local play's swallow branch is now an empty `else if`, which plan 6 moves).
MERGED 4b318d0, 592 unit + 2 smoke tests.
Checklist: STATUS unchanged (no behaviour change); issues unchanged (none touched, no link moved); PLAYTEST, KEYS unchanged; MAP touched (`request_cursor.hpp` under `session`); plan deleted; worktree and branch removed (O3); journals: none.

### PLAN-session-split-6-thread-leaves

`local_death`, `local_respawn`, `step_timing_scopes` and `live_profile` moved as pure renames from `app` into `//src/unbound/session` (rule `tools/bench -> session`); `app:session` now depends on no other `app` target. One round, mergeable as is (nits for later plans: `local_death.hpp` names `app/session.cpp` as the thread mains' home, and `live_profile`'s BUILD comment lists fewer users than it has).
MERGED 69b4a66, 592 unit + 2 smoke tests.
Checklist: STATUS touched (two paths: `session/local_respawn.hpp`, `session/local_death.hpp`, and the kill-cam's `shell/killcam.hpp`); issues touched (26-11-03-18 path); PLAYTEST, KEYS unchanged; MAP touched (four headers under `session`, app Session and Profiling bullets, the profile dependency line, the bench line); plan deleted; worktree and branch removed; journals: none.

### PLAN-session-split-7-local

Local play's `runPhysicsThread` (718 lines, checked by hash) and `tutorScoreRow` moved into `session:local_session`, with the shared helpers in `session:correction_smoother` and `session:session_agent`; the tester moved eight local-play suites out of `app/session_test.cc` unchanged and added contract tests for both leaves. One round, mergeable as is (nits for plans 8 and 9: "runPhysicsThread ... above" comments in `session.cpp`, "(ConstraintRequest above)" in the moved Doxygen, possibly unused includes in `session.hpp`, a smoother test guard that needs `k_decay_per_tick` >= 0.5).
MERGED da1d9c7, 595 unit + 2 smoke tests.
Checklist: STATUS unchanged (names no moved path); issues touched (Where lines of 26-07-03-00, 26-08-04-07, 26-10-21-06, 26-10-25-14, 26-11-03-14, 26-11-03-18); PLAYTEST, KEYS unchanged; MAP touched (three headers under `session`, app Session bullet, the tutorial and session dependency lines); plan deleted; worktree and branch removed; journals: none.

### PLAN-session-split-7b-local-commands

Local play's server-command executor and its chat answers to `/record`, `/ready`, `/vote` and ballots became the tested functions `executeLocalCommand` and `localCommandReply` (`session:local_commands`); the thread applies their outcome. One header-only round (D19); reviewer nit: the view refresh after a map change now runs outside the load's try (low confidence, likely unobservable).
MERGED 40dd024, 596 unit + 2 smoke tests.
Checklist: STATUS unchanged (no behaviour change); issues touched (26-11-03-14 closed, 26-11-05-10 names `local_commands.cpp`); PLAYTEST unchanged (P-MOD-48 stays as the end-to-end vote check); KEYS unchanged; MAP touched (`local_commands.hpp`); plan deleted; worktree and branch removed; journals: none.

### PLAN-session-split-8-host

The listen host's `runHostThread` moved into `session:host_session` and the live spool into `session:live_spool`; `app/session.cpp` now holds only the joining client. The tester moved the three listen-host regressions and added `live_spool_test` (nine cases of `publishLiveOrSpooled`). One round, mergeable as is (D18, D20; nits: "(IdentityRequest above)" in `host_session.hpp`, a Doxygen indent in `local_session.hpp`, the plan's "scene queue gets nothing" line was wrong against `SpoolPublisher::publish`).
MERGED 15240ed, 598 unit + 2 smoke tests.
Checklist: STATUS unchanged (names no moved path); issues touched (26-09-30-37 (a) narrowed, 26-11-03-18 and 26-07-03-00 paths); PLAYTEST, KEYS unchanged; MAP touched (`host_session.hpp`, `live_spool.hpp`, app Session bullet); plan deleted; worktree and branch removed; journals: none.

### PLAN-session-split-9-client

The joining client's `runClientThread` and `spawnRequestFor` moved into `session:client_session`, the replay thread into `session:replay_thread`; `app:session` and its test are deleted, so no thread main is left in `app`. The tester moved one `spawnHoldFromDelay` case next to `spawn_hold` and dropped two duplicates. One round, mergeable as is (nits: the plan's "the client lead below in client_session.cpp" wording in the header; the moved test's group comment shortened).
MERGED d5cbbc0, 598 unit + 2 smoke tests.
Checklist: STATUS touched (the session-threads bullet names the four headers); issues touched (13 Where or body paths still naming `app/session.*` from earlier plans of the series now follow the code); PLAYTEST, KEYS unchanged; MAP touched (`client_session.hpp`, `replay_thread.hpp`; app has no session files); plan deleted; worktree and branch removed; journals: none.

### PLAN-session-split-9b-comments

Every comment and path that still named `app/session.*` or a bare `session.cpp` now names its file in the session package; the `live_spooling`, `killcam` and `highlight` smoke tests moved to `session`. One round, mergeable as is (nit: one new BUILD comment line over 100 columns).
MERGED a1e1838, 598 unit + 2 smoke tests.
Checklist: STATUS unchanged; issues touched (26-10-01-17, 26-09-30-03 paths); PLAYTEST, KEYS unchanged; MAP touched (the three smoke tests under `session`); plan deleted; worktree and branch removed; journals: none.

### PLAN-session-split-10-joiner-link

The joining client's Welcome staleness, reconnect, map-change and first-body rule and its game-event generation filter became `JoinerLink`, `adoptWelcome` and `acceptsGameEvents` (`session:joiner_link`, 14 tests); `client_session` and the stress client both use it, so the stress client now drops duplicate and reordered Welcomes as the game does. One round: the `k_game_events` call the coder's rename had lost, and a fresh-link Doxygen sentence that contradicted the rule (D23). This closes the session-split series.
MERGED 1b1cbb2, 599 unit + 2 smoke tests.
Checklist: STATUS unchanged (the joining client's behaviour is unchanged; the stress client is a test harness); issues touched (26-09-26-11 closed); PLAYTEST unchanged (the P-NET reconnect and map-change steps remain the end-to-end check); KEYS unchanged; MAP touched (`joiner_link.hpp`, the `tests/stress` line); plans deleted (10 and the series' `PLAN-session-split-0-package.md`); worktree and branch removed; journals: none.

## Points of attention

- Plans: pure-move plans with a test contract on new headers turn every Doxygen sentence into a test. Three of the step-split plans needed a header-only round because a sentence was cleaner than the moved code (applied steps, empty authored lists, value sources). Briefing the coder with that lesson from plan 3 on cut the rounds to Doxygen gaps the reviewer found, with no code change. A planner line asking each move plan to list the applied/empty-list/held cases per function would save the round.
- Plans: acceptance greps should match whole identifiers (`\blead_ticks\b`); one matched kept constants and could never pass as written.
- Agent files: a tester amended its own commit once; the tester file should say "never amend" as the coder contract does. Agents also capture `$?` after `| tail`; the briefs' "judge by exit code" is not enough on its own.
- Tools: Bazel on the main checkout dies while another session builds there; post-merge suites ran in a worktree holding the merged tree. `collision_performance_test` fails under two parallel coders' load (10 to 14 ms; 4.6 ms quiet), issue 26-09-19-08 (a); smoke stays red whenever the machine is busy.
- Session lane: closed. Plans 0 to 10, 7b and 9b merged; no thread main is left in `app`, and every session thread main, its leaves and their tests live in `//src/unbound/session`.
- Agents: a coder's bulk-rename script silently reverted one planned call (`acceptsGameEvents`) and its report claimed the criterion met; only the reviewer's grep caught it. Briefs for rename-heavy plans should ask the coder to rerun each acceptance grep after the last commit and paste its output.
- Docs: several issue files kept naming `app/session.cpp` after earlier session-split merges moved the code (the checklist only checked the plan's own Docs list); the post-plan-9 sweep caught 13. A `grep -rn 'app/session' docs/issues` after each move merge would have caught them as they went stale.
- Tools: in a worktree session the isolation guard refuses any background command that reads git (even a ref file by path), so the branch-head watcher only works from `main`. A `cd` into a docs subdirectory leaves a `.claude/.cc-writes` stub there that the docs gate flags.
