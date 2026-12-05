# VGS runway: labels, box style, timer

Next: D3, O2

Plans in order: PLAN-vgs-labels, PLAN-vgs-box-style, then the on-screen timer (PLAN-vgs-timer-data, PLAN-vgs-timer-boxes).

## Decisions (D)

- D1: PLAN-vgs-labels and PLAN-vgs-box-style run one after the other, as both plans ask; they share `app/shell_panels.cpp` (`drawVoiceMenu`), so the file sets are not disjoint.
- D2: The art critic's pre-existing "should-fix, for filing" on PLAN-vgs-labels' shots (centre flag announcements over the suit's head in the follow camera, the third line dark green) is not filed: the dark line is the announcement fade (`ui/flag_announcement.hpp` `k_announce_fade_s`) and the centre placement is the design; the viewer's third-person camera puts the suit there.

## Open points (O)

- O1: Art-critic taste items on the short labels, your call: "[F] Grab time?" fills its 76 px cell to about 1 px on the right at 720p (the plan's 75.5 px); offense "[C] Enemy stand clear" (no verb, no full stop) sits beside defense's "[C] Our stand is clear."; every two-line cell starts its second line at the cell's left edge and its descenders nearly touch the cell below (pre-existing).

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

## Points of attention
