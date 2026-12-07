# Run log: ready plans, 2026-12-06

Next: D30, O8

## Decisions

- D1: Lane order by file overlap: bot-cap-one-source and command-executor-feedback first (disjoint, non-visual); chat-commands-skip-cooldown after bot-cap (both touch chat commands); flag-patch-faint-glow, smooth-slow-motion-rounds and clean-capture-frames one after another (all touch renderer3d_impl.cpp); track-cameras-out-of-walls before advent-02-gameplay-kills (shared advent 02 track files).

- D2: bot-cap-one-source: after the Doxygen-only fix round (GameConfig::bots range) the tester did not rerun; the new claim is the one its two config tests already pin, and the gate was green.
- D3: replay-info-kills: after the fix round (inclusive start bound, gap doc, narrower try/catch) neither tester nor reviewer reran; I read the three-hunk diff and the failing contract test went green unchanged under the full gate.
- D4: replay-info-kills and chat-commands-skip-cooldown merged back to back with one gate run over both (green).
- D5 (planned): flag-patch-faint-glow has no unit-testable change (its test contract says so); no tester runs, reviewer and art critic only.
- D6: flag-patch-faint-glow not merged and set to replan: the critic's blocker (Deep patch clipped to lemon, hue 60 deg vs 42) follows from the plan's design, not the code, so a coder round inside the design cannot pass; issue 26-12-06-04 stays open on main.

- D7: track-cameras-out-of-walls: after the comment-only fix round (FlyTo d = 0 Doxygen, comment placement) the tester did not rerun; the one new claim describes code the reviewer had accepted. The art critic's verdict rested on an extra batch I shot (a follow key inside the flag base) because the shipped tracks never exercise the clip.
- D8: smooth-slow-motion-rounds: accepted two additions beyond the plan's design, both motivated by the critic's blocker: the trail cap is bounded off the view axis (depth²/d), and capped samples are joined by cones instead of drawn as spheres.
- D9: replay-tool-contract-gaps: the tester's follow-up commit carries author email noreply@anthropic.com (the sandbox has no git identity); left as is, no history rewrite.
- D10: clean-capture-frames and advent-02-gameplay-kills run in parallel (disjoint files: app/render/HUD vs tools/capture/advent/02/).
- D11: advent-02-gameplay-kills: accepted the coder's four deviations (held pose key at the kill, clip B to 211055, capture frames 58-62 cut, a kill-feed-only HUD set); reviewer and critic agreed. No tester (no code).
- D12: spectator-pov-hud: merged over the art critic's minimap/compass blocker; a capture with the binary before the change showed no minimap either, and the compass needs the viewer's own body, so both were filed (26-12-06-19) rather than sent back; the clipped queue text was clipped before too (26-12-06-18).
- D13: committed PLAN-spectator-speed-hud-keys and PLAN-spectator-free-fly-keys (ready, untracked, untouched for over an hour) and ran them in sequence; speed-hud-keys merged without an art critic (the HUD toggle cannot be captured), its visible checks in P-REP-37.
- D14: committed PLAN-flag-touch-line once its file was unchanged for 20 minutes (watcher rule) and ran it.
- D15: dropped gameplay Q3 (spare S4) after the art critic blocked it (victim lands before the hit, doubled body, "ROUND OVER"); section 8.05 s with two quick kills; judged the cut-only fix round myself.
- D16: accepted the frame-rounding overshoot of clip_edit (filed 26-12-06-26).
- D17: accepted the raindance capture clip ending 180 ms after the capture (bot enters the tower); the longer hold filed as 26-12-06-27.
- D18: no P-VIS-12 step for logo-still-colour; the art critic measured its checks (one hue, centred, default pixel-identical to the logo).
- D19: applied the art critic's measured raindance values (fill alpha 0.6, the plan's floor) as fix round 1.
- D20: raindance-green took P-MAP-121; PLAN-stalactite-improvements, which also named 121, gets P-MAP-123 (122 is reserved by PLAN-stalactite-small).
- D21: stalactite wedge got the ceiling's faded tone in fix round 1; its texture and edges need render code (filed 26-12-06-30), merged without that.
- D22: sent the reviewer's derived-field and units findings as a fix round instead of filing them, since PLAN-stalactite-small builds on the Layout surface.
- D23: merged stalactite-layout-refactor without a second reviewer run; the round was a byte-identical restructuring checked by the gen check test.
- D24: rewrote P-CFG-50 to use a copy of configs/ instead of an empty mktemp dir, which holds no tutorial set (filed as an issue).
- D25: merged stalactite-small with the docstring-only fix round read by me instead of a second reviewer run; the tester confirmed its pins against the new contract rows.
- D26: left the two pre-existing untested contract items (spawn notch polygon, chute plateau limit) unfiled; the reviewer rated them nits that predate the branch.
- D27: rendered the advent shenanigans clips myself outside the sandbox (the coder has no display), with an untracked ./play link in the worktree.
- D28: judged fix round 2 (two camera reframes) from the re-render myself instead of a third critic run; both blockers closed at the named frames.
- D29: rendered video 2's green sections and the final 02.mp4 myself outside the sandbox (coder has no display); the coder added the assembly smoke test to the root //:smoke list at my request, outside the plan's file list.

