# VGS runway: labels, box style, timer

Next: D11, O5

Plans in order: PLAN-vgs-labels, PLAN-vgs-box-style, the on-screen timer (PLAN-vgs-timer-data, PLAN-vgs-timer-boxes), then the voice packs (PLAN-vgs-voice-standin, PLAN-vgs-voice-packs, PLAN-vgs-voice-import-t2).

## Decisions (D)

- D1: PLAN-vgs-labels and PLAN-vgs-box-style run one after the other, as both plans ask; they share `app/shell_panels.cpp` (`drawVoiceMenu`), so the file sets are not disjoint.
- D2: The art critic's pre-existing "should-fix, for filing" on PLAN-vgs-labels' shots (centre flag announcements over the suit's head in the follow camera, the third line dark green) is not filed: the dark line is the announcement fade (`ui/flag_announcement.hpp` `k_announce_fade_s`) and the centre placement is the design; the viewer's third-person camera puts the suit there.
- D3: PLAN-vgs-timer-data runs as a second lane beside PLAN-vgs-box-style (it calls itself independent of box-style, draws nothing, and shares only `render/BUILD.bazel`, different targets); PLAN-vgs-timer-boxes waits for both.
- D4: The art critic's should-fix on PLAN-vgs-box-style (1080p bars 138 px against the plan's 282) is not a defect: the fit runs only at first start (`serve/first_start.cpp`) for the player's resolution, and the scene viewer draws the shipped file unfitted, as it drew 168 before; status and P-HUD-58 say so.
- D5: PLAN-vgs-box-style merged after one Doxygen-and-html round (the reviewer's "wrapped at spaces" left in the `drawVoiceMenu` brief, the team-colour comments for `voice_menu`, the config page's `color` row), judged by the orchestrator from the diff and the tester's re-check, without a second review; `main` (with timer-data) was merged into its branch first and the suite ran there.
- D6: An uncached `//:smoke` on `main` (56946cb), run with no other build, failed `region_test` (timeout) and `collision_performance_test` (25.9 ms against 10); both pass alone uncached (70 s, 4.6 ms). Treated as the suite's own parallel load, not a red `main`, and added as item (f) to ISSUE 26-09-19-08 with a link at `region_test`; this series touched neither area.
- D7: PLAN-vgs-voice-standin runs as a second lane beside PLAN-vgs-timer-boxes. Its plan calls the file sets disjoint, which is not quite true (timer-boxes' list has `app/main.cpp`), but the two `main.cpp` edits are one line each, about 1100 lines apart, and standin draws nothing, so it needs no picture slot.
- D8: PLAN-vgs-voice-import-t2's playtest step P-VGS-12 is held back until PLAN-vgs-voice-packs merges: steps 2 to 4 need its `voice_pack` setting. The timer-boxes step, written as P-VGS-10 in its plan, becomes P-VGS-13 (P-VGS-10 went to the stand-in pack, 11 and 12 are reserved by the voice-pack plans).
- D9: The art critic's should-fix on PLAN-vgs-timer-boxes (clipped names end on half a glyph and run into the call) went to ISSUE 26-12-05-01, with the reviewer's latent long-call overlap of the side letter, instead of a fix round: the plan specifies only "clipped 6 px before what", which the drawer meets, and the shipped calls fit.
- D10: PLAN-vgs-voice-packs ran without pictures: its only visible change is the existing "(restart)" mark on one new sound-tab row, which the scene viewer does not draw (the in-game config menu); P-VGS-11 step 2 checks it.

## Open points (O)

- O1: Art-critic taste items on the short labels, your call: "[F] Grab time?" fills its 76 px cell to about 1 px on the right at 720p (the plan's 75.5 px); offense "[C] Enemy stand clear" (no verb, no full stop) sits beside defense's "[C] Our stand is clear."; every two-line cell starts its second line at the cell's left edge and its descenders nearly touch the cell below (pre-existing).
- O2: Removing the labels worktree printed "could not lock config file .git/config"; an empty read-only `.git/config.lock` (09:33) is left in the main checkout. Commits work; `git config` writes (and branch deletion's config cleanup) will fail until it goes. It looks like the sandbox's guard on `.git/config`, so it was left alone: delete it if no git runs. The lock was recreated at 10:19 after later sandboxed commands, so it is the sandbox's own guard.
- O3: Box-style taste items, your call: a custom `fill` close to the team tint makes the cells vanish (the code does what it is told; no warning); "[C] Compliment" runs up to the next cell's border on the root page at 1080p (pre-existing).
- O4: Timer boxes, your call: the critic prefers the shipped place under the score over the alternative (left of the right speed bar under the event log: on the horizon beside the crosshair, and a one-row O leaves D floating); compare `generated/sv/vgs-timer-boxes/two_one_*` with `alt_two_one_*` and `alt_one_one_*`. Taste items: the pair is 16 px wider than the score (outer edges not flush), the call column is ragged (right-aligned to the seconds), a fading row's teal letter is faint at 720p.

## Plans

### PLAN-vgs-labels

Seven voice-grid cells now show short labels whole (chat and voice keep the full line), the menu tree is built once per lookup, the client drops a malformed delivered voice line, and `letterOf` is gone; five issue files closed. One `coder_low` pass, tester green with no gaps, `reviewer_low` mergeable (two plan-wording nits), art critic mergeable at 720p and 1080p with no blockers.

MERGED a776e46, 915 unit + 19 smoke test targets.

- touched: STATUS `docs/status/network.md` (voice commands bullet: grid labels, malformed delivery dropped); STATUS.md summary unchanged (still holds)
- touched: issues (26-12-04-01, -02, -03, -04, -06 closed by coder and tester; no link dangles); none filed (D2)
- touched: PLAYTEST P-VGS-09 added
- unchanged: KEYS (no binding)
- touched: MAP (`ui` `voice_menu` names `voiceMenuLabel`; `session` `voice_feed.hpp` names `voiceDeliveryShown`); no header added, moved or deleted
- plan file deleted; worktree and branch removed; no journals; scene script in `generated/sv/vgs-labels/`

### PLAN-vgs-timer-data

Timed voice lines now carry their call on the chat tag, and the shell folds grab-route, grab-exit and capper-incoming lines into at most two offense and two defense timers per side, one per speaker; nothing is drawn yet. Ran as a second lane beside box-style (D3); tester green with no gaps; reviewer mergeable after one must-fix (HudVoiceTimer had cut HudState off its description comment), fixed in a header-only round (no re-review; tester re-checked, no new tests). Nits left: the fold can skip a new tag that shares `last_ns` with tags trimmed off a full 16-line ring between two frames (accepted by the plan's design); two inline comments and a "back to front" literal in `voice_timers_test.cc`; per-session wiring of `delivery.call` read, not tested; a blank line between HudState's comment and the struct.

MERGED 1c2597f, 916 unit + 19 smoke test targets.

- touched: STATUS `docs/status/network.md` (voice commands bullet: voice_call on the chat tag, the timers, not drawn); STATUS.md summary unchanged
- unchanged: issues (none filed or closed), PLAYTEST (nothing visible), KEYS (no binding)
- touched: MAP (`shell` `voice_timers.hpp`)
- plan file deleted; worktree and branch removed; no journals

### PLAN-vgs-box-style

The voice-menu box and the closed poll panel now wear the status box's team border and tint, their colours are `hud.cfg` attributes (`bg`, `border`, `team_border`, `team_bg`, `color` for the keys, `fill` for the cells), and the speed-bar captions sit inside the 16 px fit gap (shipped bars 138 px); ISSUES 26-12-04-05 and 26-11-10-20 closed. Reviewer mergeable with Doxygen findings, closed in one round (D5); art critic mergeable, both teams pixel-matched to the status box; its 1080p should-fix was a viewer artefact (D4). Outside the plan's list: `config/game_config.hpp`'s HUD defaults (a test pins them to `defaultHudLines`) and four rule lines in `scripts/dependency_rules.txt` (the plan's checklist wrongly called the edges allowed). Nits left: a test comment now sits above the wrong test (`hud_layout_test.cc` near `AnUnlabelledSpeedRLeavesOnlyTheFitGapAboveItsTop`), `ShippedBarsEndOneFitGapAboveTheVoiceMenu` keeps its pre-band name, the scene-viewer rule line sits above its comment header.

MERGED 56946cb, 917 unit + 19 smoke test targets.

- touched: STATUS `docs/status/presentation.md` (HUD-is-data bullet: caption band in the fit, voice box style, `voiceMenuElement`); STATUS.md summary unchanged
- touched: issues (26-12-04-05, 26-11-10-20 closed by the coder; no link dangles); none filed
- touched: PLAYTEST P-HUD-58 added; P-HUD-57 steps 4 and 5 rewritten (no 2 px gap, no cut labels at default keys)
- unchanged: KEYS (no binding)
- touched: MAP (`render` `hud_element_style.hpp`)
- plan file deleted; worktree and branch removed; no journals; scene script in `generated/sv/vgs-box-style/`

### PLAN-vgs-voice-standin

Every one of the 47 voice lines now has a clip: a generated Kokoro stand-in pack in `sounds/voice/standin` (generator and model notes alongside), loaded by default, other pack directories git-ignored; `shazbot.wav` moved into the pack. Ran as a second lane beside timer-boxes (D7); one `coder_low` pass, tester green (tightened the rewritten sample-file test, added uniqueness and shipped-pack tests), `reviewer_low` mergeable with two nits (the shipped-pack test is an asset test inside a unit file; the README does not name 24000 Hz, as the plan wants). No pictures (audio only); the voices themselves are a playtest step.

MERGED f4e011c, 917 unit + 19 smoke test targets.

- touched: STATUS `docs/status/network.md` (voice commands bullet: packs, stand-in loaded, silent-on-missing); STATUS.md summary unchanged
- unchanged: issues (none filed or closed)
- touched: PLAYTEST P-VGS-10 added
- unchanged: KEYS (no binding)
- touched: MAP (`sounds/` line: pack layout)
- plan file deleted; worktree and branch removed; no journals

### PLAN-vgs-voice-import-t2

`tools/voice/import_t2_voices.py` decodes a Tribes 2 voice set (IMA ADPCM in `.vl2` zips) into a 37-line voice pack and ships in the dist packages with a README paragraph; checked on a real T2 install (37 of 37 Male1 lines). Second lane beside timer-boxes; tester green; reviewer mergeable after one round (the API sketch's type annotations restored, closing the tester's Path gap; `zlib.error`, unsupported-method and encrypted members now skip instead of crashing; step table named in the docstring), re-reviewed on the round's diff. Nit left: one docstring line in the importer past the wrap width.

MERGED 1520856, 918 unit + 19 smoke test targets.

- touched: STATUS `docs/status/presentation.md` (audio bullet: the importer, pack choice not wired); STATUS.md summary unchanged
- unchanged: issues (none filed or closed)
- unchanged: PLAYTEST (P-VGS-12 needs the `voice_pack` setting from PLAN-vgs-voice-packs; added when that plan merges, D8)
- unchanged: KEYS (no binding)
- touched: MAP (`dist` `:data` holds the importer; `tools/voice/` line)
- plan file deleted; worktree and branch removed; no journals

### PLAN-vgs-timer-boxes

The voice timers are now drawn: a HUD type `voice_timers` with the shipped O box left and D box right under the score, one line per row with a counting-down seconds column, fading with its last row, filled every frame; the scene viewer takes `--voice-timer`, and the config page documents type and key. Ran beside voice-standin and import-t2 (D7); main merged into the branch twice, suite green there. Tester green with no gaps; reviewer mergeable, nits only (the side letter's fade is not in the `hud.hpp` Doxygen; "below the score" and "O left of D" asserts are backed by the plan, not the header); art critic mergeable at 720p and 1080p, team 1 and 2, with one should-fix filed (D9) and the place question for you (O4). Playtest step renumbered P-VGS-13 (D8).

MERGED b38edc7, 918 unit + 19 smoke test targets.

- touched: STATUS `docs/status/presentation.md` (HUD-is-data bullet: `voice_timers`, shipped place, no migration), `docs/status/network.md` (voice timers drawn); STATUS.md summary unchanged
- touched: issues (26-12-05-01 filed, link in `render/hud.cpp`)
- touched: PLAYTEST P-VGS-13 added
- unchanged: KEYS (no binding)
- unchanged: MAP (headers changed in place: `hud_layout.hpp`, `hud.hpp`, `scene_script.hpp`, `game_config.hpp`; no module added or moved)
- plan file deleted; worktree and branch removed; no journals; scene scripts in `generated/sv/vgs-timer-boxes/` (`extra.sh` beside the coder's `scenes/vgs_timers.sh`)

### PLAN-vgs-voice-packs

The sound key `voice_pack` (restart to apply) now picks a voice pack directory at start; lines the pack lacks, and an invalid or absent name, fall back to the stand-in pack, and the console says what it loaded. One `coder_low` pass; tester green (audited and kept the three retargeted config-menu tests, added the pack-loading matrix and the name rule); `reviewer_low` mergeable, nits only (the `k_field_help` comment says "every server key has one" though a sound key now has help too). Unphotographed (D10).

MERGED f716da6, 918 unit + 19 smoke test targets.

- touched: STATUS `docs/status/network.md` (voice bullet: `voice_pack`, fallback), `docs/status/presentation.md` (audio bullet: the key chooses the pack); STATUS.md summary unchanged
- unchanged: issues (none filed or closed; 26-11-24-01 stays open, as the plan says)
- touched: PLAYTEST P-VGS-11 added, and P-VGS-12 (held back from import-t2, D8)
- unchanged: KEYS (a config key, no binding)
- unchanged: MAP (`voice_samples.hpp` changed in place, not named in MAP; no module added or moved)
- plan file deleted; worktree and branch removed; no journals

## Points of attention

- Plans: file lists missed derived copies and rule lines twice (box-style: `config/game_config.hpp`'s HUD defaults, four `dependency_rules.txt` lines); a "disjoint" claim between two plans needs a check against both file lists (D7: both touched `app/main.cpp`). Playtest IDs reserved per plan collided across a chain written at once (timer-boxes and voice-standin both took P-VGS-10, D8); a chain should number its steps in one place. A step that needs a later plan's feature belongs in that later plan (P-VGS-12).
- Critic briefs: say up front that the scene viewer draws the HUD file unfitted, or a 1080p shot reads as a fit defect (D4). The critic's worst-case batch (team 2, two long rows per side, menu open) cost one script and found the only should-fix.
- Tools: a background watcher, a compound git command and `git merge` with `-c` chained to other commands are refused while the session stands in a worktree; plain single commands work. The sandbox's `.git/config.lock` guard makes every `git worktree remove` print "could not lock config file" while the branch still deletes cleanly (O2).
- Tests: an uncached `//:smoke` fails heavy tests under its own parallel load (D6, ISSUE 26-09-19-08 f); every cached gate run this series was green.
- Pairs: the three `Pair: low` plans (labels, standin, packs) each merged after one pass with nits only; the two normal plans with Python or new API (import-t2) needed one round for annotations and a missed exception, caught by the reviewer reproducing it.
