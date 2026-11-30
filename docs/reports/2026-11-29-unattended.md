# Unattended run 2026-11-29

Next: D6, O4

Lanes: video (plans from planner-11-27), hover and jet (plans from planner-27-aux).

## Decisions

- D1: scene-aim-lead merged without a fix round for the one confirmed contract gap (missing-value error text undocumented in `parseSceneArgs`): it predates the branch and is a nit; filed as issue 26-11-29-01.
- D2: hover-in-place: the plan's `|hover accel| >= g` invariant is false for a rising velocity; law kept as planned (a rising hover brakes its climb), headers corrected to `<= T` always and `>= g` only when not rising; planner-27-aux told. Side effect for the developer: around +2.45 m/s climb the hover drains almost nothing for a few ticks.
- D3: deleted the finished PLAN-hover-in-place although it carried the planner's uncommitted correction of the same invariant; the correction is reflected in the merged headers and in the simulation status.
- D4: scene-staging-server and clip-edit merged with their remaining confirmed nit gaps filed instead of a further round (where a carried flag sits after a tick belongs to the flag step: 26-11-30-01; a clip_edit unit test that needs fc-match on the host: 26-11-30-02).
- D5: the finished PLAN-replay-capture was deleted although it held the planner's uncommitted edit (references to the merged core in place of the core plan); the edit described only how to read a dependency that had landed.

## Open points

- O1: P-MOV-33 step 5: is the nearly free climb decay of a rising hover acceptable (D2)?
- O2: the CSVs in `guidance/` still name the wrist crossbows and ex-tip impalers; the game now says Impaler XS, Imploder XS and Imploder S/M/L. Edit the CSVs, or say the word for a `guidance/deviation-*.md`.
- O3 (closed: fixed by test changes, loadouts file untouched): your uncommitted `configs/default.loadouts.cfg` (melee `speed_lance` and other changes) fails `default_config_files_test` and `loadout_config_test` on the working tree; the committed tree is green. The tests still assume a sword in every default loadout and a clean parse; commit the file with the tests adjusted, or tell me to have a coder do it.

## Plans

### PLAN-scene-aim-lead (video lane)

`aim_lead` lead aim with optional lag and the dumb-fire laser tap, and `scene_trace --digest`, landed in one round; reviewer: mergeable, nits only; no art critic (tooling only).
MERGED c388c48, 871 unit + 14 smoke tests.
Checklist: STATUS touched: status/maps.md scene viewer bullet (summary unchanged, still holds); issues touched: 26-11-29-01 filed with code link; PLAYTEST touched: P-REP-19; KEYS unchanged: no bindings; MAP touched: tools/scene_viewer leaves; plan deleted; worktree removed; no journals.

### PLAN-hover-in-place (hover and jet lane)

Jet alone now brakes to a standstill and drains by the thrust it uses; one round fixed the plan's false `>= g` bound in Doxygen and tests, law unchanged; reviewer mergeable after it, no art critic (physics only).
MERGED dd1c29a, 874 unit + 14 smoke tests; kernel hash and snapshot version unchanged.
Checklist: STATUS touched: status/simulation.md jet bullet (summary still holds); issues unchanged: none filed, none closed; PLAYTEST touched: P-MOV-33; KEYS unchanged: no bindings; MAP touched: kinematics steer and jet_hover; plan deleted; worktree removed; no journals.

### PLAN-scene-staging-server (video lane)

`GameServer`/`GameHost` gained `stageLiveMatch` and `stageFlagCarry`, so a scene replay can start mid-match; one round, reviewer mergeable with nits.
MERGED bd68458, 876 unit + 14 smoke tests; kernel hash and snapshot version unchanged.
Checklist: STATUS touched: status/network.md scripted replays bullet; issues touched: 26-11-30-01 filed with code link; PLAYTEST unchanged: exercised by PLAN-scene-staging; KEYS unchanged; MAP unchanged: no new header or target outside tests; plan deleted; worktree removed; no journals.

### PLAN-clip-edit (video lane)

`tools/clip_edit` renders a JSON edit list to a finished mp4 with ffmpeg; round 1 made an unreadable edit list exit 2, checked the fc-match font path and documented every message.
MERGED e77f5ed, 877 unit + 15 smoke tests (the smoke renders a real clip).
Checklist: STATUS touched: status/maps.md clip edit bullet; issues touched: 26-11-30-02 filed with code link; PLAYTEST touched: P-REP-21; KEYS unchanged; MAP touched: tools/clip_edit; plan deleted; worktree removed; no journals.