## Open points

- O1 (answered: accepted for now, filed as issue 26-12-06-09; O3 handed to the planner session): the host verifies no uid, so a client announcing another player's uid can stretch that player's chat silence (as it can for mutes and bans; the plan accepted it). Say if you want an issue file.
- O3: flag-patch-faint-glow needs a new design for the patch glow (below-threshold emissive like the flag marks, or a dark shade under k_faint like the eye orbs); measurements in the plan's Open questions. Branch worktree-agent-a38c771a40196dcab is kept: the k_faint change is an improvement over pure white if you want it merged as is.
- O4: advent 02 gameplay, kill A: the critic finds the 115 m impaler kill does not read (target about 18 px at 720p, no visible death, feed line 0.6 s). Keep it, or have the planner pick other footage (a look_at capture of agent 0 at 104000-104200 would show whether a body and death are drawn there). Also: the blast hides the death (camera inside it for 22 frames); the section needs a re-render now that captures lost the spectator strip. Decided by the developer: replace the impaler kill with more midair kills (mid to high distance, non-trivial relative velocity, shorter cuts fine) and re-probe the raindance route; sent to the planner.

## Plans
- O6: advent shenanigans 04: about two thirds of the clip shows imot as a speck on black sky (fall and 400 % climb); fixing it needs the plan's frozen key times or key types changed (a follow from above during the fall, the follow key moved to ~165900). Amend, or accept?
- O7: advent titles and ad are mint green against each video's logo colour (critic taste item); keep, or tint them with the logo colour? Judge in P-REP-40.

### command-executor-feedback
A failed kick or move now answers the sender, bot adds resolve against the running mode, and a batch of bot joins reads as one feed line. Coder_low, tester and reviewer_low in one round, no fix round; reviewer nit: the "add bots" Doxygen names `entries` and `resolvedRoster(entries)` for one call.
MERGED e7bdd8e, 924 unit + 20 smoke targets green (tester added ~22 tests).
Checklist: STATUS touched: network chat-commands bullet; issues touched: nit-26-12-06-07 filed (matchEvents doc), 26-11-05-10 and 26-11-24-03 closed by the coder; PLAYTEST touched: P-HUD-59; KEYS unchanged: no binding; MAP unchanged: no header added or moved; plan deleted; worktree removed; no journals.

### bot-cap-one-source
`k_max_bots` and `teamPlayable` live once in `unbound/game/`, and the cap refusal reads "present or queued". One Doxygen-only round closed a confirmed contract gap (bots range); main was merged into the branch first, which deleted the chat-command-polish issue both A5 plans emptied.
MERGED 7aff06f, 20/20 test targets green (tester added 10 tests).
Checklist: STATUS unchanged: the network bullet names no cap wording; issues: 26-11-24-02 and 26-09-28-22 closed, no dangling link; PLAYTEST unchanged: plan has none; KEYS unchanged; MAP touched: `//unbound/game` bot_limit, team_playable; plan deleted; worktree removed; no journals.
### replay-info-kills
`replay_info --kills FILE` prints one line per recorded kill with weapon, midair, flight, feet gap and speeds from the world 100 ms before. One fix round: a kill stamped exactly at the replay start was dropped (tester caught it). The plan's smoke became a unit test that writes its own replay (the named smoke writes no file); the acceptance window 520000-521000 ms holds no kill, the nearest is 523430 ms.
MERGED fca8134, 20/20 test targets green.
Checklist: STATUS touched: network replay bullet (--kills); issues unchanged; PLAYTEST unchanged: plan has none; KEYS unchanged; MAP touched: replay kill_list, replay_info usage; plan deleted, runway T1 set merged; worktree removed; no journals.

