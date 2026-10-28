# Run log: tutorial fixes series (2026-10-28)

Next: D30, O6

Plans, in merge order: tutorial-course-fixes, then the armory and the developer's eight plans committed mid-run.

## Decisions taken without the developer

- D1: Order from the plans: tutorial-course-fixes first, then tutorial-armory-gallery; never in parallel (shared generator, baked map, director, tutorial view, frame assembly).
- D2: No debt-critic run offered: the last one (2026-10-21) is within two weeks.
- D3: No art-critic pass on tutorial-course-fixes: the auto-mode classifier denied running the scene viewer outside the sandbox, and inside it SDL finds neither a video device nor a Vulkan GPU (offscreen driver tried). The shot script is ready at `generated/sv/tutorial-course-fixes/shots.sh`; P-MOD-27 and P-MAP-30 carry the visual checks.
- D4: Course-fixes criterion 6 (half-pipe bowls exit over the lip with forward speed) is unmet: the bowl `bowlEndsFor` builds from the groove's section has a vertical lip at floor height, so a skier turns vertical and lands on the end line. Kept the bowls (better than the old dead end into the cap) instead of a fix round the plan's design cannot satisfy; the tester's narrowed test (total speed kept until the feet rise) was renamed to what it checks; filed as issue high-26-10-28-00 for a plan.
- D5: Course-fixes round 1 was test names, a tick constant, formatting and issue links only (no functional change); not re-reviewed.
- D6: Accepted the coder's deviations: bowl records with `sweep_start_deg` -90 (the compiler needs exactly that), the crater-wall cause and fix in `physics/volume_contact.cpp` (a platform's top or underside counts as exposed at the boundary point or the body's axis; the plan's sector-joint suspicion was wrong), the volcano ray test moved to -11.25 degrees around the river.
- D7: Committed the developer's eight new ready plans to `main` (they appeared untracked mid-run).
- D8: Second slot beside the armory: `PLAN-configure-page-extract.md` (Pair low, `serve/` only), the head of the config-page chain (then config-domain-split, then configure-navigation).
- D9: After configure-page-extract: `PLAN-config-domain-split.md` in the second slot (config, serve, `app/config_menu`; disjoint from the armory).
- D10: Armory niche physics test: the plan's controller cannot reach the niche (heavy stuck under the pipe extension's flank, light overshoots the opening); the tester uses the coder's controller (start west of the pipe's end, jump, jet with a stopping-height rule, forward only above the sill), which reaches it for every suit. Criterion 9 ("every suit can reach it") is the contract; the controller is the test's.
- D11: Config-domain-split reviewer ran from my seat in the armory worktree, pointed at the config worktree by path (reads only), so the armory tester kept write access.
- D12: Config-domain-split round 1 closed two confirmed contract gaps (parseGameConfigDomain's error per foreign line naming key and both domains; loadGameConfigFromDomains' stale doc) plus stale names; headers, names and one test assertion only, not counted against the budget; no tester follow-up, since the tester's tests already pin the newly documented behaviour.
- D13: Issue 26-09-19-11 item (b) closed by the plan's loader decision (a cross-domain line warns, the rest of its domain applies); issue 26-09-19-10 retitled to the new section position.