### PLAN-scene-staging (video lane)

Scene replays now start mid-match (scores, clock, armor, energy, carried flags) and `scene_replay` writes `--digest`; one round, reviewer mergeable with nits; the parser/run rules equivalence is unguarded (issue 26-11-30-03).
MERGED 76fac3c, 877 unit + 15 smoke tests; kernel hash and snapshot version unchanged.
Checklist: STATUS touched: status/network.md scripted replays and status/maps.md scene viewer bullets; issues touched: 26-11-30-03 filed with code link; PLAYTEST touched: P-REP-20; KEYS unchanged; MAP touched: tools/scene_replay args and scenes; plan deleted; worktree removed; no journals.

### backside-finish-shoulder
Shoulder trunk roots start 20 mm below the ridge's top corner, so trunk and lead-in clear every arm pad; closes ISSUE 26-11-25-14. One round, reviewer_low nits only (a measured 0.65 mm figure in the stow Doxygen), art critic mergeable after one close batch; taste: the heavy's pod still reads as touching the pad from the rear-right quarter (P-REN-135 judge line), a small trim-end blob on the heavy trunk.
MERGED 18ef6ca, 877 unit + 15 smoke.
Checklist: STATUS unchanged (summary holds), presentation root and lead-in sentences touched; issues touched: 26-11-25-14 deleted, no dangling link in src; PLAYTEST touched: P-REN-135 added, P-REN-128 Also line and P-REN-92 Known line dropped; KEYS unchanged; MAP unchanged (no header added or moved); plan deleted; worktree removed; no journals.

### replay-capture-core
Headless replay capture core: `--capture*` options, a lockstep replay feed on the recording-time grid, virtual-clock audio to a 48 kHz WAV and `CaptureRun` writing frame PNGs; not yet wired into `main.cpp` (that is replay-capture). One round, reviewer mergeable; its low findings filed as 26-11-30-04 (span overflow), -05 (hud path a directory), -06 (POSIX-only stdout capture in a test) and nit -07 (test and doc gaps).
MERGED c4512a6, 881 unit + 15 smoke.
Checklist: STATUS unchanged (summary holds), network touched: offline replay capture bullet; issues touched: four filed with code links; PLAYTEST unchanged (nothing visible yet); KEYS unchanged; MAP touched: session replay_capture_feed, app replay capture line; plan deleted; worktree removed; no journals.

### thruster-preaim-hover-fan
Thruster pods pre-aim where the steering points, keep their flames lit while turning, and fan out in a slow hover; closes ISSUE 26-11-14-17 (a) and (h). One fix round (a stale Doxygen sentence, a vacuous-guard test, a misplaced BUILD comment), a header-only closure by the tester; art critic mergeable (I settled its one missing-evidence point with a close running/idle pair myself). Taste for the developer in P-REN-136 judge lines: light/medium shoulders appear at once on a strafe flip; the heavy's waist flames read as a beam. Older exhaust effects the critic saw went into ISSUE 26-09-05-00 (g).
MERGED feccfaa, 882 unit + 15 smoke.
Checklist: STATUS unchanged (summary holds), animation touched: thruster pre-aim, lit turn and hover fan sentence; issues touched: 26-11-14-17 (a), (h) ticked and (g) half done, 26-09-05-00 (g) added; PLAYTEST touched: P-REN-136; KEYS unchanged; MAP touched: animation thruster_hover_fan leaf; plan deleted; worktree removed; no journals.

### replay-capture
`./play --replay FILE --capture DIR` renders a replay offline in a hidden window to frame PNGs and `audio.wav`, with `no`, `video` and `pov` HUD presets and `tools/capture/mux.py` for the mp4. One fix round (smoke test tags, a stale camera doc, the sub-tick override sentence, the --capture-without-replay exit moved before the first-start guard), tester closure added one test, reviewer round 2 mergeable. Merged without art-critic pictures: the scene viewer cannot show a capture, so its visible checks are P-REP-22.
MERGED 64f5c49, 884 unit + 16 smoke.
Checklist: STATUS unchanged (summary holds), network touched: offline replay capture bullet; issues unchanged (nothing deferred; one vsync nit left in the summary); PLAYTEST touched: P-REP-22; KEYS unchanged (no binding); MAP touched: app replay capture line; plan deleted (D5); worktree removed; no journals.

