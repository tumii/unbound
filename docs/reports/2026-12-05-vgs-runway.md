# VGS runway: labels, box style, timer

Next: D4, O3

Plans in order: PLAN-vgs-labels, PLAN-vgs-box-style, then the on-screen timer (PLAN-vgs-timer-data, PLAN-vgs-timer-boxes).

## Decisions (D)

- D1: PLAN-vgs-labels and PLAN-vgs-box-style run one after the other, as both plans ask; they share `app/shell_panels.cpp` (`drawVoiceMenu`), so the file sets are not disjoint.
- D2: The art critic's pre-existing "should-fix, for filing" on PLAN-vgs-labels' shots (centre flag announcements over the suit's head in the follow camera, the third line dark green) is not filed: the dark line is the announcement fade (`ui/flag_announcement.hpp` `k_announce_fade_s`) and the centre placement is the design; the viewer's third-person camera puts the suit there.
- D3: PLAN-vgs-timer-data runs as a second lane beside PLAN-vgs-box-style (it calls itself independent of box-style, draws nothing, and shares only `render/BUILD.bazel`, different targets); PLAN-vgs-timer-boxes waits for both.

## Open points (O)

- O1: Art-critic taste items on the short labels, your call: "[F] Grab time?" fills its 76 px cell to about 1 px on the right at 720p (the plan's 75.5 px); offense "[C] Enemy stand clear" (no verb, no full stop) sits beside defense's "[C] Our stand is clear."; every two-line cell starts its second line at the cell's left edge and its descenders nearly touch the cell below (pre-existing).
- O2: Removing the labels worktree printed "could not lock config file .git/config"; an empty read-only `.git/config.lock` (09:33) is left in the main checkout. Commits work; `git config` writes (and branch deletion's config cleanup) will fail until it goes. It looks like the sandbox's guard on `.git/config`, so it was left alone: delete it if no git runs.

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

## Points of attention