- D29 (developer's word after the run): thin-weapon-rail lowers `k_hold_gun_min` to 0.008 without re-running the hold search. Measured with the report mode: light/arm/grapple at +10° had a 0.016 gun share on main and 0.009 with the 20 mm rail. The value is mine, 0.008, since the developer asked only for a lower floor. 0.005 would have orphaned the gun residuals listed between 0.005 and 0.01, which the test requires to sit under the floor, so the gun residuals listed at 0.008 or above are deleted from `hold_table.hpp` (bookkeeping, no search).

## Open points for the developer

- O1 (resolved: my invocation, not a missing permission; `settings.local.json` already allows and un-sandboxes `bazel-bin/tools/scene_viewer/scene_viewer *`, but I ran it through a wrapper script with an absolute path, which matches neither rule): Screenshots need the scene viewer outside the sandbox. Allow it (or run `generated/sv/<slug>/shots.sh` yourself) if you want art-critic passes on unattended runs.
- O2: Half-pipe bowl exit (issue high-26-10-28-00) needs a planner pass: a larger or shallower end bowl than the groove's section, or a ramped end.
- O3: Worktree removal fails with "Device or resource busy" (sandboxed and unsandboxed); `.claude/worktrees/` holds 25 stale directories and `git branch` three old `worktree-agent-*` branches (a2aa7e84, a5221ce7, aafe7bf0). Remove them from your own shell.
- O5 (decided, D29, merged 4f1530d): Thin-weapon-rail: decide between regenerating the hold table with the 20 mm rail (`tools/arm_layout search --hold`, new `hold_table.hpp`; recommended, the tool exists and the table is derived data) and lowering `k_hold_gun_min`; then set the plan back to ready with that step added. The branch is kept; its worktree directory is `.claude/worktrees/agent-afdff2c66e9032015`.
- O6: The overlay path cache's saving is unmeasured (issue 26-10-28-04); decide whether a tracked-agent bench scenario or the laser-cast and tilt costs come first.

## Plans

### tutorial-course-fixes

A predicted client keeps a remembered loadout across full snapshots without the agent (the respawn melee-only HUD), letters tint blue/black, leg A has two overlapping walls, the canyon runs under the East house with supports to the ground, a river runs from the volcano rim, and a crater-wall rider is no longer lifted onto the rim (physics face selection). The half-pipe bowls replace the dead ends but turn a skier vertical (issue 26-10-28-00). No art critic (D3).

MERGED a48dcd2, 491 tests + 2 smoke.

Checklist: STATUS touched: tutorial bullet, snapshots bullet, non-obvious constraints (plus trims to stay under 45 KB); issues touched: high-26-10-28-00, low-26-10-28-01 filed with links, nit-26-10-27-01 (c) dropped; PLAYTEST touched: P-MOD-27, P-MAP-30 added, P-MOD-26 letter wording; KEYS unchanged: no bindings; MAP unchanged: headers modified only, none added, moved or deleted; plan deleted; worktree deregistered, branch deleted, directory left (O3); journal in the worktree folded into this log and issue 26-10-28-01.

### configure-page-extract

The configure page moved out of `config_server.cpp` into `serve/config_page/config_page.html`, embedded by a genrule; the served page's sha256 is unchanged (coder's two hashes, the reviewer matched the new file). No tests added (plan: none). Review nits for later: `embed_html.py`'s generated header comment is fixed text whatever `--in`, its terminator error goes to stdout, one early-wrapped comment line in `config_server.hpp`.

MERGED 728ccfd, 491 tests + 2 smoke.

Checklist: STATUS unchanged: no behaviour change; issues unchanged: 26-09-07-15's link moved with the code, still found by `--orphans`; PLAYTEST unchanged: no visible change; KEYS unchanged; MAP touched: serve's config_server line names the page source; plan deleted; worktree deregistered, branch deleted, directory left (O3); no journal.

### config-domain-split

Config has nine domains in canonical order (player, game, graphics, sound, hud, input, loadouts, recording, server) with new game, sound and recording default files (values moved verbatim); a cross-domain line warns and the rest of its domain applies; the live rule goes by domain; `applyDisplaySetup` leaves `view_mode`; the configure page has game, sound and recording forms. Unverified: the page and the in-game menu were not opened (P-CFG-20). Reviewer notes left: the plan's smoke item rests on a wrong premise (shipped `view_mode = first` vs schema default `side`), the merged `GET /config` text interleaves section header comments in descriptor order.

MERGED 01f1cb9, 491 tests + 2 smoke.