### chat-commands-skip-cooldown
Command lines neither wait for nor advance the chat cooldown on host or client, and a uid keeps its cooldown across reconnect and map change. No fix round; reviewer nits: VoteRig::sayLater still waits out the cooldown (filed), loose reply check in one renamed test.
MERGED 66acc46, 20/20 test targets green.
Checklist: STATUS touched: network chat-commands bullet (cooldown); issues touched: nit-26-12-06-08 filed, 26-11-03-17 and 26-10-26-02 closed by the coder; PLAYTEST touched: P-NET-41; KEYS unchanged; MAP touched: world chat_line_rated; plan deleted; worktree removed; no journals.
### flag-patch-faint-glow (not merged)
The patch now glows at k_faint, but the art critic measured clipped lemon (255,255,219) instead of Deep yellow at 2 and 6 m; no glow level can pass on this colour, so the plan went back to replan with the numbers. Reviewer: mergeable as code; no tester (nothing unit-testable).
Checklist: STATUS, PLAYTEST, KEYS, MAP unchanged (nothing landed); issues unchanged (26-12-06-04 stays); plan set to replan; worktree and branch kept for the planner.

### track-cameras-out-of-walls
Capture-track follow, orbit and chase eyes are pulled in along the line to their target until clear (250 mm). One comment-only fix round. The art critic found the fix works where the bot is between eye and wall but overshoots past the bot when the wall is beside or behind it (filed 26-12-06-10).
MERGED 54eb652, 928 unit + 20 smoke green.
Checklist: STATUS touched: network capture-track bullet; issues touched: 26-09-30-07 and 26-09-30-41 trimmed, 26-12-06-06 rewritten to the default camera, 26-12-06-10 filed; PLAYTEST touched: P-REP-36; KEYS unchanged; MAP unchanged (no new header); plan deleted; worktree to remove.

### replay-tool-contract-gaps
Replay, capture and scene-tool headers state their contracts; capture-from/to overflow guard. One header-only contract-gap round, tester reran; main merged into the branch first.
MERGED a1e0158, 928 unit + 20 smoke green.
Checklist: STATUS unchanged: no behaviour change; issues: eight closed by coder and tester; PLAYTEST, KEYS, MAP unchanged; plan deleted; worktree to remove.

### smooth-slow-motion-rounds
Rounds and a retracting grapple cord draw at the frame's pose time; trail samples are capped at 8 px on screen and joined into one line. One fix round (helper reuse, dotted trail, off-axis width); the critic needed three batches before the throw and the retract were on camera.
MERGED 93135e6, 929 unit + 20 smoke green.
Checklist: STATUS touched: presentation rounds bullet, maps scene-viewer pitfall; issues touched: 26-12-06-05 rewritten, 26-11-05-03 trimmed, 26-12-06-11/-12/-13 filed; PLAYTEST touched: P-REN-144, stale ISSUE 26-11-16-16 line removed; KEYS unchanged; MAP touched: render pose_fraction; plan deleted; worktree to remove.

### clean-capture-frames
The spectator queue line is a HUD element of its own (left out of the capture presets), a HUD set with nothing enabled draws a clean picture, and frame 0 already shows every HUD window. No fix round; the queue line's placement is unphotographed (the scene viewer cannot stage a spectator).
MERGED e972b13, 929 unit + 20 smoke green.
Checklist: STATUS touched: presentation HUD bullet (queue element), network capture bullet (warm-ups, clean picture, regular-file check); issues touched: four closed by the coder, 26-08-04-02 reworded, 26-12-06-14 and -15 filed; PLAYTEST touched: P-REP-35, one stale line reworded; KEYS unchanged; MAP unchanged (no new header); plan deleted; worktree to remove.

### advent-02-gameplay-kills
gameplay.mp4 (7.0 s) shows the 115 m impaler kill and the 90 m disc kill with ride, orbit, death and blast. No code; reviewer and art-critic-ultra both mergeable; the critic's should-fix items are footage and engine defects (O4, issues).
MERGED 6e25869, 929 unit + 20 smoke green.
Checklist: STATUS unchanged: no behaviour change; issues touched: 26-12-06-05 extended, 26-12-06-16 and -17 filed; PLAYTEST touched: P-REP-34 gameplay line and re-render note; KEYS, MAP unchanged; plan deleted; worktree to remove.

