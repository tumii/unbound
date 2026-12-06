# Run log 2026-12-05: replay follow-ups (fly-to speed, first-person viewmodel)

Next: D14, O8

## Decisions taken without the developer

- D1: Both ready plans run in parallel (they touch disjoint files): `PLAN-spectator-flyto-speed` (Pair: low) and `PLAN-follow-first-person-viewmodel` (Pair: normal). The viewmodel coder's brief adds the nameplate skip at `renderer3d_impl.cpp:621` (a second `insideFollowCamera` caller the plan does not list) as a binding addendum.
- D2: `PLAN-replay-highlights-scan` appeared ready during the run and was started as the second lane once fly-to merged (replay module only, disjoint from the viewmodel lane).
- D3: Highlights: the tester's gap "relative speed is 0 in every test" (the reviewer confirmed it as a test gap only; the header states all three rules and real files print 9.8 to 15.1 m/s) was left as a nit, not sent back as a round.
- D4: Viewmodel fix round 1 sent the reviewer's "followed agent's arms and gun lag the camera pitch" (low-medium confidence) as must-fix: the plan's goal is "exactly as the ego's own first-person view", and the ego poses at the unsmoothed pitch for that reason. Two reviewer nits rode along (a stale `observeUndrawnThrusters` sentence, `egoMotion` gated on the view mode).
- D5: Viewmodel: a weapon swap, a grapple and a steep downward look at `high` were not photographed (locating them in the replay would take a frame-by-frame search; the rabbit players never look steeply down in 440-540 s); they are named in P-REP-32. The critic judged mergeable without them.
- D6: Viewmodel critic findings marked pre-existing: the disc trail not leaving the drawn muzzle in a POV went to ISSUE 26-11-05-03 as a locus; the match strip missing from a capture's first frame was filed as ISSUE 26-12-06-01 with its code link.
- D7: The viewmodel branch was merged with `main` in its worktree before the merge (the highlights merge had touched `scripts/dependency_rules.txt`); suite green there (922 unit, 20 smoke).
- D8: `PLAN-replay-timeline-markers` and `PLAN-advent-02-clips` appeared ready during the run and were started together once the viewmodel merged (the first needs the highlights merge and runs after the viewmodel by the planner's sequencing; the second needs the viewmodel merge).
- D9: Timeline markers merged without pictures: captures carry no markers (out of the plan's scope) and the scene viewer's `--playback` timeline has no marker input, so the ticks and hover label are unphotographed and P-REP-33 carries them; no art critic ran.
- D10: Timeline reviewer nits: the hover label clamped only horizontally while `hud.hpp` says "inside the display" filed as ISSUE 26-12-06-02 (link in `hud.cpp`); "hollow candidate ticks may look filled at about 2 px" added to P-REP-33; the rest left as nits (O6).
- D11: Advent-02 (Pair art-ultra) has no code, so no tester ran; the normal reviewer and `art-critic-ultra` ran in parallel on the branch (the critic judges the two finished mp4s from frames it dumps itself, since the scene viewer has no clip input).
- D12: Advent-02 critic round 1 found three blockers (raindance grab not shown and the camera collapsing into the bot; each capture one frame at 22x; the disc ride strobing at whole-tick positions); fix round 1 told the coder the exact frames and levers, plus the script-fixable should-fix items. The plan's two-capture clip B, nine feature clips and eleven files deviate from the plan on purpose and are documented in the commit message and README.
- D13: Advent-02 critic round 2 left one blocker (the raindance bot hidden for the whole grab by the orbit's rise above the slab); this is the second and last normal fix round, with the cheap should-fix items riding along. Game-side findings filed as issues 26-12-06-03 to -06 (links in code): capture HUD strip and world markers, white carried flag, slowed-capture discs and the missing blast, follow camera in walls.

## Open points for the developer

- O1: The last debt-critic run is `2026-11-09-debt-critic.md`, more than two weeks old. An audit is offered for when you are back; it was not started unattended.
- O2: Fly-to: your gitignored `configs/tumi.game.cfg` and `configs/tester.game.cfg` still hold 60 and 30 for the two `spectator_flyto_*` keys and override the new defaults; P-REP-31 step 1 is that hand edit. Reviewer nit, for the planner: the plan's `//` comment inside `CameraTuning` is an inline comment GUIDELINES discourages (kept, as the plan asked for it).
- O3: Viewmodel critic taste item, a question: the followed agent's first-person suit takes that agent's own colours (`agent.colors`); under a local colour override (enemies painted red) an enemy's POV would show the override colours, not what that player saw.
- O4: Reviewer nits left as they are, for the planner: highlights `highlights_test.cc` (about line 571) says the candidate's end comes later in the file, which the fixture's time sort does not produce; the fixture records worlds without `k_presentation` against the plan's wording; `highlights.hpp` holds both the `Highlight` data and the scanner (worth splitting before more code depends on it). Viewmodel: an odd line break in the `observeUndrawnThrusters` Doxygen; the "this agent is the followed one" check exists twice (`subjectMotion`, `isFollowedSubject`).
- O5: `.git/config` is still empty with a read-only `.git/config.lock`; branch deletions cannot drop their config sections (as in the backside-leftovers run).
- O6: Timeline reviewer nits for the planner: `markerUnderCursor` is an inline algorithm in the `timeline_marker.hpp` data leaf (as the plan asked); `:timeline_marker` and its rule line sit out of alphabetical order in `render/BUILD.bazel` `:hud` and `dependency_rules.txt`; `scanMarkers` carries `\pre reader.hasWorld()` that its caller does not ensure (a worldless file throws, is caught and logged, markers stay null); `rosterNames`' catch clears names from an earlier roster datagram. Idea for your backlog: a scene-viewer flag that feeds the `--playback` timeline a replay's markers would make the timeline photographable.

## PLAN-spectator-flyto-speed

The fly-to glide's defaults are 139 m/s top speed and 60 m/s² acceleration in `CameraTuning`, `GameConfig` and `configs/default.game.cfg`; the glide's formula is unchanged. No new tests (the relational `FlyTo` tests cover the contract); reviewer_low mergeable with one nit; no art critic (camera motion, no picture to judge). Needs P-REP-31.

MERGED 6e10e38 (920 unit, 20 smoke).

- STATUS: unchanged (summary holds); touched `status/network.md` spectator cameras bullet (glide keys and defaults).
- issues: unchanged (none filed or closed).
- PLAYTEST: touched, P-REP-31.
- KEYS: unchanged (no binding).
- MAP: unchanged (no header added, moved or deleted).
- plan: deleted. Worktree and branch: removed. Journals: none.

## PLAN-replay-highlights-scan

`replay::findHighlights` lists a replay's exact midair kills (with the matching round's fire time), rebuilt midair candidates, captures, multi-kills and long passes, scored and ordered by time; `replay_info --highlights FILE` prints them. On the 12-02 files the five ubd_drop midair kills carry fire times 170 to 640 ms before the hit, and the rabbit file's two candidates sit at 504520 and 520450 ms. Tester `highlights_test` (synthetic replays); reviewer mergeable with three nits; no critic (a command-line tool).

MERGED 4455cdb (921 unit, 20 smoke).

- STATUS: unchanged (summary holds); touched `status/network.md` recording and playback bullet (highlights, `replay_info --highlights`).
- issues: unchanged (none filed or closed).
- PLAYTEST: unchanged (the markers plan carries P-REP-33).
- KEYS: unchanged (no binding).
- MAP: touched, replay module (`highlights.hpp`, `replay_info [--highlights]`).
- plan: deleted. Worktree and branch: removed. Journals: none (scratch `.handover/` output only).

## PLAN-follow-first-person-viewmodel

A spectator camera following an agent in first person (replay POV, camera-track `pov`, kill-cam, live follow) now draws that agent's held items, arms or headless body and grapple cord through the ego's own members, at the viewer's `self_view`, posed at the camera's unsmoothed pitch (`render::firstPersonSubject`); the ego's gate is the stricter subject gate. One fix round (the lag, two doc nits); critic mergeable on the replay captures in `generated/capture/follow-fp-viewmodel/` (before, med, high, low, none, 1080p); swap, grapple, steep look-down at high and the kill-cam unphotographed, in P-REP-32.

MERGED 117d667 (922 unit, 20 smoke).

- STATUS: unchanged (summary holds); touched `status/presentation.md` cameras bullet (first person also for the followed agent).
- issues: touched: nit-26-10-24-07 closed by the coder (no link left); 26-12-06-01 filed; 26-11-05-03 gained the POV locus.
- PLAYTEST: touched, P-REP-32.
- KEYS: unchanged (no binding).
- MAP: touched, render `:backend_3d` line (`first_person_subject`).
- plan: deleted. Worktree and branch: removed. Journals: none. Capture scripts and config dirs kept in `generated/sv/follow-fp-viewmodel/`.

## PLAN-replay-timeline-markers

The replay viewer scans the file's highlights once on open and draws one tick per highlight on the timeline (coloured by kind, outlined for rebuilt candidates); hovering a tick shows its label with kind, names, distance and clock. Tester `timeline_marker_test` and `timeline_markers_test` (the full matrix); reviewer mergeable with six nits; unphotographed, P-REP-33.

MERGED 9118b0f (924 unit, 20 smoke).

- STATUS: unchanged (summary holds); touched `status/network.md` recording and playback bullet (timeline markers).
- issues: touched, 26-12-06-02 filed.
- PLAYTEST: touched, P-REP-33.
- KEYS: touched, spectator HUD mouse row (hover a highlight tick).
- MAP: touched, render HUD line (`timeline_marker`) and session line (`timeline_markers`, the replay thread's scan).
- plan: deleted. Worktree and branch: removed. Journals: none.