Checklist: STATUS touched: config bullet (domains, cross-domain rule), bars bullet (`speed_unit` domain); issues touched: 26-09-19-11 (b) closed, 26-09-19-10 retitled with its link; PLAYTEST touched: P-CFG-20; KEYS unchanged: no bindings; MAP touched: config line names the nine domains; plan deleted; worktree and branch below; no journal.

### tutorial-armory-gallery

Booths are glowing floor outlines (pads gone) with a model each; armour first on every strip floor; grenades and mines in a payload-by-chassis grid under the medium floor with melee in front; turrets, rail gun, hook and six small arm guns (tag "UTILITY ARM:") on the west wall; seven popups queue until dismissed; from k_volcano a non-flag arm reverts to grenades, respawns included; name signs take a manifest `prefix`; the ball launcher sits in a niche behind the 2 m pipe extension. No art critic (D3); model sizes and outline glare are for P-MOD-28.

MERGED b8e4207, 491 tests + 2 smoke.

Checklist: STATUS touched: tutorial bullet (armory, popups, flag purge), maps bullet (sign prefix), trims for the cap; issues touched: 26-09-22-00 closed by the coder (no dangling link), nit-26-10-26-22 (a) (g), low-26-10-27-10 (h), nit-26-10-26-23 (b) reworded, low-26-10-28-02 filed with link; PLAYTEST touched: P-MOD-28, P-MAP-31 added, P-MOD-26 tag line; KEYS unchanged: no bindings; MAP unchanged: headers modified only, none added, moved or deleted; plan deleted; worktree deregistration below; journal in the worktree folded into this log (niche controller, D10).

### configure-navigation

The configure panel has a top bar (home with the shield mark, play, record, settings, loadouts, info) with sub-tab rows over fourteen pages; info embeds `GET /info?embedded` in a frame without its wordmark; the tutorial lock applies from start-up. Unverified: no browser opened and the script never parsed (issue 26-10-28-03); a brace count balances. The info frame does not resize when the status line grows while info is open (reviewer nit).

MERGED 653ed4b, 491 tests + 2 smoke.

Checklist: STATUS touched: browser panel bullet (plus trims for the cap); issues touched: low-26-10-28-03 filed with link; 26-09-07-15, 26-08-04-06, 26-09-30-40 unchanged; PLAYTEST touched: P-CFG-21; KEYS unchanged; MAP unchanged: no header added, moved or deleted (`logo_svg.hpp` gains a constant); plan deleted; worktree deregistration below; no journal.

### drop-spawn-bands

Drop has one spawn zone per team, the outer fifth of the play circle on its side (team 1 south, team 2 north), 2 m inside the wall, covering open water and two corner tower tops each in part (D20). Running the generator twice on `main` reproduces the files.

MERGED ffdf159, 491 tests + 2 smoke.

Checklist: STATUS touched: maps bullet (drop); issues touched: 26-09-30-28 loses `SPAWN_DIAGONAL_M` and the stale test-header point; PLAYTEST touched: P-MAP-32; KEYS unchanged; MAP unchanged: no header added, moved or deleted; plan deleted; worktree deregistration below; no journal.

### left-hand-look

The wrist laser is a 20x10x30 mm stud in the player colour on the back of the left hand, the beam from its front face (issue 26-10-26-09 closed); the shotgun break reload keeps the left fist, back of the hand up, through the whole reload; the hands scene script gained a shotgun-reload block. No art critic (D3); P-ARM-26 carries the looks. The plan's "bottom face centre is P + u*c" omits the forward offset; code and Doxygen have it right.

MERGED ca15725, 491 tests + 2 smoke.

Checklist: STATUS touched: wrist laser bullet, arm bullet (arm guns), slice-frame bullet wording, trims for the cap; issues touched: 26-10-26-09 closed by the coder (no dangling link), 26-09-30-09 (a) dropped; PLAYTEST touched: P-ARM-26 added, P-ARM-13 stud wording; KEYS unchanged; MAP unchanged: no header added, moved or deleted; plan deleted; worktree deregistration below; no journal.