### spectator-pov-hud
A first- or third-person follow (replay, spectator, kill cam) draws the player HUD layout with no spectator rows and HUD clicks ignored; the queue line sits left of the score in both layouts. No fix round; reviewer_low mergeable, art critic blocker filed as pre-existing (D12).
MERGED efc05e5, 929 unit + 20 smoke green.
Checklist: STATUS touched: presentation HUD bullet; issues touched: 26-12-06-15 closed, 26-12-06-18 and -19 filed; PLAYTEST touched: P-REP-35 step 1 rewritten; KEYS, MAP unchanged (no binding, no new header); plan deleted; worktree removed.

### flag-patch-faint-glow
The flag patch is drawn self-lit in its team's effect hue (DEEP amber, CORE teal) below the bloom threshold, with no halo; issue 26-12-06-04 closed. No fix round; reviewer and art-critic-ultra both mergeable; taste notes for the developer: CORE's patch is brighter than canonical teal (mint), flat up close, a 6 px dot at 100 m.
MERGED 0b1218a, 929 unit + 20 smoke green.
Checklist: STATUS touched: presentation scene-light bullet; issues touched: 26-12-06-04 closed by the coder, 26-12-06-20 filed; PLAYTEST touched: P-REN-34 rewritten, P-REN-145 added; KEYS, MAP unchanged; plan deleted; worktree removed.

### replay-rounds-from-muzzle
An opened replay is back-filled: remote rounds recorded late now fly from the muzzle (5601 insertions on the drop client file, none on server files, as expected); `interpolateWorld` shows b-only rounds from their spawn tick; new `replay_enrich` tool. No fix round; reviewer and art critic mergeable; 26-12-06-05's symptoms unchanged (not in scope).
MERGED 70d7498, 932 unit + 20 smoke green.
Checklist: STATUS touched: network replay bullet; issues touched: 26-12-06-21 filed (Doxygen nit); PLAYTEST touched: P-NET-42 added; KEYS unchanged (no binding); MAP touched: replay round_backfill.hpp and replay_enrich; plan deleted; worktree removed.

### spectator-speed-hud-keys
Six spectator bindings: Q/E/X/Z drive replay and live-rewind speed, R hides the whole HUD, Left Alt is the fly-boost binding the next plan reads. One contract-only round (stepShell names ToggleSpectatorHud; not counted); reviewer_low mergeable; no pictures (the toggle cannot be captured).
MERGED a7133f6, 932 unit + 20 smoke green.
Checklist: STATUS touched: presentation HUD bullet; issues touched: 26-12-06-22 filed (older contract gaps); PLAYTEST touched: P-REP-37; KEYS touched: five rows; MAP unchanged (no new header); plan deleted; worktree removed.

### spectator-free-fly-keys
Free fly runs on the player's movement bindings plus the boost binding, playback keys win in a replay or live rewind, a move key leaves a follow, C returns at once; ISSUE 26-09-30-30 closed. One contract-only round (four stepShell/updateWatching sentences, not counted) with closure tests; reviewer mergeable; no pictures (key behaviour; P-REP-38).
MERGED 7e7029d, 934 unit + 20 smoke green.
Checklist: STATUS touched: presentation HUD/spectator bullet; issues touched: 26-09-30-30 closed by the coder, 26-12-06-23 filed; PLAYTEST touched: P-REP-38; KEYS touched: free-fly rows; MAP touched: shell fly_keys.hpp; plan deleted; worktree removed.

### flag-touch-line
A flag grab, return or capture needs a clear line through the map; players, deployables and rounds never block; kernel hash unchanged; raindance_t1 route re-searched (captured). No fix round; reviewer mergeable with nits; no pictures (rule only).
MERGED f699a55, 935 unit + 20 smoke green.
Checklist: STATUS touched: combat flag bullet; issues touched: 26-12-06-24 filed (advent raindance clip, survey, doc nits); PLAYTEST touched: P-WPN-94, P-REP-34 note; KEYS unchanged; MAP touched: physics flag_line.hpp; plan deleted; worktree removed.

