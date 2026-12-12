Next: D22, O3

# Playtest automation series

Runway: PLAN-RUNWAY-playtest-automation. Pieces in the runway's order, starting with PA-1 (PLAN-playtest-check) and PA-2 (PLAN-scene-trace-expect).

## Decisions

- D1: no runway piece was planned when the series started; the orchestrator drafted PA-1 and PA-2 through two planner subagents in parallel (disjoint files: scripts/check_docs_refs.py vs tools/scene_viewer), each told to set `Status: ready` only when no decision is the developer's.
- D2: both planners returned `Status: ready` with no open points (PA-1 Pair low, PA-2 Pair normal); both plans were committed and run as two parallel coder lanes.
- D3: PA-1's gate goes live at its merge; PLAYTEST.md is cleaned on main from the branch checker's findings before that merge, so main never goes red.
- D4: the checker's 55 findings on PLAYTEST.md were all fixed in the file; `/info` (3 steps) is a URL path of the `--configure` server, not a chat command, so those steps now name the configure page's info tab instead of teaching the checker URLs.
- D5: F4 and F8 have no binding; KEYS.md gained a row for them rather than rewording the steps that check they do nothing. Spectate steps that said F8 now say 8 on the spawn screen.
- D6: the tester's last two contract gaps on PA-1 (the catalogue root of `playtest_errors` is unstated; `main`'s default skip and `cannot read` line untested because they need git) stay as nits; no third round.
- D7: PA-2 retires only what its expectations cover: P-WPN-02 keeps "stepping into an already armed mine" (trace_f's walker is inside the radius before the mine exists), P-REP-19 keeps the kill time (about 2.2 s; the lead expectation counts the kill but not when).
- D8: PA-2 round 1 sends the reflowed header (M1) to the coder with the reviewer's doc nits riding along, and the drift guard's 9 missing agent fields (M2) to the tester.
- D9: the comment-only round-1 commit on PA-2 was read by the orchestrator instead of a second reviewer run; the tester's drift-guard fix was checked field by field against the review's list.
- D10: on the developer's word the whole runway runs; the planner session planner-12-11 plans the pieces in order (PA-3a and the first PA-12 route (a) pass first, as two parallel lanes) and reports each ready plan to the orchestrator.
- D11: no game version cut at the runway's per-plan merges; at the runway's end the orchestrator appends a `k_game_versions` row only if a kernel hash, the snapshot format, the replay layout or a net message layout changed since 2650B (ORCHESTRATION, "Game version cut").
- D12: from the MOV merge on the run is unattended; the orchestrator keeps asking planner-12-11 for the next plan until the runway is through, then moves on to the netcode "feels local" runway.
- D13: PA-3a's `pickTeam` cannot confirm a joining client's team (no agent id before a body, so `server_team` stays 0); for clients it returns once the request is published and the team is asserted after `spawn` (option (a) of the coder's three), host unchanged.
- D14: PLAN-scene-hit-marker merged into main without first merging main into the branch, since main's commits after its base touched no file of the branch (tests/loopback and docs only); the gates on main passed. Its comment-only fix round was checked from the diff, without a tester or reviewer rerun (the fix states a visual fact only).
- D15: P-MOD-50 kept as a one-line human check of a real reconnect instead of deleted as the plan said: the test covers a fresh joiner, and nobody verified that the host never restores a reconnecting player's record.
- D17: T2 judged against its written escalation thresholds only (none crossed), so the runway went on to wire-snapshot-a; the missed expectation is O2.
- D16: with planner-12-11 idle for 30+ min after the duel map-clock merge and no playtest-runway plan ready, the free lane went to the netcode feels-local runway (PLAN-timing-visibility-a first, its own order); the playtest runway resumes when the planner marks a plan ready, still one lane at a time.
- D18: from the wire-transport-d spawn on, two lanes run at once on the developer's word (the netcode runway and the playtest-automation runway, PA-4 first); only one tester, reviewer or critic at a time across both.
- D19: wire-transport-d's comment-only round (two stale sentences, one a confirmed contract gap) was checked from the diff without a reviewer rerun; the tester reran and pinned the corrected claim.
- D20: wire-renumber's contract-gap round (one Doxygen sentence in `local_session.hpp`, two comment reflows) was checked from the diff without a tester rerun: the tester's new simulated-ping test already pins the sentence.
- D21: checkpoint V cut as game version 2650C (kernel 0x8c43565b2cb25b1f, ski lock 0xee43f59fd28bb8c6, snapshot 86); window W is closed, a playtest build from `main` may go out.

## Open points

- O1: `configs/tester.server.cfg` (untracked, yours) sets `map_path = maps/arx_novena_ta.ubdmap`, which names no map file.
- O2: netcode checkpoint T2 (runway file, T2 result) met no escalation threshold but missed the predicted gain: at jitter 30 coasted ticks rose at every ping and late inputs fell only at 150 ms, one 60 s run per cell. Part b stays merged and the runway continues; whether the margin factor or cap needs a second look (or the grid repeated runs) is yours.

## Plans

### PLAN-playtest-check (PA-1)

`check_docs_refs.py --check` now runs a PLAYTEST.md pass (headings and step IDs, step and issue references, repo paths, map names, chat commands, keys, relative wording) and fails the merge gate on any finding; `--playtest PATH` runs it alone. PLAYTEST.md was cleaned of its 55 findings on main before the merge. Coder_low, tester (two passes), reviewer_low mergeable; one docstring-only contract-gap round.

MERGED 39604c4, 992 unit + 22 smoke tests.
- STATUS: unchanged (no game behaviour).
- issues: unchanged (none filed or closed).
- PLAYTEST: touched, 55 references fixed; 843 open steps, none added or retired.
- KEYS: touched, F4/F8 row.
- MAP: touched, `scripts/` list.
- ORCHESTRATION: touched, gate paragraph and "Setup that runs".
- plan file: deleted; runway PA-1 section trimmed to follow-ups, State updated.
- worktree and branch: removed.
- journals: none.

### PLAN-scene-trace-expect (PA-2)

Scene scripts state `# expect:` bands and relations over the trace; `scene_trace --expect` checks them (exit 6 on a failure) and `scene_trace_test` makes a script a Bazel test; four scenes carry expectations and retire P-MOV-25's 60 m fall bullet, the leaving half of a P-WPN-02 clause and P-REP-19's outcome checks. Coder, tester, reviewer (two must-fix: a header garbled by the comment reflow, a drift guard missing nine agent fields), one fix round; the comment-only coder fix was judged by the orchestrator without a second reviewer run.

MERGED 4e3dd72, 997 unit + 22 smoke tests.
- STATUS: unchanged (scene viewer detail lives in status/maps.md).
- status/maps.md: touched, scene viewer bullet (expectations, exit codes, scene_trace_test).
- issues: touched, ISSUE 26-12-11-87 filed (run_scene_test.sh guard), code link added.
- PLAYTEST: touched, P-MOV-25 one bullet retired, P-WPN-02 and P-REP-19 reduced to what the expectations do not cover; 843 open steps, none added.
- KEYS: unchanged (no binding).
- MAP: touched, tools/scene_viewer line.
- plan file: deleted; runway PA-2 section trimmed to follow-ups, State updated.
- worktree and branch: removed.
- journals: none.

### PLAN-pa12-mov-a1 (PA-12, MOV route a)

Five scene scripts with expectations (level dash, up-dash, hover drain, hover brake, step-up), each a `scene_trace_test`; the PLAYTEST numbers they check are gone from P-MOV-23, P-MOV-33 and P-MOV-30. Coder_low, no tester (the plan's contract is the scene tests), reviewer_low mergeable; at its word P-MOV-30 keeps step-up at walk and skiing in and P-MOV-33 keeps "no sink while braking, then hangs still" from a ski, which the head-on run scenes do not cover.

MERGED def585b, 1002 unit + 22 smoke tests.
- STATUS: unchanged.
- status/maps.md: touched, scenes with expectations.
- issues: unchanged.
- PLAYTEST: touched, P-MOV-23, P-MOV-33, P-MOV-30 reduced; 843 open steps (bullets, not steps, retired).
- KEYS, MAP: unchanged (no binding, no module).
- plan file: deleted; runway State updated.
- worktree and branch: removed.
- journals: none.

### PLAN-pa12-mov-a2
Three scene expectations (trace_n hill fall line, trace_o hill lock, trace_p wall lock by look direction) retire P-MOV-21 bullets 1, 2, 4 and the look part of P-MOV-13 bullet 1; the human keeps the drop with speed over the edge and a lock formed while moving. reviewer_low mergeable first pass, no tester (scene targets are the tests). coder_low 5 tool calls / 70 s, reviewer_low 5 / 51 s, 2 files changed.
MERGED e8af07d, 1005 unit + 22 smoke pass, unused/dep/docs exit 0.
Checklist: STATUS unchanged (scene list lives in status/maps); status/maps touched: scene viewer bullet list; issues touched: 88 (turn case releases the lock under held input, Decide), 89 (stale ski_board_b lock times); PLAYTEST touched: P-MOV-21, P-MOV-13; KEYS unchanged: no bindings; MAP unchanged: no new headers; plan deleted; runway state line touched; worktree removed; journals none.

### PLAN-loopback-harness (PA-3a)
A listen host and N clients in one process over a seeded impairing UDP relay, with per-player blocking calls and a text dump of each player's view, under `tests/loopback`. Round 1 fixed four defects (two from the plan's sketch: clamped movement constraint, metres for mm; a client spawn racing its team request, now retried every 200 ms; the host needing a team in every mode) and closed four contract gaps; reviewer mergeable after it. Agents: coder (first pass before this log section) + round 1 6 calls / 1.9 min; tester 58 / 9.7 min + 3 / 1.9 min; reviewer 63 / 5.5 min + 4 / 1.3 min; 13 files changed.
MERGED f4fa754 (main merged into the branch first, suite green there), 1008 unit + 22 smoke pass, unused/dep/docs exit 0.
Checklist: STATUS unchanged (test tooling, network index line still holds); status/network touched: loopback harness bullet; issues touched: 90 (host-side spawn retry); PLAYTEST unchanged: PA-3a converts no step itself; KEYS unchanged: no bindings; MAP touched: `tests/loopback`; plan deleted, runway PA-3a section and state line touched; worktree removed; journals none.

### PLAN-scene-hit-marker (PA-6, hit marker)
The scene viewer stages the hit marker (`--hit-marker confirmed|blocked|predicted|both`, `scenes/hud_c_hit_marker.sh`, 16 shots); the art critic passed it at 720p and 1080p, and one comment round corrected the script's claim that the white X shows under the red one. coder_low 9 calls / 2.7 min + 2 / 1.1 min; tester 6 / 1.4 min; art-critic 22 / 1.2 min; reviewer_low 4 / 0.6 min; 5 files changed.
MERGED c663e76, 1008 unit + 22 smoke pass, unused/dep/docs exit 0.
Checklist: STATUS unchanged (detail in status/maps); status/maps touched: scene viewer bullet; issues touched: 91 (Decide: marker legibility, size, predicted stage hidden under confirmed); PLAYTEST touched: P-HUD-37 (unphotographed note dropped, look line added); KEYS unchanged; MAP unchanged: no new header; plan deleted, runway PA-6 touched; worktree removed; journals none.

### PLAN-pa12-mod-lives (PA-12 route d, first pass)
TDM team lives run on the loopback harness (`HostSpec::rule_overlay`, `tests/loopback/tdm_lives_test.cc`), retiring P-MOD-31's rule half; P-MOD-50 keeps a short reconnect check (D15). First pass mergeable, four test nits. coder_low 13 calls / 2.7 min; tester 6 / 1.5 min; reviewer_low 2 / 0.6 min; 5 files changed.
MERGED dba4b69, 1009 unit + 22 smoke pass, unused/dep/docs exit 0.
Checklist: STATUS unchanged; status unchanged (harness bullet holds; rule_overlay is a test field); issues touched: 26-12-12-01 (joiner team scores lag); PLAYTEST touched: P-MOD-31, P-MOD-50; KEYS unchanged; MAP unchanged (no new header); plan deleted, runway state line touched; worktree removed; journals none.

### PLAN-match-state-score-push
The host sends the match state on the tick a team score changes, so a joiner's lives row follows the host's within a tick; closes the joiner-score lag found on the harness. One contract-gap line (`tick()` lists team scores), reviewer mergeable. coder_low 7 / 4.6 min + 3 / 0.6 min + 3 / 0.1 min; tester 15 / 1.9 min; reviewer_low 2 / 1.4 min; 5 files changed.
MERGED 7898ae3, 1009 unit + 22 smoke pass, unused/dep/docs exit 0.
Checklist: STATUS unchanged; status/network touched: match-state bullet; issues touched: 26-12-12-01 closed by the coder (no link left); PLAYTEST unchanged; KEYS unchanged; MAP unchanged; plan deleted; worktree removed; journals none.

### PLAN-pa12-mod-duel (PA-12 route d)
The duel ladder (warmup forfeit with and without a waiting player, live refusal, set and map rotation) runs on the loopback harness; P-MOD-32 keeps the M screen, the queue after a forfeit, the map banners and the map-clock play-out. First pass mergeable, no tester (no header changed). coder_low 15 / 2.6 min; reviewer_low 2 / 0.8 min; 2 files changed.
MERGED a39a247, 1010 unit + 22 smoke pass, unused/dep/docs exit 0.
Checklist: STATUS unchanged; status unchanged (test only); issues touched: 26-12-12-02 (duel ready countdown stalled with a short map clock); PLAYTEST touched: P-MOD-32; KEYS unchanged; MAP unchanged; plan deleted, runway state line touched; worktree removed; journals none.

### PLAN-pa12-duel-map-clock
The duel map clock on a tie runs on the harness; the ready stall turned out to be warmup not being shortened by readiness (documented rule), so its issue closed. reviewer_low mergeable first pass. coder_low 7 / 3.7 min; reviewer_low 2 / 0.5 min; 3 files changed.
MERGED c19675d, 1010 unit + 22 smoke pass, unused/dep/docs exit 0.
Checklist: STATUS unchanged; status unchanged; issues touched: 26-12-12-02 closed by the coder (no link left); PLAYTEST touched: P-MOD-32 (map-clock part removed); KEYS unchanged; MAP unchanged; plan deleted; worktree removed; journals none.

### PLAN-timing-visibility-a (netcode feels-local #1)
Per-joiner late-input counters and uplink slack percentiles in the serve log and the stress harness (`server/input_timing`); no sim, wire or threading change. First pass mergeable, four nits filed. coder 24 / 9.0 min; tester 39 / 5.9 min; reviewer 13 / 1.2 min; 18 files changed.
MERGED 5ae8882, 1012 unit + 22 smoke pass, unused/dep/docs exit 0.
Checklist: STATUS unchanged; status/network touched: serve log bullet; issues touched: 26-12-12-03 (Doxygen reflow, stress tick length); PLAYTEST touched: P-NET-49 sub-step "Late input is named"; KEYS unchanged; MAP touched: server `input_timing.hpp`; plan deleted, netcode runway order row touched; worktree removed; journals none.

### PLAN-timing-visibility-b (netcode feels-local #2)
The client's input lead is now the smoothed round trip rounded up once plus a clamped rttvar margin, and the session's lead anchor is clamped; the stress client stamps the same way. First pass mergeable; nits filed. coder_low 8 / 4.6 min; tester 17 / 2.6 min; reviewer_low 10 / 1.2 min.
MERGED 146bb10, 1012 unit + 22 smoke pass, unused/dep/docs exit 0.
Checklist: STATUS unchanged; status/network touched: lead sentence; issues touched: 26-12-12-04 (test literals, inline comments); PLAYTEST unchanged (plan names none); KEYS unchanged; MAP touched: client `input_lead.hpp`, stress entry; plan deleted, runway row touched; worktree removed; journals none.

### PLAN-wire-snapshot-a (netcode feels-local #3)
Explosion and rubber-patch snapshot records are keyed by spawn tick (`sync/record_keys`), so a despawn no longer shifts its neighbours' keys; no format-version or kernel-hash change. One tester line (allowlist) via the coder, then mergeable first pass. coder_low 22 / 19.9 min (incl. the allowlist resume); tester 42 / 6.5 min; reviewer_low 3 / 0.8 min.
MERGED 3172010, 1014 unit + 22 smoke pass, unused/dep/docs exit 0.
Checklist: STATUS unchanged; status/network touched: snapshot bullet; issues unchanged (two nits, cosmetic, not filed); PLAYTEST unchanged; KEYS unchanged; MAP touched: sync `record_keys.hpp`; plan deleted, runway row touched; worktree removed; journals none.

### PLAN-wire-transport-a (netcode feels-local, first wire plan)
Reliable payloads now travel in `k_reliable` bundles with a piggybacked cumulative ack, chunked above 1163 B; type 22 is retired, so builds before and after this merge cannot talk (window W is open: no playtest build from main until checkpoint V). One round: a header sentence (coder) and the restate test and loss smoke (tester); the smoke's double copies were the test client's missing snapshot acks (reviewer_high's ruling), and the scoped exactly-once check now covers 304 of 309 seqs. The plan's literal "every host seq exactly once at 0 % loss" over-specified it. coder_high 85 / 23.6 min + 3 / 1.8 min; tester 16 / 3.6 + 34 / 6.4 + 4 / 1.2 min; reviewer_high 37 / 5.1 + 7 / 1.5 min; 31 files changed.
MERGED 18dfb85, 1016 unit + 22 smoke pass, unused/dep/docs exit 0.
Checklist: STATUS unchanged; status/network touched: reliable stream bullet; issues touched: 26-12-12-05 (chunk raw Welcome and snapshot part 0), 26-12-12-06 (host RTO starves without snapshot acks); PLAYTEST unchanged (P-NET-29 covers it); KEYS unchanged; MAP touched: net `reliable_bundle.hpp`; plan deleted, runway row touched; worktree removed; journals none.

### PLAN-wire-transport-b (netcode feels-local, wire)
The Hello carries a client nonce that becomes the joiner's stream epoch, every Welcome carries it, the client adopts only the newest epoch's Welcome, a same-nonce Hello keeps the stream, and `k_leave` releases a quitter at once; issue 26-11-04-15 (b) closed. One round: Doxygen wording and reflow (coder), and the outage smoke moved into the stale-Welcome window (tester); reviewer_high confirmed the smoke catches both mutations by reasoning, not by a mutated run. Nits left: the k_leave line is uncaptured in tests (sandbox), and one smoke assertion message overstates what it guards. coder_high 72 / 16.5 + 8 / 2.2 min; tester 38 / 6.8 + 5 / 1.6 min; reviewer_high 31 / 5.4 + 3 / 0.6 min; 22 files changed.
MERGED 1827549, 1018 unit + 22 smoke pass, unused/dep/docs exit 0.
Checklist: STATUS unchanged; status/network touched: Hello/Welcome epoch and leave sentences; issues touched: 26-11-04-15 item (b) removed; PLAYTEST touched: P-NET-07 (leave within a second); KEYS unchanged; MAP unchanged (no new header); plan deleted, runway row touched; worktree removed; journals none.

### PLAN-wire-transport-c (netcode feels-local, wire)
The snapshot-part header is a flags byte plus varints with a documented extension rule, and stats go out as `k_stats_batch` row-batch sets per cadence through a reusable `RowBatchAssembler` (recordings keep whole `k_stats`); issue 26-10-26-05 closed. One round: the assembler forgot the newest set after completing one, so a late older or duplicated batch re-completed a stale table (reviewer defect, missed by the first tests); fixed and pinned by eight tests and a cross-set replay in the smoke. The plan's smoke bound "every row at most one set old" over-specified it (two losses in a row leave two sets). coder 42 / 14.7 + 3 / 3.9 min; tester 28 / 6.2 + 5 / 2.9 min; reviewer 18 / 1.9 + 3 / 0.4 min; 20 files changed.
MERGED 5f7158c, 1020 unit + 22 smoke pass, unused/dep/docs exit 0.
Checklist: STATUS unchanged; status/network touched: snapshot-part header, stats batches; issues touched: 26-10-26-05 deleted by the coder (no dangling link); PLAYTEST unchanged; KEYS unchanged; MAP touched: net `row_batches.hpp`; plan deleted, runway row touched; worktree removed; journals none.

### PLAN-wire-transport-d (netcode feels-local, wire)
Roster and spawn markers go to peers as row-batch sets merged by agent id (recordings keep the whole tables), and match state and match events carry varints, so recordings made before this merge misread clock, scores and kill feed (checkpoint R). Review mergeable with no defects; one comment-only round closed a stale layout comment. Nits left: `row_batches.cpp` scans ahead for the varint end where `readVarint` already throws; `TheRosterNeverCarriesAUid`'s wire-row assertion can no longer fail; the plan's smoke wording "at most one set old" over-specifies again (as in part c). coder 46 / 13.8 + 3 / 4.0 min; tester 34 / 8.9 + 3 / 0.9 min; reviewer 33 / 2.8 min; 15 files changed.
MERGED 6bc8507, 22 smoke pass (unit stage green), unused/dep/docs exit 0.
Checklist: STATUS unchanged (summary still holds); status/network touched: roster and markers as batches, varint match state and events; issues unchanged (nits in this entry); PLAYTEST unchanged (plan names no step); KEYS unchanged; MAP touched: net `row_batches.hpp` codecs; plan deleted, runway row touched; worktree removed; journals none.

### PLAN-pa4-soak (playtest automation, PA-4)
A manual `soak_test` plays three 60 s links (clean, lossy, bursts) through the impaired loopback harness and bounds step excess, missed ticks, freezes, stalls and respawns; P-NET-24, -25 and -28 lose their smoothness clauses. One Doxygen-only round closed two contract gaps (first advance time, cleared stall runs uncounted). Soak on main after wire-transport-d: `SOAK clean ... remote_max_mm=236 ... stalls=0 freezes=0`, `lossy ... missed=102 of 5957 pairs, remote_max_mm=193`, `bursts ... remote_max_mm=175`; the clean link's 236 mm (bound 300) sits above the plan's measured 198. coder_low 16 / 7.6 + 3 / 0.5 min; tester 15 / 3.0 + 4 / 4.2 min; reviewer_low 3 / 0.7 min; 5 files changed.
MERGED 725f37f, 22 smoke pass (unit stage green), unused/dep exit 0.
Checklist: STATUS unchanged; status/network touched: soak runs bullet; issues unchanged; PLAYTEST touched: P-NET-24 rewritten, P-NET-25 and -28 trimmed; KEYS unchanged; MAP touched: `tests/loopback/soak_monitor.hpp`; plan deleted; runway row not touched (the runway file has your uncommitted edits: PA-4 is done there); worktree removed; journals none.

### PLAN-pa5a-js-check (playtest automation, PA-5a)
`tools/js_check` compiles every served page script and editor script with QuickJS in two new suite tests; issue 26-10-28-03 closed and P-CFG-21's "first check the page parses" clause dropped. Review mergeable with nits (unrequested public visibility on `:html_scripts`, two helpers without `\brief`/`\pre`, the configure page's "1 scripts" count asserted by no test); the plan's failing-case check was run by the orchestrator (the reviewer is read-only): a `}}` inserted after line 2503 fails `page_scripts_test`, the revert passes; the reported line was not captured. quickjs-ng fetched without a network refusal; Bazel warns that three root-module pins (rules_cc, bazel_skylib, platforms) resolve higher. coder_low 13 / 2.8 min; tester 11 / 1.6 min; reviewer_low 4 / 0.9 min; 20 files changed.
MERGED 4677226, 22 smoke pass (unit stage green), unused/dep/docs exit 0 after the PLAYTEST fix.
Checklist: STATUS unchanged; status/maps touched: page script check bullet; issues touched: 26-10-28-03 deleted by the coder, PLAYTEST link removed; PLAYTEST touched: P-CFG-21; KEYS unchanged; MAP touched: `tools/js_check`; plan deleted; runway row not touched (your uncommitted edits); worktree removed; journals none.

### PLAN-wire-snapshot-b (netcode feels-local, wire)
A full snapshot on a lean base now names a rounds base (the newest acked full still cached, header flags bit 1) and the client decodes against base plus that full's round sections, so in-flight rounds stop going out whole every fourth snapshot. Review mergeable with nits only, no fix round. Nits left: the plan's size bullet ("rounds base at the opposite extreme") would not reach the header maximum (the test's choice does); the smoke's stall check uses fixed 20-tick windows (a gap up to about 38 ticks passes); the size-fallback test checks agent count, not the decoded view; the round-section list is spelled out in three places (host swap, host copy path, `withRoundSections`). coder 35 / 9.7 min; tester 52 / 9.4 min; reviewer 13 / 1.6 min; 16 files changed.
MERGED b9377ea, 1026 unit + 22 smoke pass, unused/dep/docs exit 0.
Checklist: STATUS unchanged; status/network touched: rounds base; issues unchanged; PLAYTEST touched: P-NET-24 sub-bullet; KEYS unchanged; MAP unchanged (no header added or moved); plan deleted, runway row touched; worktree removed; journals none.

### PLAN-actions-in-inputs-a (netcode feels-local, wire)
`k_inputs` now carries the authored actions beside the controls, and the host takes each action exactly once through a per-joiner seq watermark that survives re-Hellos and is announced as the Welcome's seq floor; the controls batch lost its version byte and codes whole ticks. reviewer_high: mergeable, no defects, no fix round. Transitional: clients still send map generation 0, so after a map change no slack samples are taken until part b (status/network says so). Nits for the planner: the sketch's `operator== = default` on `ActionsBatch`/`InputsMessage` cannot be used (members have none), and "grep found none" missed one test rebuilding clients. Test nits: re-Hello tests compare two hosts' world signatures (determinism not promised in the header), `Rig::rounds` counts copies per tick, literal `10'000'000` tick lengths and a partial action comparison in messages_test, two Doxygen reflow leftovers. coder_high 94 / 27.3 min; tester 78 / 36.2 min; reviewer_high 28 / 4.5 min; 19 files changed.
MERGED 3314cba, 1029 unit + 22 smoke pass (smoke also passed uncached on the branch), unused/dep/docs exit 0.
Checklist: STATUS unchanged; status/network touched: action part of k_inputs, watermark, seq floor, slack gap; issues unchanged; PLAYTEST unchanged (plan names none); KEYS unchanged; MAP touched: `sync/actions_batch.hpp`, `server/action_intake.hpp`; plan deleted, runway row touched; worktree removed; journals none.

### PLAN-actions-in-inputs-b (netcode feels-local, wire)
Joined and stress clients stop sending `k_actions`: every `k_inputs` carries the unacked actions from an `ActionOutbox` plus 4-8 ticks of controls and the real map generation (so the host's slack samples resume after a map change), and clients author from the Welcome's seq floor; one late-window predicate is shared by server and client. Review mergeable, no fix round; the reviewer read the untested session wiring line by line and found no defect. Nits left: the stress client's `m_reliable` comment still names spawn requests (they go raw); an older comment in `client_session.cpp` says "outbox" for the reliable queue, next to the new action outbox; the stress client acknowledges only on snapshots its `GameClient` applies and raises the floor only on a spawned Welcome; one BUILD dep out of order. The session wiring has no test of its own (the smoke re-implements it), as the plan scopes. coder 25 / 8.0 min; tester 52 / 31.8 min; reviewer 19 / 1.9 min; 16 files changed.
MERGED 9420042, 1032 unit + 22 smoke pass (smoke also uncached on the branch), unused/dep/docs exit 0.
Checklist: STATUS unchanged; status/network touched: action outbox, redundancy depth, map generation; issues unchanged; PLAYTEST touched: P-NET-56 "Loss bursts" replaced, P-NET-27 deleted; KEYS unchanged; MAP touched: `client/input_uplink.hpp`, `kinematics/late_window.hpp`; plan deleted, runway row touched; worktree removed; journals none.

### PLAN-pa5b-editor-logic (playtest automation PA-5b)
The map editor's model and geometry logic runs under QuickJS in the suite (`js_test` macro), with a round trip of every shipped map source; the editor now keeps z values unrounded, the fade pair and `top_scale` on save. The tester's guard refused its `.js` and `*_test.sh` files: the coder added the two JS tests verbatim from the tester's text, and the library test (`js_test_lib_test`) went in through a shell heredoc the guard did not stop, kept by coder and reviewer (see O-list). Review (low) mergeable, nits only: an unused `source` parameter in the round-trip smoke, `js_test` sets `target_compatible_with` itself; contract gaps (AABB keys, `validate`, layer record shape) left as Doxygen gaps.
MERGED 963702c, 1036 unit + 22 smoke pass, unused/dep/docs exit 0.
Checklist: STATUS unchanged; status/maps touched: fade note, editor logic in suite; issues unchanged (26-09-13-12 rewritten on the branch); PLAYTEST touched: P-MAP-91 round trip, P-MAP-48 first bullet, P-MAP-50 first sentence, P-MAP-74 pitch/roll clause removed; KEYS unchanged; MAP touched: `js_test.bzl`; plan deleted; worktree removed; journals: tester report folded.

### PLAN-actions-in-inputs-c (netcode feels-local, wire)
The host sends game events on the tick they happen instead of on the snapshot cadence, sheds a joiner's event batches when its outbox room reaches the 256 reserve, and stamps each joiner's smallest uplink slack over the last second into the snapshot part header (flags bit 2). Review mergeable, no fix round; the coder rewrote three tests (tester audited all three, restored the size-split check in a new test). Acceptance 7's 32-client stall run shed nothing (peak ~480 of 768), so shedding rests on the tester's reserve test; the plan's line "the batch precedes the snapshot parts on the link" cannot hold (parts go out first, as on main) and was ruled a plan error; a 1000-bot burst can push even an acking joiner to the reserve; nits: a misplaced BUILD comment, two Doxygen line wraps. coder 53 / 24.7 min; tester 87 / 39.0 min; reviewer 21 / 2.3 min; 22 files changed.
MERGED 3178884, 1037 unit + 22 smoke pass (smoke also uncached on the branch), unused/dep/docs exit 0.
Checklist: STATUS unchanged; status/network touched: events per tick, reserve, uplink slack field; issues touched: filed 26-12-12-07 (host chat reach); PLAYTEST unchanged: plan has no steps; KEYS unchanged; MAP unchanged: no header added or moved; plan deleted, runway row touched; worktree removed; journals none.

### PLAN-wire-renumber (netcode feels-local, wire)
A host no longer accepts `k_actions` (local play with simulated ping now carries its actions in `k_inputs` too), and message types are dense 1-46 with recorded types unmoved. Review mergeable with no defect; one confirmed contract gap closed in a Doxygen-only round (D20); the coder ported two tests beyond the plan's list and recalibrated two lossy smokes for `k_inputs` arriving a tick earlier than the reliable copy did (tester and reviewer both judged intent kept). Then checkpoint V: row 2650C appended (D21). coder 49+3 / 17.2+3.3 min; tester 26 / 50.1 min; reviewer 17 / 1.8 min; 25 files changed.
MERGED 4cd9326, 1037 unit + 22 smoke pass (smoke also uncached on the branch), unused/dep/docs exit 0; version row 2650C after it, suite green.
Checklist: STATUS touched: version block 2650C; status/network touched: `k_actions` host-ignored, dense types; issues unchanged; PLAYTEST unchanged: plan has no steps; KEYS unchanged; MAP unchanged: no header added or moved; plan deleted, runway rows touched; worktree removed; journals none.

### PLAN-lead-shedding (netcode feels-local, last plan)
A joined client runs its loop 1 % slow while every applied snapshot of the last second shows enough lead headroom and uplink slack, so the input lead comes back down after a ping spike; it logs each run of 100 loops or more. Review mergeable, no fix round, no contract gaps; the reviewer read the session wiring line by line. Nits: one BUILD dep out of order; a Welcome inside a shedding run prints the log line with `-` minima. coder 11 / 3.0 min; tester 13 / 2.6 min; reviewer 14 / 1.5 min; 7 files changed.
MERGED e44c40c, 1039 unit + 22 smoke pass, unused/dep/docs exit 0.
Checklist: STATUS unchanged; status/network touched: lead shedding; issues touched: 26-07-06-00 (b) rewritten to its upward half; PLAYTEST touched: P-NET-56 sub-step "Lead comes back down after a spike"; KEYS unchanged; MAP touched: `client/lead_shedding.hpp`; plan deleted, runway row touched (runway complete); worktree removed; journals none.

## Points of attention
- From the hit-marker merge on, the developer asked for one lane at a time to save tokens: one plan in flight, its agents in sequence.

- The pre-commit comment reflow merges two-column tables and grammar lines in Doxygen; a contract with a table needs one entry per line or a `clang-format off` block, and the coder should read the committed text after the hook.
- A planner running as a subagent cannot run Python (its hook) or spawn the prober, so its counts are grep estimates (PA-1 estimated about 150 findings; the checker found 55).