### flag-glow-bounds-purple

The 3D flag patch glows bright in its team's effect colour in every phase; play bounds default to purple (drop turns purple; skatepark sets it explicitly). Tests pin the default and the export round trip; the glow is GPU-only (P-REN-34).

MERGED 1a7ab00, 491 tests + 2 smoke (after D23).

Checklist: STATUS touched: play bounds bullet (grid colour, flag glow), trims for the cap; issues unchanged: none named; PLAYTEST touched: P-REN-34, "yellow" grid wording in P-WPN hover mine, P-MAP-04; KEYS unchanged; MAP unchanged; plan deleted; worktree deregistration below; no journal.

### overlay-path-throttle

The overlays worker keeps each tracked or lasered agent's predicted path and rebuilds it every 5 ticks or when the agent leaves it; reused tubes are trimmed from the agent's current body (D27). The bench criterion is unmet and unmeasurable with today's scenarios (D26).

MERGED f75256b (deps fix eef2520, D28), 492 tests + 2 smoke.

Checklist: STATUS touched: previews bullet (20 Hz paths), trims for the cap; issues touched: low-26-10-28-04 filed with link; PLAYTEST touched: P-VIS-09; KEYS unchanged; MAP unchanged in text: new header `app/agent_path_cache.hpp` sits in the app module next to `world_overlays.hpp` (MAP names app's key headers only); plan deleted; worktree deregistration below; no journal.

### thin-weapon-rail (merged after the run, on the developer's floor decision)

The rail under robot-carried guns is 40 mm wide, and the claw saddle stays at least hub plus a jaw wide. The hold gun-share floor is 0.008 (D29), and three stale gun residuals are dropped; the kernel hash is unchanged. The tester's two review findings (a misplaced comment, a stale `<= 0.010` test literal) were fixed in one round. The reviewer_low nit (the thin-rail case of `SaddleWidthIsTheLargerOfClampAndHubWidths` relies on the hub term winning at the swept radii) is left as is. The tester notes that `hold_table_test.cc` still compares cover residuals to the literal 0.300.

MERGED 4f1530d, 492 tests + 2 smoke, gates green.

Checklist: STATUS touched (utility arm bullet: rail width, hold rules); issues unchanged (nothing deferred); PLAYTEST touched (P-ARM-27); KEYS unchanged (no bindings); MAP unchanged (no header added or moved); plan deleted; worktree and branch removed below; journals none.

## Points of attention

- Plans: three plans carried a criterion their own constants or geometry could not meet (course-fixes' bowl lip, armory's niche controller, drop's tower axes inside a 2 m inset), and one rested on an unmeasured premise (overlay throttle's bench). A planner check that numbers a criterion depends on are computed, not assumed, would have caught all four.
- Plans: thin-weapon-rail's scope excluded the hold table that its own change invalidates; a "derived data this change invalidates" line in the plan template would surface it.
- Agents: two red mains came from tests' BUILD deps (tester-added dep, tester never ran `unused_deps.py`); the tester brief should name the dependency gates, or the tester agent file should.
- Agents: a round-1 coder edit broke the configure page's script (stray `}`) and only the re-review caught it; nothing parses page scripts (issue 26-10-28-03).
- Tools: entering a worktree with `EnterWorktree` removes other worktrees from the sandbox's write list, so agents working there lose write access; staying at the repo root and pointing agents at worktree paths works.
- Tools: the scene viewer cannot run unattended here (auto mode denies leaving the sandbox; no GPU inside it), so no art critic ran this series (O1).
- Tools: worktree directories cannot be removed ("Device or resource busy"); they pile up (O3).
- Tools: a full-suite run concurrent with another agent's build timed out one unnamed test (D23); the gate run should print failing targets.