### advent-02-gameplay-midairs
Two quick disc midair kills (raindance 47 m, drop 48 m) replace the impaler clip; clip B now orbits with the victim against the sky and holds outside the blast; 8.05 s. One fix round (Q3 dropped); reviewer mergeable; critic blocked Q3 only, Q1/Q2/clip B stand with should-fix on eye height.
MERGED 9749e99, 935 unit + 20 smoke green.
Checklist: STATUS unchanged (capture files only); issues touched: 26-12-06-25 (eyes look down), 26-12-06-26 (clip_edit total); PLAYTEST touched: P-REP-34 gameplay lines; KEYS unchanged; MAP unchanged (no headers); plan deleted; worktree removed.

### advent-02-raindance-clip
The raindance third of the feature section is re-shot on the re-searched route (grab on top of the stand, capture at the tower door); the capture clip ends 0.18 s after the capture because the orbit follows the bot through the door. No fix round; reviewer and critic mergeable.
MERGED 0964a3d, 935 unit + 20 smoke green.
Checklist: STATUS unchanged (capture files only); issues touched: 26-12-06-24 cut to survey and Doxygen, 27 (capture tail), 28 (carried flag trails a fast grab), 29 (score lags capture) filed; PLAYTEST touched: P-REP-34; KEYS unchanged; MAP unchanged; plan deleted; worktree removed.

### logo-still-colour
`make_logo_anim.py --still OUT.png [--color HEX]` renders the finished logo as one PNG in one glow colour; the default is pixel-identical to the logo. No fix round; tester, reviewer and critic clean; coder and tester commits carry a placeholder author (sandbox hid the git identity).
MERGED 5d9fefc, 935 unit + 20 smoke green.
Checklist: STATUS touched: presentation logo bullet; issues unchanged (none found); PLAYTEST unchanged (critic measured P-VIS-12); KEYS unchanged; MAP unchanged (no new module); plan deleted; worktree removed.
- O5: the advent 02 Q2 quick kill on raindance_ta was rendered with the old brown ground; re-render `gameplay.sh` to match the green map, or keep it.

### raindance-green
The three default raindance maps share one green palette; heights and contours read as well as or better than before at close range, slightly flatter from 600 m. One fix round (critic-measured values); reviewer and critic mergeable.
MERGED f7fd41a, 935 unit + 20 smoke green.
Checklist: STATUS touched: maps raindance bullet; issues unchanged; PLAYTEST touched: P-MAP-121; KEYS unchanged; MAP unchanged; plan deleted; worktree removed.

### stalactite-improvements
Ubd_stalactite: one right-hand ramp turn from the west gangway with a back slope, a deflecting wedge behind each bastion, a 10 % smaller plateau whose 80-stone ring has 8 walk-through gaps, ramp gate at -150°. One fix round (wedge contract wording, probe stats removed, wedge tone); tester rewrote stalactite_map_test; reviewer and critic mergeable with should-fix filed.
MERGED f896f50, 935 unit + 20 smoke green.
Checklist: STATUS touched: maps ubd_stalactite bullet; issues touched: 26-12-06-30 (wedge reads as pillar), 31 (grid-stepped ramp edges); PLAYTEST touched: P-MAP-123; KEYS unchanged; MAP unchanged; plan deleted; worktree removed.

### stalactite-layout-refactor
gen_stalactite.py reads every position, extent and height from one Layout record; derived values are properties; output byte-identical, run time +1 %. One fix round (derived fields, units, nits); no tester or critic (no header, nothing visible).
MERGED 7f42213, 935 unit + 20 smoke green.
Checklist: STATUS touched: maps ubd_stalactite bullet (Layout); issues unchanged (links kept); PLAYTEST unchanged; KEYS unchanged; MAP unchanged; plan deleted; worktree removed.

### tutorial-course-tweaks
The revolver is the tutorial's start gun from the fire step on; leg B's catch tube stands twice a light disc-jump apex plus suit and margin over the pillar top (34 m, top at 70 m). Reviewer and critic mergeable first time; the critic's should-fix (B letter hidden from the closed side) became an issue; nits: the revolver row test checks task or message rather than both, phase loadouts validated for light only, the TUBE_H generator test restates its own formula.
MERGED 35b4ae2, 935 unit + 20 smoke green.
Checklist: STATUS touched: modes tutorial bullet (tube, revolver); issues touched: 26-12-06-32 filed, 26-12-01-12 extended to B's tube; PLAYTEST touched: P-MOD-88; KEYS unchanged (no binding); MAP unchanged (no header moved); plan deleted; worktree removed.

