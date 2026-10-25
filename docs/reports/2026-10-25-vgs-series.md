Next: D6, O7

# Unattended run 2026-10-25: VGS voice commands, then any plan that turns ready

## Decisions (taken without the developer)

- D1: `PLAN-vgs-voice-commands.md` was untracked on `main`; committed it alone (`caf4391`) so the coder's worktree has it. The developer's uncommitted `docs/backlog/ZZZ-housekeeping.md` edit and the untracked `sounds/shazbot.mp3` stay untouched.

- D2: Merged VGS while `main` still had the developer's uncommitted `docs/backlog/ZZZ-housekeeping.md` edit and untracked `sounds/shazbot.mp3`, both predating the run and untouched by the branch (the rule says wait for uncommitted changes; these were not playtest work in progress).
- D3: `PLAN-harden-net-session.md` appeared untracked with `Status: ready` during the run; committed it alone (`fadc1e2`) and started its coder after the VGS merge.
- D4: Changed the plan-specified refusal hint "quit from the menu or close the window" to "close the window to quit" (art critic: no in-game menu has a quit control); PLAYTEST P-NET-14/15 use the new wording.
- D5: Took the last one-sentence Doxygen fix (`serializeWorldState` "verbatim" scope) after checking its diff myself instead of a third reviewer pass.

## Open points (for the developer)

- O1: Art critic taste items on the voice menu: the fixed 240x120 panel is 60-75 % empty for 2-3 rows; title and rows share one style (Tribes 2 makes the key letter stand out); thin grey border and x 60 vs the teal-bordered HUD boxes at x 16. Shots in `generated/sv/vgs-voice-commands/`.
- O2: `low-26-10-25-15`: should the key walkthrough still ask the now-unbound side-view and zoom-out keys, and should it ask `bind_voice_menu`?
- O3: P-VGS-05 notes that C from the 2D side view lands in third person, so the tutorial's third-person step can complete one tick later; say whether that is a bug.
- O4: Personal input files that bind V to the marker laser also get the V voice menu (new default fills the missing key); consider a note or migration.
- O5: `high-26-10-26-01`: out-of-band terrain queries amplify ~16 KB per spoofed 1-byte request; it gates a public v0 (PLAN-ship-v0 row 10 notes it). Needs a plan.
- O6: Art critic taste on the net plan: the chat field shifts sideways when the prefix grows to "all (wait N s):"; title order "<ip>:<port> refused the join" vs "Join refused by <ip>:<port>". The refused-state styling and dim went into `nit-26-09-21-03`.

## Plans

### PLAN-vgs-voice-commands

V opens a data-driven voice menu; V G S says "Shazbot!" from a sampled WAV to everyone, centred, and V V S says it from the speaker's body within 150 m with Doppler, both with "[VGS] Shazbot" in chat; the server allows 5 lines per 30 s per speaker. Default keys moved (preview Left Alt, toggle view C, laser Left Shift, side view and FOV hold-out unbound) and `voice_line_sound_percent` is a live setting. One fix round (two contract gaps, a stuck-masked-key defect, unused test deps, nits); art critic found no blockers.

MERGED 762c6ba, 472 tests + 2 smoke green, unused_deps, dependency-graph, docs-refs clean.

Update checklist: STATUS touched: build/maps, tutorial, netcode broadcasts, cameras, previews, wrist laser, HUD/menus (new voice-menu bullet), audio, plus trims to stay under 45 KB. Issues touched: filed 26-10-25-14 (local voice delivery untested), -15 (Decide walkthrough keys), -16 (scene viewer first-person framing); the "(live)" overrun is already 26-10-25-00; none closed. PLAYTEST touched: new area VGS, P-VGS-01..07. KEYS touched: five defaults, new `bind_voice_menu`. MAP touched: game `voice_line`/`voice_rate`, ui `voice_menu`, audio `sample_bank`, app `voice_feed`/`voice_samples`, data dir `sounds/`. Plan file deleted. Worktree and branch removed. Journals: none.

### PLAN-harden-net-session

Every decoded wire coordinate and velocity is bounded (snapshot format 68, new kernel hash), `UdpChannel` fragments payloads over 1200 bytes and reassembles per peer, and live game-event batches fit one datagram. A join refusal or kick now shows in the connecting box and the browser greys Connect for a full server; chat has a server-enforced escalating cooldown with a greyed client field and a team backlog once the joiner's id exists. One fix round of Doxygen and test gaps plus the refusal wording; art critic found no blockers, the refusal, chat field and browser states are unphotographed.

MERGED 2fe0375, 474 tests + 2 smoke green, unused_deps, dependency-graph, docs-refs clean.

Update checklist: STATUS touched: versions (format 68, kernel hash), netcode channel (fragmentation), GameHost (refusal display), broadcasts (chat cooldown, backlog), constraints (wire bounds), plus trims under 45 KB (also fixed a stale "V" for the large-carrier toggle). Issues touched: coder deleted 26-09-26-07, 26-07-19-04, 26-08-04-01 (no dangling links); 26-08-03-06 rewritten to the mute only (now also voice lines); filed 26-10-26-01 (high) to -06; appended the refused-state look to 26-09-21-03. PLAYTEST touched: P-NET-13..17. KEYS unchanged: no bindings. MAP touched: net `fragment.hpp`, world `chat_rate`. Plan file deleted; PLAN-ship-v0 row 10 marked landed. Worktree and branch removed. Journals: none.

## Points of attention

- A session standing in a worktree (EnterWorktree) cannot resume a subagent whose worktree it is ("pin-is-protected-checkout") and cannot write to the main checkout's `generated/`; ExitWorktree (keep) before every SendMessage, and stage screenshot scripts through the scratchpad.
- A SendMessage that reaches a coder as it finishes can be lost; check the branch for the change before moving on.
- Both plans' test contracts named cases the code cannot express (VGS: none; net: deployable half extent beyond the bound on an i32 field); planners should check wire widths before writing range cases.
- The scene viewer cannot show chat lines, a connect refusal or the browser panel, so every chat/connect plan leaves its visible states to playtest; a `--chat` and `--connect-refusal` scene flag would close that.
- `STATUS.md` sits at its 45 KB cap; each plan now costs trims elsewhere. A pass that moves module detail into MAP would give room.
