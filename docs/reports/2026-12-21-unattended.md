# Run log 2026-12-21 (unattended)

Next: D3, O1

## Decisions taken without the developer

- D1 map editor child output: the logged child's stdin is empty on both systems (`/dev/null`, `NUL`), beyond the plan's Design; the plan passed the parent's stdin, which on Windows would not have been a valid handle in the child.
- D2 machine limit (the developer's word: half of CPU and RAM in total, another branch uses the rest): at most two lanes, each Bazel call at `--jobs=4 --local_resources=cpu=4 --local_resources=memory=7000`; up to 8 and 14000 when only one lane builds.

## Open points for the developer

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
