# Run log 2026-12-21 (unattended)

Next: D3, O4

## Decisions taken without the developer

- D1 map editor child output: the logged child's stdin is empty on both systems (`/dev/null`, `NUL`), beyond the plan's Design; the plan passed the parent's stdin, which on Windows would not have been a valid handle in the child.
- D2 machine limit (the developer's word: half of CPU and RAM in total, another branch uses the rest): at most two lanes, each Bazel call at `--jobs=4 --local_resources=cpu=4 --local_resources=memory=7000`; up to 8 and 14000 when only one lane builds.

## Open points for the developer

- O1 Merged coder worktrees cannot be removed without `--force` (an empty sandbox placeholder `.vscode` in each): `agent-a99d05b8d4114e797`, `agent-a7c77fb270990ceb4`, `agent-a3b9ddc8d8276cf74`, `agent-a1e573b6e2656d3e1`, `agent-a0e8969880b83c1a0`, and one more per plan. Their Bazel output is expunged. Say whether I may force-remove merged ones as a rule.
- O2 ISSUE 26-12-21-20 (high, on `feature/map-editor`): the configure panel checks neither `Host` nor `Origin`; a web page open while the panel runs can trigger its actions, saving map sources included after a DNS rebind. Older than the branch, but it has to be closed before the branch reaches `main`. `PLAN-map-editor-origin` (piece 2d) is ready for it and runs after the page piece; nothing to decide.
- O3 `logged_child_windows.cpp` was never compiled: build `feature/map-editor` on the Windows PC before the merge.

## Plans

### PLAN-map-editor-child-output (feature/map-editor)
`platform:logged_child` starts a child with its output in a file, an empty stdin, no other inherited handle, and its exit code kept. One fix round (inherited descriptors on POSIX, stdin, header wording); the Windows file is uncompiled (runway leftover).
MERGED 9225fc823 (1110 unit).
Checklist: STATUS unchanged (no user-visible behaviour); issues unchanged; PLAYTEST unchanged; KEYS unchanged; MAP touched (platform); plan deleted; runway state touched; no journals.
Runs: coder_low 11 calls 171 s, fix 6 calls 84 s; tester 20 calls 169 s, follow-up 9 calls 80 s; reviewer_low 12 calls 102 s, recheck 2 calls 18 s. 5 files changed.

### PLAN-spectating-hud-grammar (feature/spectating)
The HUD grammar knows `when=follow`, `mirror=follow` and `team=follow` (also `team=` on `voice_timers`), with the pure `resolveFollowElement`; nothing draws with them until H1b. No fix round; nits are in the runway.
MERGED d8480a846 (1113 unit).
Checklist: STATUS unchanged (nothing drawn yet); issues unchanged; PLAYTEST unchanged; KEYS unchanged; MAP unchanged (no header added or moved); plan deleted; runway state touched; no journals.
Runs: coder 22 calls 847 s; tester 18 calls 205 s; reviewer 11 calls 65 s. 7 files changed.

### PLAN-map-editor-serve (feature/map-editor)
The configure server answers `/editor/`: the embedded editor files, list, open, save in place and bake. One fix round, documentation only (safety text, endpoint list, three contract gaps), judged from the diff by me and pinned by the tester; two issues filed.
MERGED 2ff633076 (1112 unit).
Checklist: STATUS unchanged (summary holds); status/maps.md touched (editor bullet); issues touched (26-12-21-20, -21 filed); PLAYTEST unchanged (the page and protocol pieces hold the steps); KEYS unchanged; MAP touched (serve); plan deleted; runway state touched; no journals.
Runs: coder 26 calls 522 s, fix 2 calls 55 s; tester 19 calls 283 s, follow-up 2 calls 47 s; reviewer 19 calls 117 s. 15 files changed.

### PLAN-map-editor-page (feature/map-editor)
The configure page has a sixth section with the editor in a full-width frame, and `--map-editor` opens it. No fix round; art critic: no blockers, the 13 px status strip accepted in the P-CFG-90 wording. Issue 26-12-21-22 filed (frame height, lost edits on player change, wizard focus).
MERGED 37ea976c2 (1112 unit).
Checklist: STATUS unchanged (panel summary holds); status/config.md touched (panel bullet); issues touched (-22 filed); PLAYTEST touched (P-CFG-23 names six icons), P-CFG-90 held in the runway; KEYS unchanged; MAP touched (logo icons); plan deleted; runway state touched; no journals.
Runs: coder 23 calls 507 s; tester 27 calls 199 s; reviewer 16 calls 123 s; art critic 9 calls 32 s. 11 files changed.

### PLAN-spectating-delay-config (feature/spectating)
Server key `spectator_delay_s`, the `competitive` preset, ctf on `dangerous_crossing_ta` as the default match. One fix round: local play's shootout fallback now names duel, because the new ctf default would start on maps without flags; judged from the diff by me. Issue 26-12-21-23 filed (local play has no launch check of map against mode).
MERGED 4561368e8 (1114 unit).
Checklist: STATUS touched (modes bullet); status/modes.md and status/config.md touched; issues touched (-23 filed); PLAYTEST touched (setup line, P-MOD-45 and P-MOD-96 rewritten); KEYS unchanged; MAP unchanged; plan deleted; runway state touched; no journals.
Runs: coder_low 31 calls 812 s, fix 9 calls 339 s; tester 43 calls 398 s; reviewer_low 23 calls 123 s. 28 files changed.