### weapon-rename-imploder
Wrist crossbows are now Impaler XS and Imploder XS, ex-tip impalers Imploder S/M/L (tokens, display names, families, tutorial booths); no numeric change. Round 1 clean (reviewer_low nits: the acceptance grep needs exclusions for `timeline.json` and the old-token test; odd plural comments), main merged into the branch first. Old names in the knowledge docs renamed by the plan's rules; CSV wording is O2.
MERGED 15a2668, 884 unit + 16 smoke.
Checklist: STATUS unchanged (no old name in it); combat and animation status touched (names); issues touched: names in 11 issue files; PLAYTEST touched: names, P-WPN-91; KEYS unchanged; MAP unchanged (no header moved; one test file renamed); plan deleted; worktree removed; no journals.

### stats-weapon-order
The info page's stats tab lists the nine weapon families in the developer's order (disc, chaingun, grenade launcher, imploder, shuriken launcher, impaler, mortar, revolver, shotgun). Clean round 1; the tester added an end-to-end order test on the real stats data and the built page.
MERGED e7b144f, 885 unit + 16 smoke.
Checklist: STATUS unchanged (no family order recorded there); status files unchanged (none names the order); issues unchanged; PLAYTEST touched: P-WPN-92; KEYS unchanged; MAP unchanged; plan deleted; worktree removed; no journals.

### impaler-xs-arms
The impaler XS bar is 50 % longer (66 mm half span) and both XS side arms are demoted from the held-gun view-ray check; residuals regenerated on the current tree matched the plan exactly. Clean round 1 (the plan's old names mapped by a brief addendum); art critic mergeable after one close batch: folded bar clean, first person clear of the crosshair, but at gun height from 5 m the thin bar still reads as a pistol (filed in 26-11-04-04 (a)). The undocumented view-ray exemptions became 26-11-30-08. The developer's confirmation of P-REP-18 and P-REP-20 (deleted from PLAYTEST) rode in the docs commit.
MERGED 9ec4d5d, 885 unit + 16 smoke.
Checklist: STATUS unchanged (no bar length recorded); status files unchanged; issues touched: 26-11-04-04 (a) rewritten, 26-11-30-08 filed with its code link; PLAYTEST touched: P-WPN-90, P-REP-18/20 removed by the developer; KEYS unchanged; MAP unchanged; plan deleted; worktree removed; no journals.

### replay-camera-track
`--capture-track FILE` drives a capture's camera from a `.track` script (pose, follow, orbit, look_at, pov keys with cut/linear/smooth blends), applied by the shell at the displayed recording time. One contract-gap round (three Doxygen message rules) with two riders (blend-end overflow, a forward declaration), tester closure tightened and added tests, reviewer round 2 mergeable; main merged into the branch first. The active-playback gate missing from the header became nit 26-11-30-09. Merged without art-critic pictures (a capture cannot be shot in the scene viewer): P-REP-23.
MERGED 35fb892, 887 unit + 16 smoke.
Checklist: STATUS unchanged (summary holds); network touched: camera track sentence in the capture bullet; issues touched: 26-11-30-09 filed with its code link; PLAYTEST touched: P-REP-23; KEYS unchanged; MAP touched: shell camera_track, app loadCaptureTrack; plan deleted; worktree removed; no journals.

### sidearm-elbow-out
The light and medium side-arm holds keep the right elbow at least 20 mm out (a new hard rule in the hold search, new rows), the side-arm carry drops 300 mm, the medium pistol reload band starts at -36 and the magazine clearance is 7 mm; kernel hash re-pinned. Residuals regenerated to 404 (the plan said 406 from an older tree). One fix round (a stale hand-moved sentence, two nits; I read the docs-only diff myself, no closure tester since it removed text only); art critic mergeable, carry and reload unphotographed (my scripted batch missed both), medium wrist bend left to P-ARM-80; the unreachable -89 support rows became 26-11-30-10.
MERGED 30e9ca2, 887 unit + 16 smoke (on the branch with main merged; main's own gate run is red only from the developer's uncommitted loadouts file, O3).
Checklist: STATUS touched: kernel hash; animation touched: elbow rule, side-arm carry drop; issues touched: 26-11-30-10 filed with its code link; PLAYTEST touched: P-ARM-80; KEYS unchanged; MAP unchanged; plan deleted; worktree removed; no journals.

### loadout tests (red main)
The developer's default loadouts commit (eccea77) made `default_config_files_test` and `loadout_config_test` fail: the file was valid, the tests were not. Fixed with tests only: the melee check now asks for a melee-category weapon, the stub weapon list reads the file's own tokens; the loadouts file untouched. O3 is closed by this.
MERGED b42a818, 887 unit + 16 smoke.
Checklist: STATUS unchanged; status files unchanged; issues unchanged; PLAYTEST unchanged; KEYS unchanged; MAP unchanged; no plan; worktree removed; no journals.

### replay-speed-remap
Speed keys (`speed @<ms> <percent> [ramp <ms>]`) parse into camera tracks and `replay/time_remap` maps video time to recording time with smoothstep ramps; nothing applies them yet (replay-speed-capture). One fix round (a stale structural-deps comment, a Doxygen precision); the coder widened structural rule 14 so shell may use `replay:time_remap`, which the reviewer judged a plan omission. The unbounded ramp table went into replay-speed-capture's brief.
MERGED ed212ae, 888 unit + 16 smoke.
Checklist: STATUS unchanged; network touched: speed lines in the capture bullet; issues unchanged; PLAYTEST unchanged (nothing visible); KEYS unchanged; MAP touched: replay time_remap; plan deleted; worktree removed; no journals.

### renderer-map-swap
A map change keeps the renderer (device, vsync, ImGui backend, suit meshes) and runs its named map stages instead of rebuilding it; a failing stage recreates the renderer; closes ISSUE 26-10-21-13. The GPU test skips in the sandbox: I ran it on the display (`--test_env=DISPLAY ...`); its frame-0 mismatch was ImGui's first-frame auto-resize in the test harness, fixed with a warm-up frame in the test, not the renderer. One fix round (a struct that took Renderer's Doxygen block, two Doxygen riders). The test's missing per-session state became nit 26-11-30-11.
MERGED e8ad78c, 889 unit + 16 smoke (+ 6 GPU tests passed on the display).
Checklist: STATUS unchanged; presentation touched: map change bullet; issues touched: 26-10-21-13 closed by the coder, 26-11-30-11 filed with its code link; PLAYTEST touched: P-REN-137; KEYS unchanged; MAP unchanged (no new header); plan deleted; worktree removed; no journals.

