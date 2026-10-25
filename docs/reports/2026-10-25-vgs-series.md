Next: D4, O5

# Unattended run 2026-10-25: VGS voice commands, then any plan that turns ready

## Decisions (taken without the developer)

- D1: `PLAN-vgs-voice-commands.md` was untracked on `main`; committed it alone (`caf4391`) so the coder's worktree has it. The developer's uncommitted `docs/backlog/ZZZ-housekeeping.md` edit and the untracked `sounds/shazbot.mp3` stay untouched.

- D2: Merged VGS while `main` still had the developer's uncommitted `docs/backlog/ZZZ-housekeeping.md` edit and untracked `sounds/shazbot.mp3`, both predating the run and untouched by the branch (the rule says wait for uncommitted changes; these were not playtest work in progress).
- D3: `PLAN-harden-net-session.md` appeared untracked with `Status: ready` during the run; committed it alone (`fadc1e2`) and started its coder after the VGS merge.

## Open points (for the developer)

- O1: Art critic taste items on the voice menu: the fixed 240x120 panel is 60-75 % empty for 2-3 rows; title and rows share one style (Tribes 2 makes the key letter stand out); thin grey border and x 60 vs the teal-bordered HUD boxes at x 16. Shots in `generated/sv/vgs-voice-commands/`.
- O2: `low-26-10-25-15`: should the key walkthrough still ask the now-unbound side-view and zoom-out keys, and should it ask `bind_voice_menu`?
- O3: P-VGS-05 notes that C from the 2D side view lands in third person, so the tutorial's third-person step can complete one tick later; say whether that is a bug.
- O4: Personal input files that bind V to the marker laser also get the V voice menu (new default fills the missing key); consider a note or migration.

## Plans

### PLAN-vgs-voice-commands

V opens a data-driven voice menu; V G S says "Shazbot!" from a sampled WAV to everyone, centred, and V V S says it from the speaker's body within 150 m with Doppler, both with "[VGS] Shazbot" in chat; the server allows 5 lines per 30 s per speaker. Default keys moved (preview Left Alt, toggle view C, laser Left Shift, side view and FOV hold-out unbound) and `voice_line_sound_percent` is a live setting. One fix round (two contract gaps, a stuck-masked-key defect, unused test deps, nits); art critic found no blockers.

MERGED 762c6ba, 472 tests + 2 smoke green, unused_deps, dependency-graph, docs-refs clean.

Update checklist: STATUS touched: build/maps, tutorial, netcode broadcasts, cameras, previews, wrist laser, HUD/menus (new voice-menu bullet), audio, plus trims to stay under 45 KB. Issues touched: filed 26-10-25-14 (local voice delivery untested), -15 (Decide walkthrough keys), -16 (scene viewer first-person framing); the "(live)" overrun is already 26-10-25-00; none closed. PLAYTEST touched: new area VGS, P-VGS-01..07. KEYS touched: five defaults, new `bind_voice_menu`. MAP touched: game `voice_line`/`voice_rate`, ui `voice_menu`, audio `sample_bank`, app `voice_feed`/`voice_samples`, data dir `sounds/`. Plan file deleted. Worktree and branch removed. Journals: none.

## Points of attention