### tutorial-loadouts
New player sets take their loadouts from a shipped tutorial set (Light, Medium, Heavy with the revolver); the veteran choice swaps in default's while unedited; any domain file now takes a name. One test-only fix round (a stale createPlayerSet test); no pictures (browser panel, P-CFG-50). Three reviewer findings filed: 99th-name overwrite, empty config dirs lack the tutorial set, tutorial set writable from the panel.
MERGED df27ec7, 936 unit + 20 smoke green.
Checklist: STATUS touched: config browser-panel bullet; issues touched: 26-12-06-33, -34, -35 filed with links; PLAYTEST touched: P-CFG-50; KEYS unchanged (no binding); MAP unchanged (no header added or moved; new test only); plan deleted; worktree removed.

### stalactite-small
ubd_stalactite_s, a 600 m Stalactite from the same generator, ships in the default and playtest sets; the 900 m map is byte-identical and every map test runs on both maps. One fix round: the contract gained the small map's plateau factor and its absolute values; the tester moved inline comments to doc lines and pinned the closed-joint arc count. Critic mergeable after a second batch (serpentine, ramp turn, bowls).
MERGED fa6bea9, 936 unit + 20 smoke green.
Checklist: STATUS unchanged: no map list names stalactite maps; status/maps.md touched: ubd_stalactite_s bullet; issues touched: 26-12-06-31 extended to the small map's bowl ridges; PLAYTEST touched: P-MAP-122; KEYS unchanged (no binding); MAP unchanged (no header; map source dir only); plan deleted; worktree removed.

### advent-shenanigans
tools/capture/advent/shenanigans.sh with four camera tracks captures the shenanigans sections of advent videos 2 to 5 from the 12-02 drop replay; clips in generated/advent/NN/shenanigans.mp4 with stills. Two critic rounds reframed 02 (orbit phase), 05 (pose from the south-west) and 04 (late follow aimed at imot); the second round I judged from the re-render. Reviewer mergeable first time (nits on still frame numbers, fixed).
MERGED 726199e, 936 unit + 20 smoke green.
Checklist: STATUS unchanged: capture scripts are not in the status docs; issues touched: 26-12-07-01 filed (jet trails) with link; PLAYTEST touched: P-REP-39; KEYS unchanged; MAP unchanged (no header); plan deleted; worktree removed.

### advent-assembly
tools/capture/advent/assemble.py with series.json turns a video's three sections into generated/advent/final/NN.mp4; video 2 assembled at 28466 ms after re-rendering its sections on the green raindance maps. One fix round (fade 0 hard joins, smoke suite entry, docstring gaps); reviewer mergeable with two nits (a section shorter than the fade only fails as "edit.py failed"; ffprobe junk output passes no stderr); critic mergeable, should-fix on the lopsided fade curve filed against clip_edit.
MERGED eb643e8, 937 unit + 21 smoke green.
Checklist: STATUS unchanged: capture scripts are not in the status docs; issues touched: 26-12-07-02 filed (fade curve) with link; PLAYTEST touched: P-REP-40; KEYS unchanged; MAP unchanged (no header); plan deleted; worktree removed.

## Points of attention
- Plans that list personal config files (`configs/tumi.*.cfg`, `tester.*.cfg`) as shipped mislead coders; those files are untracked. Planners should check `git ls-files` before naming them.
- Contract gaps keep surfacing on shell plans (`stepShell` is the contract for many rules wired in `shell.cpp`): two of the last three plans needed a contract-only round. Planners could write the `stepShell` sentences into the API sketch.
- The scene viewer cannot stage a spectator or press a key, so HUD-toggle and spectator-layout plans merge on tests and playtest steps; replay captures with `--capture-hud` covered the follow HUD instead.
- Comparing a branch capture with main's `bazel-bin` binary settled two "is it pre-existing?" questions in minutes; worth doing before sending a critic blocker back.
- A stray `docs/issues/.claude/` directory reappears and fails `check_docs_refs`; removed before each gate.
- `.git/config` in the main checkout is 0 bytes with a stale read-only `.git/config.lock` (since 12:47); git ran on defaults all run. Needs the developer.
- Lane binding: a worktree session cannot `git worktree remove` another worktree (refused); cleanup waits until the session is back on main.

## Developer answers
- O5: re-render the advent 02 Q2 kill on the green raindance_ta (handed to the planner with the video 2 assembly).
- O6: judged by the developer on the render; 04 is done when a static ground-based camera catches the jet-down trail and the bounce itself.
- Jet trails hiding circling players are by design; issue 26-12-07-01 withdrawn.
