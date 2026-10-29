# Run log: post-playtest fix series (2026-10-29)

Next: D33, O6

Plans, in merge order: attach-hum, playtest-ui-quick, boom-blaster-range-damage, tutorial-course-tweaks, render-fps-cap; further plans as the developer marks them ready.

## Decisions taken without the developer

- D1: One plan at a time (the developer asked for a slow token burn). Order: the two `Pair: low` plans first, then boom-blaster-range-damage before tutorial-course-tweaks (both name the boom blaster), render-fps-cap last.
- D2: No debt-critic run offered: the last one (2026-10-21) is within two weeks.
- D3: Committed the ten untracked plans to `main` (five ready, five draft) so the worktrees branch with them; the commit message says "thirteen", which is wrong (ten).
- D4: Filed the two playtest findings tutorial-course-tweaks hands to the orchestrator: issues 26-10-29-05 (crater flicker on NVIDIA) and 26-10-29-06 (own shots silent on the tutorial map), with code links.
- D5: Merged playtest-ui-quick while the planner had uncommitted plan files on `main` (PLAN-browser-server-address edited, two new plans); plan files only, no conflict. Later merges check `git status` first and go ahead when only `docs/plans/` is dirty.
- D6: Playtest-ui-quick's art-critic should-fix (no classic-map shot) closed by one `katabatic_t2` shot I looked at (small structures, no glow) and the `_t2` map named in P-HUD-23; its two contrast notes appended to issue 26-09-05-02 (d).
- D7: Boom-blaster round 1 was comments and Doxygen only (history wording in a test comment, the damage share named instead of "a tenth", a reflowed `\pre`); not re-reviewed, not counted against the budget.
- D8: No art-critic pass on boom-blaster-range-damage: no render code changed; the longer, larger wave is covered by P-WPN-30.
- D9: Tutorial-course-tweaks round 1 closed a confirmed contract gap (the boom blaster popup names the row's range in whole metres, rounded down: Doxygen in `tutorial_view.hpp` and `director.hpp`, pinned by the tester) plus a BUILD comment and reflows; headers, comments and one test only, not counted against the budget, not re-reviewed.
- D10: Closed issue 26-10-25-15 (should the key walkthrough ask the unbound keys): the walkthrough is gone, and its only code link went with `key_picker.cpp`.
- D11: Render-fps-cap round 1 (counted) fixed the reviewer's must-fix: `max_render_fps = nan` passed the parser and made `frameWaitNs` sleep forever; non-finite values are now bad values in every `DoubleField`, and `frameWaitNs` treats a non-finite cap as the top bound. Re-reviewed and re-tested. The tester's leftover (a NaN cap is not usable in a constant expression although the header says constexpr) was rejected as must-fix by the reviewer; left as a nit.
- D12: Main was red on `dependency-graph.sh` after the render-fps-cap merge (`render:gpu_context -> render:present_mode` not allowed); fixed forward by the coder with one rule line, merged as a second merge commit. Coder and reviewer had both reported the gate green from a `tail` of its output.
- D13: Read the STATUS hard cap as 45 KiB (46 080 bytes): the file was 46 068 bytes at the start of the run. Compressed wording in about twenty bullets to stay under it; no fact dropped.
- D14: Fixed my own PLAYTEST insertions from earlier in the run (P-HUD-22/23, P-CFG-25, P-MAP-33) that had landed between a step and its sub-bullets.
- D15: Laser-spotting-stats' acceptance `rg 26-10-28-11 src docs` still finds `docs/reports/2026-10-28-match-scoring-series.md`; reports are history and keep the ID.

- D16: Committed the developer's ready-but-uncommitted PLAN-quit-flow and PLAN-ui-scale-2d-and-highres to `main` so the worktrees branch with them; in ui-scale I replaced the stale "quit-flow in progress" parallel-work line with a note that its line numbers predate the quit flow.
- D17: Merged quit-flow and ui-scale while `docs/plans/` had the planner's uncommitted edits (D5 rule); the branches touched no plan file.
- D18: Quit-flow round 2: the reviewer's should-fix (the smoke test's HTTP client via host python3) could not be done: the tester role may not create the shared non-test helper header. Filed as issue 26-10-29-11 and merged on the reviewer's agreement; the regression is guarded hermetically by `platform` `socket_test`.
- D19: Ran ui-scale's reviewer and art critic in parallel (both read-only) instead of one after the other.
- D20: Ui-scale round 1 hid the cursor only when a crosshair group resolves, stricter than the plan's literal condition, to meet its acceptance criterion 8; the new header sentences (not advanced, out-of-range keeps the default, which 400 wins) were pinned by the tester in the same round.
- D21: Left the stale `.git/config.lock` (2026-10-28 20:49, empty, read-only) alone; git warns on every branch delete.
- D22: Ski-terminal-speed round 1 was tests only (the 45° slope runs the plan requires, plus test nits); I checked the diff (brackets unchanged, 45° added) instead of a re-review. Counted.
- D23: To fit the air drag bullet under the STATUS cap I compressed match, duel, profiling, laser and debris wording; the wrist laser's beam origin and `debrisAt` are no longer named there.
- D24: Default-keymap round 1 made `bind_move_left`/`_right` default to `A, Left` / `D, Right`: the plan's acceptance criteria require the LEFT/RIGHT caps to read A/D, which the art critic caught and the reviewer missed. The round's production diff (two defaults, one parameter) was checked by me, not re-reviewed; the tester's new direct caption test pins it. Counted.
- D25: Player sets keeping the old 230x90 keymap rect cut every caption (viewer shot); the plan excludes migration, so it is issue 26-10-29-15, not a fix round.
- D26: KEYS.md's tutorial "Key setup" paragraph is deleted (the tutorial has no key step); leg A's attach line now reads "hold ski near the wall".
- D27: The coder reported `config_server_test` failing on `main` uncached; it passes on `main` and failed only in that worktree: the test searched the whole response for "409" and the worktree's Bazel output base hash contains "409". The tester switched the file to status-line checks (one commit); no issue filed.
- D28: One tester commit on the joiner branch (03a8a20) does not link; the next commit fixes it. Branch history is never rewritten, so it stays.
- D29: Joiner round count 0: reviewer and critic both said mergeable on the first pass; the critic's main-checkout batch showed the local-agent plumes byte-identical to `main`.
- D30: No art-critic pass on match-summary-screen: the scene viewer cannot reach the summary screen or a highlight, so there was nothing to judge; acceptance criterion 10 (fit at both sizes, 2 to 64 rows) rests on the playtest PrintScreens (P-HUD-30..34).
- D31: Match-summary round 1 (counted) fixed two reviewer defects that came from plan wording: spectators never saw the screen (the plan's skip read every live-buffer frame as spooled past) and a highlight did not show the winner's first person for a player with a body (the plan never said how spectator cameras engage). The deleted plan's Design A3 step 2 and B4 were wrong on both points; the code and Doxygen are now the record.
- D32: The match-summary follow-ups (replay-file highlights, picture-in-picture, grab cam, duel history and team totals, the own HUD during a highlight, two layout risks) are one issue file with items (26-10-29-21); the spool-reset and decode-retry points went to 26-09-30-37.
## Open points for the developer

- O1: `guidance/deviation-boom-blaster-push-only.md` still describes the boom blaster as push-only with a damage toggle; it now always deals 10 % of the blunt rule's hitpoints per push. The wording is yours to update (human-owned).
- O2: The Windows build is unverified for windows-branch-intake (no Windows machine here): run P-WIN-05 (build with only `py.exe`, then `./play --configure`).

- O3: `.git/config.lock` is stale (D21); delete it when no git process runs.
- O4: Windows is unverified for quit-flow (`TrackedChild`, `openTcpSocketNoInherit`/`acceptNoInherit`; clang-tidy cannot see `windows.h` here) and for ui-scale's 2D path on Windows; fold into P-WIN-05.
- O5: Three `worktree-agent-*` branches from earlier sessions remain (`a2aa7e849b5fbe2c9`, `a5221ce7ec4ba9cdf`, `aafe7bf045ed5da98`); I did not touch them.
## Plans

### attach-hum

The wall-lock hum is a 98 Hz low-passed tone (350 Hz) at gain 0.10, below the ski loop and the jet; one contract test pins that relation (written by the coder, audited and kept by the tester). Reviewer: mergeable, two nits (the test's 0.5 s / 0.25 s window comes from the plan; "low-passed" in the Doxygen is not measurable). No art critic (audio only).

MERGED b8c7092, 501 tests + 2 smoke.

Checklist: STATUS touched: sound bullet (attach hum); issues unchanged: none deferred, 26-07-09-03 stays open; PLAYTEST touched: P-AUD-16 added (the plan's two steps merged), P-AUD-11/12 line break fixed; KEYS unchanged: no bindings; MAP unchanged: `voice.hpp` modified only; plan deleted; worktree and branch removed below; no journal.

### playtest-ui-quick

F3's Profile window opens collapsed once per run, the HUD minimap and 2D bird's-eye draw structure rims as the darkened fill (no authored neon outline), and the loadout screen defaults to L (code, `default.input.cfg`, join prompt hint; an agreement test pins the three together). Reviewer: mergeable, nits (agreement test lives in `app/` because config may not depend on ui; a file-level comment). Art critic: mergeable, no blockers; taste: rims vanish on near-black fills (issue 26-09-05-02 (d)).

MERGED 2b74557, 502 tests + 2 smoke.

Checklist: STATUS touched: loadout line (L), profiling bullet (collapsed), HUD section (flat overview rims); issues touched: 26-09-05-02 (d) note; PLAYTEST touched: P-HUD-22, P-HUD-23, P-CFG-25; KEYS touched: `bind_loadout_screen` L, tutorial paragraph; MAP unchanged: headers modified only, one new test target; plan deleted; worktree and branch removed below; no journal.

### boom-blaster-range-damage

The boom blaster flies 35 m (end radius 2.25 m, same growth per metre) and every push deals the row's `damage_percent` (10) of the blunt rule's hitpoints; the `shockwave_damage_percent` server key, its match plumbing and its `k_sim_rules` byte are gone (sim rules: phase and friendly fire, strict two bytes), replay format 3. The kernel hash did not change: its scenario never fires the boom blaster (issue 26-10-29-07). Reviewer: mergeable, nits; round 1 fixed three of them (D7).

MERGED 6f63018, 502 tests + 2 smoke.

Checklist: STATUS touched: replay format, re-applied rules, boom blaster bullet, server keys, broadcasts; issues touched: nit-26-10-29-07 filed with link; PLAYTEST touched: P-WPN-30 rewritten (35 m, 10 %), P-WPN-33 deleted (its key is gone); KEYS unchanged: no bindings; MAP unchanged: headers modified only; plan deleted; worktree and branch removed below; no journal.

### tutorial-course-tweaks

The tutorial's "Set up your keys" step and the whole in-game key walkthrough are gone (`k_view_first` leads to `k_balcony`; `app:key_picker` and every shell gate for it removed), leg A keeps one flying wall (the west one, 5 m longer at each end), and the boom blaster booth raises a BOOM BLASTER popup naming the row's range. Reviewer: one must-fix (the popup range had no header promise or test), closed in round 1 (D9); nits on two 5 m literals from the plan in `map_test`. Art critic: one clean wall, mergeable; taste: from the roof the wall is seen nearly edge-on and lines up with pillar A, and from above its lower edge seems to sit on the terrain (both the plan's placement). Popup unphotographed (P-MAP-33).

MERGED e273ce1, 501 tests + 2 smoke.

Checklist: STATUS touched: tutorial bullet (no keys step, one leg A wall, boom blaster popup); issues touched: 26-10-25-15 deleted (D10); PLAYTEST touched: P-MAP-33 added, P-MOD-27 leg A line points to it, loadout screen (L) in the armory step; KEYS unchanged: no binding named the walkthrough; MAP touched: `shell_state` latches, `key_picker.hpp` removed from app; plan deleted; worktree and branch removed below; no journal.

### render-fps-cap

A `vsync` graphics key (default on; off = MAILBOX where available, else IMMEDIATE; 2D `SDL_SetRenderVSync`) and `max_render_fps` 30..360, both live from the menu; the frame wait comes from `shell::frameWaitNs` and is slept with `SDL_DelayPrecise`; a non-finite value in any decimal config key is now rejected (D11). Unverified: no client launch and no Windows build (P-PERF-08). Reviewer: mergeable after round 1; nit: constexpr evaluation covers finite caps only.

MERGED cde215b, fix-forward 3b2300b, 503 tests + 2 smoke.

Checklist: STATUS touched: menus bullet (live `vsync`, `max_render_fps` 30..360), new frame pacing bullet, trims to stay under the cap (D13); issues unchanged: nothing deferred; PLAYTEST touched: P-PERF-08 added; KEYS unchanged: no bindings; MAP touched: render `:present_mode`, shell `frame_pacing.hpp`; plan deleted; worktree and branch removed below; no journal.

### laser-spotting-stats

A wrist-laser mark now adds the lasering agent to the marked life's spotters exactly like a turret mark (one spotter per agent per life), so a lasered enemy who grabs your flag counts as your spotted carrier; issue 26-10-28-11 closed. Rules tests for every class plus a server smoke test. Reviewer: mergeable; the smoke test relies on `resetAgent` keeping the life, which no header promises (issue 26-10-29-08).

MERGED 0a83ffa, 504 tests + 2 smoke.

Checklist: STATUS touched: match stats bullet (spotting); issues touched: 26-10-28-11 closed by the coder, nit-26-10-29-08 filed with link; PLAYTEST touched: P-MOD-36; KEYS unchanged: no bindings; MAP unchanged: headers modified only, one test target; plan deleted; worktree and branch removed below; no journal.

### windows-branch-intake

The branch's py_binary page-generator fix is cherry-picked (genrules no longer call a bare `python3`); its `far` rename is not taken: `platform/socket_types.hpp` is now OS-free and the OS headers and buffer adapters moved to `platform/socket_os.hpp`, included from `.cpp`/`.cc` only; three structural guards hold both rules. Linux green; Windows unverified (O2, P-WIN-05). Reviewer: mergeable; guards 17 and 19 miss capitalised header names and non-leading interpreters (issue 26-10-29-09).

MERGED f8be687, 504 tests + 2 smoke.

Checklist: STATUS touched: build bullet (OS headers guarded), trims to stay under the cap; issues touched: nit-26-10-29-09 filed with link, 26-09-03-07 updated (Windows cross-compile gate still open); PLAYTEST touched: P-WIN-05; KEYS unchanged: no bindings; MAP touched: platform line (`socket_types.hpp`, `socket_os.hpp`); plan deleted; worktree and branch removed below; no journal.

### quit-flow

The Escape menu has a red "Quit game" with a confirm (host: joiners dropped), the finished tutorial saves `tutorial_completed` and offers Roam on / Quit, and the panel's red X quits it and stops every child it launched (TERM, 2 s, kill); the panel tab rereads disk on focus. Round 1 fixed panel sockets leaking into children (the start request hung for the child's life), round 2 moved that OS split into `platform`. Reviewer: mergeable; art critic: mergeable (taste: Quit scrolls with the menu, two different reds, the confirm and popup Quit buttons are not red).

MERGED 69239a8, 505 tests + 2 smoke.

Checklist: STATUS touched: tutorial, menus, browser panel bullets; issues touched: 26-08-04-06 and 26-10-18-06 rewritten, 26-10-29-10..13 filed with links; PLAYTEST touched: P-CFG-26/27, P-MOD-37/38; KEYS touched: completion popup Enter; MAP touched: launch, process, socket lines; plan deleted; worktree and branch removed; journals went with the worktree.

### ui-scale-2d-and-highres

The 2D backend draws ImGui at the UI render scale, the UI scale follows the square root of the resolution ratio times graphics `ui_scale_percent` (50..200, restart; wizard 75..150), and the 2D crosshair sits on the mouse with the OS arrow hidden while it draws. Round 1 added the missing `backend_2d -> hud_layout` rule line and the stricter cursor gate (D20). Reviewer: mergeable, nits; art critic: mergeable from 3D shots at four sizes (taste: settings window does not use the extra height, HUD small at 4K). Every 2D change is unphotographed and untested by design (P-HUD-24..26).

MERGED ab63a19, 505 tests + 2 smoke.

Checklist: STATUS touched: UI scale bullet, frame pacing trim; issues touched: nit-26-10-29-14 filed with links; PLAYTEST touched: P-HUD-24..28; KEYS unchanged: no bindings; MAP unchanged: headers modified only; plan deleted; worktree and branch removed; no journal.

### ski-terminal-speed

Suit drag is now a force over mass: `airDrag(row)` = 1.5e-6/mm x relative drag 1/2/4 x 100 kg / mass, so every suit gains terminal speed (light about 15 %, medium and heavy 2x to 3x) and all share one level jet top speed; `skiTerminalSpeed` writes the slope terminal speed down, and new tests hold `step()` to it on uniform slopes (10 to 45°, omni and steered) and on the skatepark midline pipe. Kernel hash refreshed for the intended change. Reviewer: mergeable after the 45° runs (D22); nit: `groundFrictionCoeff`'s brief wraps mid-formula. No art critic (sim only).

MERGED 3b2b309, 506 tests + 2 smoke.

Checklist: STATUS touched: movement (air drag bullet), trims (D23); issues unchanged: nothing deferred; PLAYTEST touched: P-MOV-14..18; KEYS unchanged: no bindings; MAP unchanged: headers modified only, one test target; plan deleted; worktree and branch removed; no journal.

### default-keymap

New defaults: Left Shift jumps and jets up (`bind_up_jump`), Left Ctrl jets down, Space skis and holds the attach (`attach_mode = hold`), middle mouse shines the laser, thumb X1 zooms, thumb X2 swings melee, A/D lead the side keys. The keymap HUD is a 9x2 grid bottom-centre above the compass (414x92), lit by effect and captioned by the most specialized bound binding; the ATT cap and issue 26-09-15-05 are gone. Reviewer: test gaps filled in round 1 (elemental over composite on UP/DOWN and more); art critic: mergeable, should-fix A/D (D24); taste: UP and JUMP both read LShift (the plan's rule), the grid covers the suit in third person, tags about 7 px at 720p.

MERGED 78e7a9b, 508 tests + 2 smoke.

Checklist: STATUS touched: wall lock (hold default), match HUD keymap, trims; issues touched: 26-09-15-05 closed by the coder, low-26-10-29-15 filed with link, nit-26-10-29-14 (c) added; PLAYTEST touched: P-MOV-13, P-HUD-03, P-MOD-36, the zoom step, P-VGS-05 rewritten, P-CFG-28/29, P-MOV-19, P-HUD-29, P-MOD-39, P-WIN-06 added; KEYS touched: move, composites, ski, jet down, attach, melee, zoom, laser, wizard paragraph, tutorial key-setup paragraph deleted (D26); MAP unchanged: headers modified only, two test targets; plan deleted; worktree and branch removed; no journal.

### joiner-remote-look

`AgentBody::jet_thrust_dir` (written by `step()`, never read by it, serialized; snapshot format 70, kernel hash `0x25e561b1b6c09ea7`) drives the 3D exhaust on every viewer, and `GameClient` carries each remote's whole look, jet bit and jet direction from the newest snapshot through prediction, so a joiner sees where others look and which way they jet, kill-cam and replays included. Reviewer: mergeable, nits (exhaust renormalised, an inline unit unwrap, `\pre` indents); art critic: mergeable, local plumes byte-identical to `main` (D29); the remote and replay paths are unphotographed (P-NET-18..22, P-REP-16).

MERGED 600341a, 509 tests + 2 smoke.

Checklist: STATUS touched: versions (snapshot 70, kernel hash, which was stale), state bullet (joiner carry), thrusters bullet, trims; issues touched: 26-10-29-16..20 filed with links, 26-09-05-00 (f) added; PLAYTEST touched: P-NET-18..22, P-REP-16; KEYS unchanged: no bindings; MAP unchanged: headers modified only, one test target; plan deleted; worktree and branch removed; no journal.

### match-summary-screen

At each match or map end a per-mode summary screen opens passively (tables per team or duel cards, top and flop accuracy, awards); N focuses, closes or reopens it, Escape closes a focused one; on the focused screen a replayable award's click plays the winner's first person from 3 s before the moment out of the live rewind buffer, and Escape, N or a click leaves. Reviewer: round 1 fixed the spectator skip and the highlight camera for players with a body (D31); re-review mergeable, one low item (own HUD during a highlight). No art critic (D30).

MERGED 43c909a, 513 tests + 2 smoke.

Checklist: STATUS touched: match end (summary screen), kill-cam bullet (highlights), trims; issues touched: low-26-10-29-21 filed with link, 26-09-30-37 note (D32); PLAYTEST touched: P-HUD-30..34, P-REP-17; KEYS touched: `bind_match_summary` N; MAP touched: game `accuracy.hpp`, ui `match_summary_layout`, shell `match_summary.hpp`, app panel `match_summary_screen`; plan deleted; worktree and branch removed; no journal.

## Points of attention

- Gate output read through `tail` hides failures: `dependency-graph.sh` prints a FAIL line before its last PASS lines, and the render-fps-cap coder and reviewer both reported it green. Briefs now ask agents to grep the full output; the agent files' gate wording could say so.
- Inserting a PLAYTEST step after a step's first line splits it from its sub-bullets; insert after the last indented line.
- STATUS sits at its cap (45 KiB): each merge's bullet growth now costs a trim elsewhere; a planner or debt-critic pass on STATUS density would buy room.
- The scene viewer's `--camera free` is body-relative unless `--camera-frame world`; the first tutorial shots missed the wall because of it (now in STATUS).
- A second `bazel` in a worktree while an agent builds there kills the server ("Socket closed"); shots wait for the agent.
- Coders sometimes write the first test themselves (attach-hum); the tester audits it, which works, but the coder agent file could restate the rule.
- From inside `EnterWorktree` the session cannot write the main checkout's `generated/` with the file tools, and `SendMessage` cannot resume an agent whose worktree the session stands in: keep scene scripts in the worktree's `generated/` and copy them over, and `ExitWorktree` before every resume.
- The tester's path guard forbids non-test helper headers, so a shared test helper (a `testonly` library) needs a coder round.
- A coder's hand-back can go missing after a resume; read the branch (`git log`) and run the gate yourself instead of waiting.
- The reviewer judged acceptance criteria against tests and code but missed one the screenshots showed (A/D captions); the art critic's picture check against the plan's stated results is worth keeping even when a plan looks code-only.
- A cached green suite on one checkout says nothing about a test that depends on the checkout path; an agent's "fails on main" claim needs an uncached rerun on `main` before anyone acts on it.
- STATUS's version block can go stale when a plan's docs list does not name it (the drag change refreshed the kernel hash without touching STATUS); check the version block on every hash or snapshot change.
- Plans that touch the spectator or kill-cam path need the planner to say how cameras and the live ego behave for both a bodied player and a spectator; both match-summary defects sat in that gap and no test from the plan's contract could see them.
- STATUS is at its cap after every merge now; each landing spends a third of its time on trims. A planner or debt-critic pass that moves reference detail (tuning numbers, file lists) out of STATUS would pay for itself.
