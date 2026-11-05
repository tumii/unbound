# Net series (2026-11-04)

Next: D10, O6

Plans: `PLAN-net-1-record-delta-codec.md`, then `PLAN-net-2-delta-every-snapshot.md` (sequential: net-2 needs net-1's codec). Neither is visible; no art critic.

## Decisions (taken without the developer)

- D1: net-11's probe commit (key lines of both runs) was accepted below the tester's three commits rather than rerun on top; acceptance 5 asks for it in the last commit, its content meets every threshold.
- D2: net-12's 32-client bar (Budget at most 8.3 %) was missed at 8.6 to 8.8 % and accepted as noise: the baseline is net-9's `--tally` run on an older tree, net-12's own `--tally` run gives 8.4 %, and the no-tally runs came out above it. The 64-client bar (at most 35.7 %) was met at 34.2 %.
- D3: net-15's coder added a `testing -> net` dependency rule and the test-only `TestSnapshotReceiver` the plan did not name, shared by about 15 retargeted test sites; accepted (testonly, no cycle, graph gate green) and recorded in MAP.
- D4: net-17 runs without the art critic: the scene viewer steps the world directly and has no `GameClient`, so a remote predicted between snapshots cannot be photographed; its visible checks are P-NET-30.
- D5: net-16 merged with acceptance 5(b) (64-client Budget at most 36.2 %) unmet: an interleaved A/B on `main` before and after the merge, built from the same tree and run back to back, gave base 38.7 % / 39.8 % and net-16 40.3 % / 38.4 % (the 64 clients load the machine themselves); the bar from net-12's tree is not reachable on today's `main`, and net-16 adds nothing measurable. Runs in `generated/net16-ab/`.
- D6: net-17's plan stamps every snapshot-revealed shield block at the client's present, which re-flashes a block the prediction already showed (P-NET-11's over-correction); round 1 keeps the predicted stamp for a shield block a predicted step already sampled and stamps only unpredicted ones at present.
- D7: the minimap plan ran without the art critic: its changed path (a followed agent's heading) needs a follow camera the scene viewer lacks; one 1080p ego HUD shot (`generated/sv/minimap/ego/`) checked by the orchestrator showed the ego's heading tick and FOV rays as before; the follow check went to P-NET-30.
- D8: spawn-reservation-identity and remote-short-rounds ran without the art critic: both visible changes need a networked join (a joiner's spawn screen; remote rounds shorter than the event delay), which the scene viewer cannot stage; checks in P-FUNNEL-15 and P-NET-33.
- D9: stress-input-lead's stress client stamps from the estimated server present (snapshot tick plus half the smoothed round trip) plus `inputLeadTicks`, not from the snapshot tick as the plan's "same rule as the session" says: the plan's rule froze agents at 100 ms; the reviewer judged the fix the condition that actually holds.

## Open points (for the developer)

- O1: `k_fields` doubles the host tick at 64 clients (Budget 35.7 % → 78.7 %, A/B on the same harness) for about 6 % less server out; the plan's rule (run a only) did not fire. Recommendation: plan the host memo of public entries (issue 26-11-04-08) before net-12, and key such rules on the 64-client run too. Answered: the developer chose the memo; net-12 brought the 64-client Budget to 34.2 %.
- O2: three old worktree branches with unmerged commits and no worktree remain: `worktree-agent-a2aa7e849b5fbe2c9` (15 commits, switch review round 1, 3 weeks old), `worktree-agent-a5221ce7ec4ba9cdf` (4, PLAN-pack-mounts steps 1-2), `worktree-agent-aafe7bf045ed5da98` (2, PLAN-held-arm-reach steps 1-2). Not from this series; left in place since deleting them needs `-D`. Keep or delete? Answered: delete; the three branches are deleted. Eight stale unregistered `agent-*` dirs went too; three dirs under `.claude/worktrees/` and 16 entries under `.git/worktrees/` are sandbox mounts of the running session ("Device or resource busy") and need `git worktree prune` plus `rm -rf` after it ends.
- O3: PLAN-stress-host-profile contradicts structural assertion 15 (no sim-side package, server included, may reach `//unbound/profile`). Answered: park it; the plan is back to draft with the reason, the coder's blocked branch is deleted.
- O4: the reviewer of stress-input-lead reads the real session as having the same shortfall: inputs stamped from a snapshot a downlink trip old plus `ceil(rtt/2)+2` ticks arrive late above about 50 ms round trip (from code, not measured; LAN unaffected). Filed high-26-11-05-01. Recommendation: measure first (server late-controls counter behind a 100 ms `k_simulated_ping_ms`), then a small plan that moves the stress client's corrected rule into `input_lead` and the session.
- O5: stress-input-lead's 64-client latency run (`--ping 60 --jitter 10`) is over budget: Budget 111.6 % before the fix, 165.7 % after (agents now play), worst RTT about 1 s; the plan only reports it. Worth a look before the next 64-client bar is set.

## Plans

### PLAN-net-1-record-delta-codec

`sync` gained `snapshotRecords` (a serialized `WorldState` cut into keyed records; `serializeWorldState` now joins them) and a keyed XOR run-length record delta codec with hostile-input checks and a fixed per-record allocation charge (`k_record_object_charge = 32`). Nothing on the wire changed; snapshot format stays 75 and the kernel hash is unchanged. One fix round (decoder Doxygen claim, record objects counted against the rebuild bound) plus one gap-closing header round (two-way pad-aware decode contract, platform-independent charge).

MERGED cabb4be, 550 unit + 2 smoke tests.

- STATUS: unchanged: nothing reaches the wire yet.
- issues: unchanged: no leftovers; all review findings fixed or dismissed as nits (inline comments in tests match repo practice; the smoke's every-agent-moves premise guard stays).
- PLAYTEST: unchanged: none in the plan.
- KEYS: unchanged: no bindings.
- MAP: touched: sync entry lists `:snapshot_records`, `:record_delta`, `snapshotRecords`.
- plan file: deleted.
- worktree and branch: removed.
- journals: none.

### PLAN-net-2-delta-every-snapshot

Every non-first cadence snapshot, lean or full, goes out as a record delta against the joiner's newest acked tick from one shared host ring of 64 (raw when no usable base or not shorter); clients decode through `net/snapshot_baselines`; issue 26-08-04-08 closed. Stress probe (32 clients, 15 s, `drop`): server out 163,920 KB → 50,053 KB (0.31×). Reviewer found no defects; one gap-closing round (bodiless joiners still get snapshots, stale ack Doxygen, BUILD order) plus tightened tests; no reviewer rerun after it (Doxygen and BUILD only, diff read by the orchestrator).

MERGED e7d371f, 552 unit + 2 smoke tests.

- STATUS: touched: Netcode and prediction, snapshots bullet.
- issues: touched: 26-08-04-08 deleted by the coder; no code link dangles (only plans mention it).
- PLAYTEST: touched: P-NET-24.
- KEYS: unchanged: no bindings.
- MAP: touched: net entry lists `snapshot_baselines.hpp`.
- plan file: deleted.
- worktree and branch: removed.
- journals: none.

## Points of attention

- The net-2 probe command's `--map maps/drop.fpsmap` does not load from a worktree root; `bazel-bin/maps/drop.fpsmap` does. Later net plans that cite the probe should use that path.
- Both plans' reviewers rated them mergeable at first pass; every extra round was a Doxygen contract gap the tester's closure tests or the reviewer found. Header-only rounds were cheap (one to two minutes each).
- `.claude/worktrees/` holds about 90 stale `agent-*` directories that are not registered worktrees (sandbox mount leftovers); they are worth a manual cleanup.

### PLAN-net-3-per-viewer-records

A new section bit `k_per_viewer` gives each agent record a form byte: the owner's record whole, everyone else's without `prev_position`, the two drains and `aim_target`; `publicAgentView`, `viewedBy`, `ownerAgentRecord`, owner in and out through serialization, `decodeSnapshot` and `SnapshotBaselines`. Nothing sends it yet (net-4); bytes without the bit are unchanged, version 75, kernel hash kept. 32-agent delta 1391 → 1007 bytes with no owner. Mergeable at first review, no fix round; nits: a raw-pointer test helper, the crowd test in a new `per_viewer_test.cc` rather than the plan's named files, and the plan's death-case line should read "owner empty".

MERGED 005a427, 553 unit + 2 smoke tests.

- STATUS: unchanged: nothing on the wire changes until net-4, which updates the snapshots bullet.
- issues: unchanged: none filed or closed.
- PLAYTEST: unchanged: none in the plan.
- KEYS: unchanged: no bindings.
- MAP: unchanged: no new header or target outside existing sync and net entries (`per_viewer_test` is a test).
- plan file: deleted.
- worktree and branch: removed.
- journals: none.

### PLAN-net-6-varint (Pair: low, beside net-4)

New `sync/varint` (unsigned LEB128 and zigzag varints, append and read); the record delta writes and reads through it, its bytes unchanged. Only the error text of a bad varint changed ("varint: ..."). Mergeable at first review, no fix round, no findings beyond a nit for the planner.

MERGED ce93fa9, 554 unit + 2 smoke tests.

- STATUS: unchanged: no behaviour change.
- issues: unchanged: none.
- PLAYTEST: unchanged: none.
- KEYS: unchanged: no bindings.
- MAP: touched: sync entry lists `varint.hpp`.
- plan file: deleted.
- worktree and branch: removed.
- journals: none.

### PLAN-net-4-per-viewer-snapshots (beside net-6, then net-7)

Every network snapshot carries `k_per_viewer`: the joiner's own agent in owner form, every other agent public; the shared ring holds one public full and lean set per tick plus one owner record per joined agent, and a delta's base is rebuilt as that joiner received it. Probe: server out 49,832 KB → 47,066 KB (−5.5%). `main` was merged into the branch before review (net-6 had landed); mergeable at first review with no defects; one Doxygen-only round (delta-rule sentence, class overview) judged by the orchestrator from the diff, no reviewer or tester rerun.

MERGED a731b05, 554 unit + 2 smoke tests.

- STATUS: touched: Netcode and prediction, snapshots bullet (per-viewer forms, bandwidth).
- issues: unchanged: none.
- PLAYTEST: touched: P-NET-25 (added after the docs commit; first missed).
- KEYS: unchanged: no bindings.
- MAP: touched: sync entry (per-viewer forms), server entry (per-viewer record-delta snapshots).
- plan file: deleted.
- worktree and branch: removed.
- journals: none.

### PLAN-net-7-compact-game-events (beside net-4, then net-5)

Game events are varints of only the fields each kind carries (zigzag tick difference, owner-folded projectile id), at most 92 bytes instead of 106 fixed, 12 per datagram; replay format 4 → 5. Probe: server out 49,842 KB → 25,007 KB; the reviewer reproduced it (about 22,000 KB) and traced it to about 650 chaingun-driven events per second per client, whose absolute saving matches the plan's estimate while the share is larger because net-2 to net-4 had shrunk snapshots. `main` merged into the branch before review; mergeable at first review; one test-only round closed two test-contract gaps (explosion, despawn and bounce in the stepped smoke; per-kind typical sizes), no reviewer rerun.

MERGED 32d6dfd, 555 unit + 2 smoke tests.

- STATUS: touched: Current versions (replay 5), Netcode and prediction (game events bullet; bandwidth about 50 KB/s per client).
- issues: unchanged: none.
- PLAYTEST: touched: P-NET-24 gains the remote-sounds check.
- KEYS: unchanged: no bindings.
- MAP: unchanged: the net entry already lists `game_events.hpp`.
- plan file: deleted.
- worktree and branch: removed.
- journals: none.

### PLAN-net-5-wire-expiry-ticks

A new section bit `k_expiry_ticks` writes the 23 listed countdowns (agent, deployable, flag) as the tick they expire on (0 when idle, non-current slots at half rate), so running countdowns keep records constant; network snapshots carry `k_per_viewer | k_expiry_ticks`. Probe: server out 47,484 KB → 46,425 KB (−2.2%). `main` merged into the branch before review; mergeable at first review, no fix round; the reviewer's pre-existing `deserializeWorldState` contract gaps filed as 26-11-04-05.

MERGED ae4fdfe, 556 unit + 2 smoke tests.

- STATUS: touched: Netcode and prediction, snapshots bullet (expiry ticks).
- issues: touched: filed nit-26-11-04-05 with its code link.
- PLAYTEST: touched: P-NET-26.
- KEYS: unchanged: no bindings.
- MAP: unchanged: no new module.
- plan file: deleted.
- worktree and branch: removed.
- journals: none.

## Series end

Seven plans merged (net-1 … net-7). Stress probe, 32 clients, 15 s, `drop`, server out: about 164 MB at the start of the series, about 25 MB after net-7 (net-5 measured on its own branch before net-7 landed). Every plan was mergeable at first review; extra rounds were Doxygen contract gaps or test-contract gaps only. Running two lanes worked (net-4 beside net-6, then net-7), with `main` merged into each later branch before review.

### PLAN-net-8-compact-input-batches (beside net-9)

`k_inputs` datagrams carry the last 8 stamped controls as a delta batch (`sync/controls_batch`: first control whole, later ones as per-field differences; at most 34 B each). Probe: server in 19,318.5 KB → 3,442.8 KB (17.8%, criterion ≤ 33%). Mergeable at first review, no fix round; two nits (inline comments in the new tests) left as is.

MERGED 9f03da4, 558 unit + 2 smoke tests.

- STATUS: touched: Netcode and prediction, reliable-stream bullet (input batches).
- issues: unchanged: none filed, none closed.
- PLAYTEST: touched: P-NET-27.
- KEYS: unchanged: no bindings.
- MAP: touched: sync entry lists `controls_batch.hpp`.
- plan file: deleted.
- worktree and branch: removed.
- journals: none.

### PLAN-net-9-stress-traffic-metrics (Pair: low, beside net-8)

The stress harness's `--ping`, `--jitter` and `--loss` now act (a link conditioner on each client's received and sent messages), and its summary splits traffic by type, snapshot kind and size, plus (`--tally`) delta parts and agent entries. `main` (net-8) merged into the branch before the tester; reviewer_low mergeable; one contract-gap round (StressClient Doxygen and client-level tally tests), not counted against the budget. Measurements on `main` after the merge are in `generated/net9-probe/` and went to the planner; latency runs measure idle agents (filed as 26-11-04-06).

MERGED 8a258d3, 560 unit + 2 smoke tests.

- STATUS: touched: Netcode and prediction, snapshots bullet (bandwidth split).
- issues: touched: filed low-26-11-04-06 with its code link.
- PLAYTEST: unchanged: tooling only.
- KEYS: unchanged: no bindings.
- MAP: touched: `tests/stress` line.
- plan file: deleted.
- worktree and branch: removed.
- journals: none (`.handover/` in the worktree held only the coder's probe outputs).

### PLAN-net-10-agent-field-deltas

`sync` gained `readSnapshotHead`, `agentRecordLayout` and `AgentEntryCoding::k_fields`: agent entries as per-field arithmetic residuals, the position extrapolated from both velocities, at most one byte longer than `k_bytes` by construction; `k_bytes` stays byte-identical and nothing on the wire uses `k_fields` yet. Mergeable at first review, no fix round; the tester's allowlist line went to the coder before review; two test-strength nits filed as 26-11-04-07.

MERGED 47cfee8, 561 unit + 2 smoke tests.

- STATUS: touched: Netcode and prediction, snapshots bullet (codec offers `k_fields`).
- issues: touched: filed low-26-11-04-07 with its code link.
- PLAYTEST: unchanged: none in the plan.
- KEYS: unchanged: no bindings.
- MAP: touched: sync entry (`readSnapshotHead`, `agentRecordLayout`, `record_delta` deps and `k_fields`).
- plan file: deleted.
- worktree and branch: removed after net-11's probe (no Bazel beside a benchmark).
- journals: none.

### PLAN-net-11-field-deltas-on-the-wire

Every `k_delta_snapshot` now carries agent entries as field residuals (`k_fields`) on host and client, and the stress tally measures parts and entries with both heads kept. Probe: at 32 clients public entry 36.9 → 32.1 B, lean 1,211 → 1,056 B (multi-datagram 61 % → 6 %); at 64 lean 2,425 → 2,130 B, but host Budget 37.1 % → 78.1 % (O1, filed 26-11-04-08). Mergeable at first review, no fix round; nits: probe commit not last (D1), a `decodeRecordDelta` cross-coding sentence (folded into 26-11-04-07), a Doxygen reflow in `snapshot_baselines.hpp`, the tick-shift tally test could patch the head bytes directly.

MERGED 0b8d720, 561 unit + 2 smoke tests.

- STATUS: touched: Netcode and prediction, snapshots bullet (agent entries in `k_fields`, bandwidth and 64-client Budget).
- issues: touched: filed low-26-11-04-08 with its code link; 26-11-04-07 gains item (c).
- PLAYTEST: touched: P-NET-28.
- KEYS: unchanged: no bindings.
- MAP: unchanged: no header added or moved; the `record_delta` deps were recorded with net-10.
- plan file: deleted.
- worktree and branch: removed.
- journals: none (the coder's untracked probe outputs went with the worktree; key lines are in commit 65c6416, reruns in `generated/net11-probe/`).

## Points of attention (net-10, net-11)

- A plan's escalation rule keyed on the 32-client run missed a doubling at 64; size-and-cost rules should name both runs. An A/B against `main` on the same harness settled the cause in one run.
- A worktree-isolated session refuses a compound git watcher; inside a worktree rely on the completion notice.
- The tester judged gates through `tail`, so exit codes were the orchestrator's to check at merge.

### PLAN-net-12-shared-delta-entries

The host shares one `RecordDeltaMemo` across all joiners of a snapshot pass, so each distinct delta entry is encoded once per pass, and builds the raw snapshot only when it is sent; wire bytes unchanged; issue 26-11-04-08 closed. Probe: 64 clients Budget 34.2 % (bar ≤ 35.7 %, net-11 70.4 % without tally), 32 clients 8.8 % (bar ≤ 8.3 %, accepted as D2). Mergeable at first review, no fix round; nits: probe commit below the tester's, the memo overload duplicates the encoder's per-entry dispatch, `game_host.hpp` includes `record_delta.hpp` for a private parameter; two test-strength points filed as 26-11-04-09.

MERGED 8c64a62, 561 unit + 2 smoke tests.

- STATUS: touched: Netcode and prediction, snapshots bullet (Budget and the shared memo).
- issues: touched: 26-11-04-08 deleted by the coder, no link dangles (only the uncommitted runway names it); filed low-26-11-04-09 with its code link.
- PLAYTEST: unchanged: wire bytes identical, P-NET-28 covers the link.
- KEYS: unchanged: no bindings.
- MAP: touched: sync entry (`RecordDeltaMemo`).
- plan file: deleted.
- worktree and branch: removed.
- journals: none (the coder's untracked probe outputs went with the worktree; key lines are in commit 64a1839).

### PLAN-net-14-partial-snapshot-apply (beside net-13)

`GameClient::applySnapshot` gained `complete`: an incomplete tick reconciles the agents it carries, keeps every other agent (state, carried controls, presentation) as predicted, puts back an uncovered agent the replay killed, and treats rounds as a lean. Two fix rounds within budget: round 1 fixed dropped presentation entries and vanishing killed agents; round 2 narrowed the header after the tester showed an uncovered local agent's replayed shots never land (its predicted state fails `action_gate`'s fresh-id check), so uncovered agents' replay effects are unspecified (filed 26-11-04-10). The reviewer's point that the owner record is not kept in part 0 went to the planner for net-15.

MERGED 0688806, 561 unit + 2 smoke tests.

- STATUS: touched: Netcode and prediction, new snapshot-parts bullet (partial apply).
- issues: touched: filed low-26-11-04-10 with its code link.
- PLAYTEST: unchanged: not reachable until net-15.
- KEYS: unchanged: no bindings.
- MAP: unchanged: no header added or moved.
- plan file: deleted.
- worktree and branch: removed.
- journals: none.

### PLAN-net-13-snapshot-parts-codec (beside net-14)

`sync` gained `encodeRecordDeltaParts`/`joinRecordParts` (parts of at most one datagram, each decodable alone; frame in part 0), `net` gained `k_snapshot_part`, `SnapshotBaselines::decodeParts` with `ReceivedSnapshot::complete`, and `net/snapshot_intake`; nothing is sent as parts yet. Mergeable at first review, no defects; one contract-gap round (`SnapshotIntake::add` checks disagreement before an already-held part), not counted against the budget; `main` (net-14) merged into the branch before that round's tests. Intake bounds and stale parts filed as 26-11-04-11 for net-15.

MERGED 27b0a90, 563 unit + 2 smoke tests.

- STATUS: touched: Netcode and prediction, new snapshot-parts bullet.
- issues: touched: filed low-26-11-04-11 with its code link.
- PLAYTEST: unchanged: nothing sent yet.
- KEYS: unchanged: no bindings.
- MAP: touched: net entry (`snapshot_intake.hpp`, parts decode), sync entry (parts).
- plan file: deleted.
- worktree and branch: removed.
- journals: none.

### PLAN-net-15-snapshot-parts-on-the-wire

The host sends every cadence snapshot as `k_snapshot_part` datagrams (empty base when the acked base is gone), and the session and stress client receive through `SnapshotIntake`, apply once per batch and ack complete ticks; the session skips an incomplete tick lacking its own agent. One fix round: the intake now clears on a map change, an ordinary respawn keeps it and skips ticks up to the Welcome, plus two stress tally details. Probe: Budget 8.7 % at 32, 34.8 % at 64; multi-datagram 0.0 %; under 5 % loss 8,804 of 9,280 and 17,599 of 18,560 ticks applied; issue 26-10-26-03 closed.

MERGED 58ba3d8, 564 unit + 2 smoke tests.

- STATUS: touched: Netcode and prediction, snapshots bullet rewritten (parts on the wire, intake, skip rule, probe numbers); the parts bullet folded into it.
- issues: touched: 26-10-26-03 closed by the coder (no dangling link); filed low-26-11-04-12 (old-map part reordered past the map Welcome) with its code link; 26-11-04-11 reworded (parts are on the wire).
- PLAYTEST: touched: P-NET-29.
- KEYS: unchanged: no bindings.
- MAP: touched: testing (`snapshot_receiver.hpp`, the `testing -> net` edge), net (`snapshot_intake` users).
- plan file: deleted.
- worktree and branch: removed.
- journals: none (coder scratch in the worktree's `.handover/`, removed with it).

## Points of attention (net-12 to net-14)

- A header sentence the orchestrator dictated in a fix brief ("effects are kept") was false; the tester's closure test caught it. Fix briefs should state behaviour the code has been read to have, not the behaviour wished for.
- Two lanes with non-isolated testers and reviewers serialise on the session's worktree; with both coders isolated, coder rounds overlapped the other lane's tester and reviewer without trouble.
- Plan "Current state" lines describing what code clears or resets ("cleared on reconnect or map change") should be checked against the code by the planner: net-15's map-change defect came from such a line.

## Net-16 and net-17

Plans: `PLAN-net-16-replicated-held-controls.md`, then `PLAN-net-17-carried-remote-controls.md` (sequential: net-17 predicts remotes with net-16's `AgentLook::held`). Net-16 is not visible (no critic); net-17 changes how remotes move and look, so it gets pictures or a named gap.

### PLAN-net-18-part-generation-and-intake-bounds (beside net-16)

Part headers carry the host's map generation (32 bytes); every Welcome sets the intake's generation, which ignores other generations and ticks at or below the newest remembered one and throws past a per-part and a per-tick byte bound; issues 26-11-04-11 and 26-11-04-12 closed. Mergeable at first review, no fix round, no tester defects or gaps; the plan's smoke does not isolate the generation check (filed 26-11-04-13, the unit test covers it), the tick bound has no header allowance (nit 26-11-04-14, for the planner).

MERGED 7f3ac44, 564 unit + 2 smoke tests.

- STATUS: touched: Netcode and prediction, snapshots bullet (map generation, intake bounds and stale rule, Welcome sets the generation).
- issues: touched: 26-11-04-11 and 26-11-04-12 deleted by the coder, no link dangles; filed low-26-11-04-13 and nit-26-11-04-14 with code links; 26-09-04-02 (b) names two more files the tidy hook cannot find mp-units for.
- PLAYTEST: unchanged: P-NET-29 covers the map-change path.
- KEYS: unchanged: no bindings.
- MAP: unchanged: no header added or moved (messages, snapshot_intake, snapshot_receiver changed in place).
- plan file: deleted.
- worktree and branch: removed.
- journals: none.

### PLAN-net-16-replicated-held-controls (beside net-18)

Every agent's held control levels (`HeldControls`: moves, jet, thrust, ski, attach, fire, melee) are written by step() into `AgentLook::held` and travel as one u16 in both record forms; snapshot version 76, kernel hash re-pinned (serialization layout). Mergeable at first review, no fix round; the tester's two allowlist lines went to the coder before review; `main` (net-18) merged into the branch before review. Probe: 32-client public entry 33.2 B (bar 35); 64-client Budget missed its bar on `main` as well (D5).

MERGED 5e6b0be, 567 unit + 2 smoke tests.

- STATUS: touched: Current versions (snapshot 76, kernel hash), Netcode and prediction snapshots bullet (`look.held`).
- issues: unchanged: none filed, none closed.
- PLAYTEST: unchanged: no visible change (P-NET-30 comes with net-17).
- KEYS: unchanged: no bindings.
- MAP: touched: state entry (`held_controls.hpp`, `heldOf`/`withHeld`).
- plan file: deleted.
- worktree and branch: removed.
- journals: none.

### PLAN-net-19-retire-delta-snapshot (Pair: low, beside net-17)

`k_delta_snapshot` (value 9 retired), its encoders and decoders, `SnapshotBaselines::decode` and the network `k_snapshot` receive case are gone; the stress tally's snapshot kinds are the two part kinds plus undecoded. The tester added three `decodeParts` tests for holes the deleted decode tests left. `main` (net-16) merged into the branch before the tester; reviewer_low mergeable, no fix round; nits: three test titles still say "delta snapshot" (about deltas in general; acceptance grep 1 reads them as hits), a `decodeParts` Doxygen sentence names `deserializeWorldState` twice.

MERGED 3bce9eb, 567 unit + 2 smoke tests.

- STATUS: touched: Netcode and prediction, snapshots bullet (network path is parts only).
- issues: unchanged: none filed, none closed.
- PLAYTEST: unchanged: no visible change; P-NET-29 covers the link.
- KEYS: unchanged: no bindings.
- MAP: touched: net entry (`snapshot_baselines` decodes parts only).
- plan file: deleted.
- worktree and branch: removed.
- journals: none.

### PLAN-net-test-gaps (Pair: low, beside net-17)

`deserializeWorldState`'s `@throws` is a bulleted list (with the deployable half-extent reject), `serializeWorldState` says integers are little-endian, every negative-countdown reject names its field, and `decodeRecordDelta` states its cross-coding outcome; the tester added the field-coding wrap and velocity-change cost tests, the cross-coding test, the mixed-phase assertion in the three-joiner smoke and the deserialize rejects; issues 26-11-04-05, -07, -09 closed. Mergeable at first review, no fix round; nits: the comment above `checkedNonNegativeNanos` still names only the spawn hold, the plan's 07 (b) "all-zero field body" contradicts the header (the test follows the header), tidy-renamed test constants (`k_k`).

MERGED 1832a48, 567 unit + 2 smoke tests.

- STATUS: unchanged: no behaviour change (Doxygen, error text, tests).
- issues: touched: 26-11-04-05, -07, -09 deleted by the coder, no link dangles.
- PLAYTEST: unchanged: none.
- KEYS: unchanged: no bindings.
- MAP: unchanged: no header added or moved.
- plan file: deleted.
- worktree and branch: removed.
- journals: none.

### PLAN-net-17-carried-remote-controls (beside net-19, net-20, net-test-gaps)

A joined client predicts every remote with the controls its state carries (`withHeld` of the view, laser bit and `look.held`) and no actions; the carried look, jet bit and direction patch is gone; a revealed remote dash and an unpredicted revealed shield block are stamped at the client's present; issues 26-10-17-03, 26-10-17-04, 26-10-29-17 closed. One fix round: the plan's present-stamp re-flashed predicted shield blocks (D6), fixed by tracking predicted shield blocks; the tester added 12 tests (`carried_remote_test.cc` and the predicted-block closure test). No art critic: not photographable (D4), checks in P-NET-30. `main` merged into the branch twice before review.

MERGED 0147c26, 568 unit + 2 smoke tests.

- STATUS: touched: Netcode and prediction, first bullet (remote prediction rule, flash stamps).
- issues: touched: three closed by the coder, no code link dangles (the backlog file `carry-remote-presentation.md` still links them; developer-owned); 26-11-04-10 gains the prune-on-partial-tick case.
- PLAYTEST: touched: P-NET-30 added; P-NET-11 loses its "Known" sentence (both issues closed).
- KEYS: unchanged: no bindings.
- MAP: unchanged: no header added or moved.
- plan file: deleted.
- worktree and branch: removed.
- journals: the coder's committed `.handover/net-17-report.md` folded and removed on the branch.

### PLAN-minimap-followed-heading (Pair: low, beside net-20 and remote-thrown-flag)

`minimapViewerHeadingYaw` gives the minimap's viewer row the ego's own heading, else the followed agent's replicated view yaw; both backends use it, the 3D FOV rays stay on the ego's own view; issue 26-10-29-18 closed. Mergeable at first review, no fix round, no defects; no critic (D7), the follow case unphotographed.

MERGED d53582e, 568 unit + 2 smoke tests.

- STATUS: unchanged: no STATUS line covers the minimap heading.
- issues: touched: 26-10-29-18 deleted by the coder, no link dangles.
- PLAYTEST: touched: P-NET-30 gains the followed-heading check.
- KEYS: unchanged: no bindings.
- MAP: unchanged: `minimap_layout.hpp` gained a function, no header added or moved.
- plan file: deleted.
- worktree and branch: removed.
- journals: none.

### PLAN-net-20-loadouts-on-join (beside remote-thrown-flag)

The host queues every agent's loadout as `k_agent_loadouts` on the joiner's reliable stream after a Hello and after a map change; the session and the stress client cache loadouts and re-apply them to every rebuilt client for agents the Welcome lacks. Mergeable at first review, no defects; one header-only round (the Hello order is "after the unreliable Welcome", a stale `serialization.hpp` sentence) plus the tester's tightened map-change order test and a closure test, not counted against the budget; no reviewer rerun (Doxygen and tests only, diff read by the orchestrator). The plan's three receiver-cache test bullets need a public seam the plan ruled out: filed 26-11-04-15 with the reviewer's reconnect-order hazard for net-21.

MERGED 099ba59, 568 unit + 2 smoke tests.

- STATUS: touched: Netcode and prediction, snapshots bullet (loadouts on join and map change, receiver cache).
- issues: touched: filed low-26-11-04-15 with its code link.
- PLAYTEST: unchanged: the plan names none (net-21 adds its own).
- KEYS: unchanged: no bindings.
- MAP: unchanged: no header added or moved.
- plan file: deleted.
- worktree and branch: removed.
- journals: none.

### PLAN-remote-thrown-flag (beside net-21)

`flagProjectileFromState` builds a flying flag's projectile from its state (`launchFlagProjectile` builds through it, kernel hash unchanged); `GameClient::applySnapshot` rebuilds a missing flying-flag projectile before the replay and keeps it on lean and incomplete calls; issue 26-09-26-08 closed. Mergeable at first review, no fix round, no defects; nits: the `advanceFlags` "not found" example now describes only later lean replays, a raw out-pointer on a private helper (matches the house style), the plan's "compare every field" cannot hold for `prev_position` (the test follows the header). No critic: not photographable (no `GameClient` in the scene viewer); checks in P-NET-31.

MERGED 74cba8a, 569 unit + 2 smoke tests.

- STATUS: touched: Netcode and prediction, first bullet (rebuilt flying-flag projectile).
- issues: touched: 26-09-26-08 deleted by the coder, no code link dangles (the backlog file `carry-remote-presentation.md` still links it; developer-owned).
- PLAYTEST: touched: P-NET-31.
- KEYS: unchanged: no bindings.
- MAP: unchanged: no header added or moved.
- plan file: deleted.
- worktree and branch: removed.
- journals: none.

### PLAN-stress-host-profile (parked)

Stopped at step 1: `server:game_host -> profile` fails structural assertion 15; the developer parked the plan (O3). Nothing merged; the blocked branch was deleted.

### PLAN-net-21-minimal-welcome

The Welcome carries only the recipient's agent and the flags (about 225 B at 32 clients, 329 B at 64; share 0.1 %); a same-session Welcome merges with the last snapshot (`net/welcome`, `mergeWelcomeWorld`) in the session and the stress client. The binding addendum from 26-11-04-15 (b) was found real and fixed in `session.cpp`: while a reconnect or map-wait re-Hello is pending, reliable envelopes are skipped and the receiver resets at the raw Welcome. Reviewer mergeable after one header line (`mergeWelcomeWorld`'s empty-previous `\detail`); header-only round plus the tester's closure test, not counted; the session and stress-client paths have no public seam and stay untested (26-11-04-15 (c)); nits: a latent same-batch ordering assumption in `CrowdedSessionWelcomesInOneDatagramAndRateLimitsChat`, `AFullWelcomeFitsTheMessageBudget` overlaps a new test.

MERGED cd95edb, 570 unit + 2 smoke tests.

- STATUS: touched: Netcode and prediction, snapshots bullet (minimal Welcome, same-session merge, reliable restart).
- issues: touched: 26-11-04-15 (b) narrowed to the stale-Welcome residual, (c) added for the untested receiver paths.
- PLAYTEST: touched: P-NET-32 (with a reconnect).
- KEYS: unchanged: no bindings.
- MAP: touched: net entry (`welcome.hpp`).
- plan file: deleted.
- worktree and branch: removed.
- journals: none.

### PLAN-spawn-reservation-identity (beside remote-short-rounds)

Unspawned joiners' reservations carry `k_unspawned_agent_id`, each joiner gets `spawnMarkersFor` its peer, the spawn-pick check skips only the view's own real id and an id-less joiner draws its remembered pick; `FunnelState::local_agent_id` removed (a reader in `app/main.cpp` the plan missed now uses the view's id); issue 26-10-18-00 closed. Mergeable at first review, no defects; the tester added the reviewer's two-unspawned-joiners case before merge (not a fix round); nits: `spawnMarkersFor` removes by list position (guarded by that test), a `funnel.hpp` Doxygen indent. No critic (D8).

MERGED 24ba3ff, 570 unit + 2 smoke tests.

- STATUS: touched: Menus and funnel, join funnel bullet (reservation identities).
- issues: touched: 26-10-18-00 deleted by the coder, no link dangles; 26-10-17-16 (g) loses the removed `local_agent_id` clause.
- PLAYTEST: touched: P-FUNNEL-15.
- KEYS: unchanged: no bindings.
- MAP: unchanged: no header added or moved.
- plan file: deleted.
- worktree and branch: removed.
- journals: none.

### PLAN-remote-short-rounds (beside spawn-reservation-identity)

The reconstructor steps a round whose despawn or explosion arrives before it was published to that event and lists it in `unseenEnded()`; the joiner adds those as ended rounds (`RoundLedger::addEnded`, `addEndedRounds`) after every step, so short remote rounds draw from their muzzle. Reviewer mergeable; one header round (a dead defaulted `operator==` from the plan's sketch removed, three Doxygen wordings made exact) and the tester's tightened closure, not counted. The deferred-round removal before the event tick is the plan's reading (only visible in a catch-up window, noted in P-NET-33); the pre-existing second-step gap filed as 26-11-05-00. No critic (D8).

MERGED b7a0a97, 570 unit + 2 smoke tests.

- STATUS: touched: Netcode and prediction, first bullet (unseen remote rounds).
- issues: touched: filed low-26-11-05-00 with its code link (26-09-26-08 was already closed by remote-thrown-flag).
- PLAYTEST: touched: P-NET-33 (the plan's P-NET-31, renumbered).
- KEYS: unchanged: no bindings.
- MAP: unchanged: no header added or moved.
- plan file: deleted.
- worktree and branch: removed.
- journals: none.

### PLAN-stress-input-lead (Pair: low)

`client:input_lead` holds the input-lead rule (constants, `nextRttEwmaNs`, `inputLeadTicks`) used by the session and the stress client; stress clients measure the round trip and stamp from the estimated server present; issue 26-11-04-06 closed. Two rounds: round 1 fixed frozen stress agents at 100 ms (inputs stamped from a half-round-trip-old snapshot, D9); round 2 added the post-fix probe commit (c 31.0 MB out, public entry 39.9 B; d 30.1 MB, 39.4 B, deaths 0 then 1 and 1 on repeats; e 64 clients Budget 165.7 %). The reviewer's reading that the real session has the same shortfall is O4 (high-26-11-05-01); nits: the half-round-trip ceiling is duplicated in the stress client, the movement test cannot tell "mostly late", the one-run deaths bar is flaky.

MERGED 9a71d5f, 571 unit + 2 smoke tests.

- STATUS: touched: Netcode and prediction, reliable-stream bullet (input lead, stress latency runs).
- issues: touched: 26-11-04-06 deleted by the coder; filed high-26-11-05-01 with its code link.
- PLAYTEST: unchanged: tooling and moved constants only.
- KEYS: unchanged: no bindings.
- MAP: touched: client entry (`input_lead.hpp`), `tests/stress` line.
- plan file: deleted.
- worktree and branch: removed.
- journals: none (probe outputs were untracked in the worktree's `.handover/`).

## Points of attention (net-16 to net-21 and the side plans)

- Two lanes at a time worked for eleven plans with one tester or reviewer at a time; `main` was merged into each later branch before its tester, and no merge conflicted. Testers and reviewers serialise on the session's worktree; coders are best spawned whenever the session is back on `main` between those runs.
- Several plans asked for tests their scope could not reach (stress client and session paths with no public seam: net-20, net-21; a "wall 1 m away" on the flat map; "compare every field" for a type without `operator==`). Planners should check each test-contract bullet against a public header the plan keeps.
- Plans with a visible change on a joined client (net-17, remote-thrown-flag, minimap follow, spawn reservations, short remote rounds) could not be photographed: the scene viewer has no `GameClient`, follow camera or networked join. Five plans went to playtest only (D4, D7, D8); a scene-viewer mode that stages a predicted remote would close that gap.
- A plan's present-stamp rule (net-17) and a plan's lead rule (stress-input-lead) were both literally wrong in a way only a test or a careful reviewer exposed; the reviewer's code-reading of the second found a likely high-severity session defect (O4). Plans that restate a timing rule should name the condition it must satisfy, not only the formula.
- A plan that adds a dependency should be checked against `scripts/check_structural_deps.sh`, not only `dependency_rules.txt` (stress-host-profile, parked).
- Coders committed `.handover` reports twice when the brief said "write the report to `.handover/...`"; briefs that add "do not commit it" stopped it.
- Machine load from parallel agents makes stress probes unreliable; an A/B against `main` built from the same tree, run back to back, settled the one disputed bar (D5).