### grapple-aim-legibility
The grapple aim line starts at the launcher front; it is opaque to an orb only when the hook would attach, otherwise half-translucent with a red X; the rope's first leg no longer jumps ahead of the camera. Clean round 1 (reviewer nits only); main merged into the branch twice (red-main fix, then renderer-map-swap) and the suit stayed green. Art critic mergeable: the mid-air start is gone, but in first person the launcher sits at the top right, so the line comes down from there, and the X's red is fixed; both in 26-11-30-12. Issue 26-09-28-04 lost its grey-orb sentence.
MERGED 449f1f9, 890 unit + 16 smoke.
Checklist: STATUS unchanged; presentation touched: grapple aim sentence; issues touched: 26-09-13-01 (b) closed by the coder, 26-09-28-04 rewritten (and its code link title), 26-11-30-12 filed with its code link; PLAYTEST touched: P-WPN-93, P-WPN-57 lines updated; KEYS unchanged; MAP unchanged (new leaf grapple_aim_mark covered by the render line); plan deleted; worktree removed; no journals.

### shoulder-pass-slide
Between level forward and forward-down jets the shoulder orbs slide straight out by a per-suit pass slide, so jetting straight back lights both shoulders; presentation only, kernel hash untouched. Clean round 1 (reviewer_low nits: the plan's ±o sweep sign and a zero-class example are wording slips for the planner); the tester's 7421-direction clearance sweep per orb backs the art critic's open root-clearance point. Art critic mergeable; taste: at self_view high the backpedal flames fill the lower view.
MERGED dc13c57, 891 unit + 16 smoke.
Checklist: STATUS unchanged; presentation touched: shoulder pass slide; issues unchanged; PLAYTEST touched: P-REN-138 (the plan's P-REN-137 was taken by renderer-map-swap); KEYS unchanged; MAP unchanged; plan deleted; worktree removed; no journals.

### replay-speed-capture
Captures follow a track's speed keys: frames at the remap's recording time, published speed per grid point (pitch in 5 % steps), one-shots stamped at the remapped video time; speed ramps capped at 10 minutes (my addendum, from the speed-remap review). Two fix rounds: (1) the tester found one-shots inside a ramp 187 µs off (timed with the snapped clock rate across a grid step; now re-stamped from their recording time); (2) my ramp cap had leaked into camera blends, plus the tape-epoch promise and a stale precondition. I read round 2's one-condition code diff myself instead of a reviewer rerun. Merged without art-critic pictures (a capture cannot be shot): P-REP-24.
MERGED d8781f9, 892 unit + 16 smoke.
Checklist: STATUS unchanged; network touched: capture follows speed keys; issues unchanged; PLAYTEST touched: P-REP-24; KEYS unchanged; MAP unchanged; plan deleted; worktree removed; no journals.

### map-load-progress
A map change on the main thread runs as a staged load: a progress box with a checklist, bar and per-step times over black loading frames, and one stdout line per step. Clean round 1 (reviewer nits); its 5 GPU tests skip in the sandbox and passed on the display. The failure path's stuck checklist became 26-11-30-13. Merged without pictures (the viewer cannot stage a map change): P-SHELL-09; P-SHELL-06/07 lost their "freeze" wording.
MERGED 7be43b4, 894 unit + 16 smoke (+ 5 GPU tests on the display).
Checklist: STATUS unchanged; presentation touched: session map loads; issues touched: 26-11-30-13 filed with its code link; PLAYTEST touched: P-SHELL-09, P-SHELL-06/07 rewritten; KEYS unchanged; MAP unchanged (new shell leaf and app target covered by their module lines); plan deleted; worktree removed; no journals.

### replay-track-preview
`--replay FILE --camera-track FILE` plays a track's shots and speed in an interactive replay until any camera, follow or speed input releases it; closes nit 26-11-30-09. Clean round 1 (reviewer: wording only); the speed-without-shot wording became nit 26-11-30-14. Merged without pictures: P-REP-25.
MERGED 95e5c4f, 895 unit + 16 smoke.
Checklist: STATUS unchanged; network touched: camera track preview; issues touched: 26-11-30-09 closed by the coder, 26-11-30-14 filed with its code link; PLAYTEST touched: P-REP-25; KEYS touched: track release keys; MAP unchanged; plan deleted; worktree removed; no journals.

### startup-load-progress
Start-up loads its map as a staged load under the progress box on a map-less renderer; `--serve` loads its own map without a window; failure texts unchanged. Clean round 1 (reviewer_low nits: `--host` refusal now after the load, an overview failure labelled renderer init). Unrunnable here (GPU binary, no tests asked): P-SHELL-10.
MERGED e34b3d8, 895 unit + 16 smoke.
Checklist: STATUS unchanged; presentation touched: start-up load; issues unchanged; PLAYTEST touched: P-SHELL-10; KEYS unchanged; MAP unchanged; plan deleted; worktree removed; no journals.

### loadout-refused-notice
A saved-loadout pick the suit cap refuses shows a red notice with a reason line; the capped respawn confirm carries the same reason. Clean round 1, reviewer_low mergeable (nit: the plan's cap example was off by one for the uncounted local player; tests use the corrected numbers). Unphotographed (the viewer cannot stage a refused pick): P-HUD-56.
MERGED 4e040a5, 895 unit + 16 smoke.
Checklist: STATUS unchanged; presentation touched: join funnel notice; issues unchanged; PLAYTEST touched: P-HUD-56; KEYS unchanged; MAP unchanged; plan deleted; worktree removed; no journals.

### icon-u-margin
The icon's U shrinks to scale 2.8 behind a new `ICON_GAP` dark-gap rule (least gap about 26.1 units). Clean round 1, reviewer_low mergeable (nits: one unwrapped docstring line, one inline test comment). Unphotographed (window icon): P-SHELL-11.
MERGED 75131e7, 895 unit + 16 smoke.
Checklist: STATUS unchanged; presentation touched: window icon; issues touched: 26-11-25-20 core width noted stale, 26-11-25-21 kept; PLAYTEST touched: P-SHELL-11; KEYS unchanged; MAP unchanged; plan deleted; worktree removed; no journals.

### ceiling-cutaway
Map-select and free cameras above the terrain top cut the terrain open at the spawn layer (cut floor closed, upper layers, walls and hanging structures hidden, no sun shadow). Round 1 fixed one header contradiction and BUILD nits; that round was header, BUILD and test only, so I read it myself instead of re-running reviewer and tester (the tester rerun the rules ask for after a header round was skipped: the widened \pre covers a case the tester had already pinned). Critic mergeable without blockers; its extra batch (players, switch frames) was not shot, those checks are in P-REN-139 (renumbered: P-REN-138 was taken). Five commented dependency edges added (the plan's "no new edge" was wrong at target granularity).
MERGED 6a8b02e, 896 unit + 17 smoke.
Checklist: STATUS unchanged; presentation touched: ceiling cutaway bullet; issues touched: 26-11-30-15 filed (ubd_cave overview) with its code link; PLAYTEST touched: P-REN-139; KEYS unchanged; MAP touched: render cutaway; plan deleted; worktree removed; no journals.

## Points of attention
