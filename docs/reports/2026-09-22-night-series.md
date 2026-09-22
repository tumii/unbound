# 2026-09-22 night series (dash energy, HUD overcharge ring, loadout pips, scoreboard presence), unattended

Next: D9, O6

## Decisions (D)

- D1: dash plan: the reviewer confirmed the tester's contract gap (step() never stated the dash cost or the dash tick's own regen) but called it non-blocking; by the loop rule I ran it as a contract-gap round (headers + `energyDrainPerSecond()` accessor, tester re-pointed and fixed three test nits). Not counted against the budget. I read the one-line-code diff myself instead of a second reviewer pass.
- D2: dash plan had no art critic: nothing a player sees changes except the existing HUD energy bar holding longer.
- D3: HUD plan: the art critic's should-fix (the bearing arc can never show during an overcharge, 0.45 < 0.6 under `max`) is the plan's own constants implemented as specified, so no fix round; the choice of constant or rule is O3.
- D4: HUD plan: I asked the coder for a `--fov <deg>` scene-viewer flag (tooling, not in the plan) so smoke (b)'s zoomed wedge could be photographed; reviewed as tooling.
- D5: loadout plan: fix round 1 (pip column offset measured from the window edge; reviewer nit and critic should-fix agree) plus the tester tightening two weak tests. The critic's non-grenade-arm evidence gap I closed with a second batch from a corrected throwaway config (heavy protector, light grapple) and judged that reshoot and the spacing myself rather than a second critic pass.
- D6: loadout plan: the "Ground_mine" / "Ground mine:" pair on one panel is the plan's own Out item (capitalisation), filed as ISSUES "Loadout-pips leftovers" (d), not a fix round.
- D7: scoreboard plan: the grey row did not come from the restart (all 24 restart cells pass on the old main) but reproduced through a team switch, spectating, ladder promotion and the slice-wars round reset; coder_high fixed that instead of applying the stop rule, and reviewer_high agreed the invariant ("however it got there") covers it. The UDP reproduction was skipped.
- D8: scoreboard plan round 1 was headers (removeAgent / scores() Doxygen) and tests (reviewer_high's F1 must-fix slice-wars presence pin, vacuous row checks, R2 takeover check, host-ego test): a contract-gap round, not counted; merged without a second reviewer_high pass.

## Open points (O)

- O1: dash balance is one knob, `k_dash_jet_efficiency` = 0.9: heavy lunge ~32 m/s with a 3.2 s dead arm, light ~5.3 m/s (PLAYTEST 598, 599).
- O2: the light dash may no longer clear the tutorial dash wall; if so it is a map-editor change for you (PLAYTEST 600).
- O3: overcharge ring vs hit direction: while overcharged, a hit's bearing arc never shows (ISSUES "HUD-overcharge-ring leftovers" (a), PLAYTEST 602). Pick: raise `k_hurt_ring_peak_alpha`, lower `k_overcharge_ring_alpha`, or change the vertex rule.
- O4: the scoreboard fix explains your 2026-09-22 grey row only if that match was duel/shootout/slice_wars, or the player switched team or spectated, or it was the host's own row. If it was plain roam/tdm, say so and send a log (PLAYTEST 607).
- O5: reviewer_high suspects, by reading only, that a round-based match can stall in intermission after a duelist quits mid-match (ISSUES "Scoreboard-presence leftovers" (b)); worth a plan if PLAYTEST 610 confirms it.

## Plans

### PLAN-dash-energy-and-magazine-swap

A dash now costs its CSV energy, adds 0.9 of what jetting that energy would add, and pauses regen for the time regen needs to earn it back (light 0.6 s, medium 1.07 s, heavy 3.2 s). Switching back to a partly spent magazine weapon cancels its passive reload. One contract-gap round (D1), no fix rounds, reviewer: mergeable with nits.

MERGED `46fffd6`, `bazel test //...` 194/194.

- STATUS touched: overcharge/dash paragraph, magazine paragraph.
- ISSUES touched: "Overcharge-state leftovers" (d) closed, (e) re-judged (still needed); new "Dash-energy leftovers".
- PLAYTEST touched: 524, 528 superseded, 525 amended, new §DI 598-601.
- KEYS touched: `dash_while_carrying` note (overcharge durations).
- MAP unchanged: headers modified only, none added, moved or deleted.
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: none.

### PLAN-hud-overcharge-ring-and-minimap-fov

The hurt ring now holds a steady cyan ring for the whole overcharge, dash included, and the HUD minimap shows the ego's live FOV as two edges in the 3D ego view. Reviewer: mergeable, nits only; art critic: no blockers, both features right at 720p/1080p for all suits, one design-level should-fix (O3). No fix rounds.

MERGED `0f02577`, `bazel test //...` 194/194.

- STATUS touched: hurt ring paragraph, minimap (a), scene viewer flags (`--fov`).
- ISSUES touched: new "HUD-overcharge-ring leftovers"; the disallowed-edge entry (l.577) unchanged, no new edge.
- PLAYTEST touched: new §DJ 602-603.
- KEYS unchanged: no binding added or changed.
- MAP unchanged: five headers modified, none added, moved or deleted.
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: none.

### PLAN-loadout-capacity-pips-and-grenade-descriptions

The loadout screen's capacity block is one pip row per suit capacity slot, labelled with the occupying weapon position (a medium riding the large slot reads "2 large ●●●○"), and a grenade arm shows one description line each for chassis and payload, in game and in the browser tab. Reviewer: mergeable, nits; the JS mirror matches the C++ rule. Art critic: no blockers; one fix round for the pip spacing (D5).

MERGED `00a37b3`, `bazel test //...` 194/194.

- STATUS touched: loadout screen v2 paragraph (capacity rows, grenade lines, `/loadout_tables` shape).
- ISSUES touched: "Loadout-screen-v2 leftovers" (c) and the zero-capacity half of (e) closed; new "Loadout-pips leftovers".
- PLAYTEST touched: new §DK 604-606.
- KEYS unchanged: no binding.
- MAP unchanged: four headers modified, none added, moved or deleted; the `loadout_stats.hpp` line still fits.
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: none.

### PLAN-scoreboard-reconnect-presence

A connected player's scoreboard row no longer turns grey through a team switch, spectating, a ladder promotion or a slice-wars round reset, which also fixes the host's own row and every joiner in round-based modes. The restart path was sound and is now pinned by a 24-cell matrix. High pair as planned; reviewer_high: correct fix, one must-fix test, closed in a contract-gap round (D8).

MERGED `dd520a0`, `bazel test //...` 194/194.

- STATUS touched: stable per-player id / presence paragraph.
- ISSUES touched: new "Scoreboard-presence leftovers" (root cause, the suspected intermission stall, doc gap); `m_stats` pruning entry unchanged (out of scope).
- PLAYTEST touched: new §DL 607-610.
- KEYS unchanged: no binding.
- MAP unchanged: three headers modified (doc and one private helper), none added, moved or deleted.
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: `.handover/scoreboard-reconnect-presence.md` in the worktree folded into ISSUES and deleted with the worktree.

## Points of attention

- Resuming an agent while the session stands in its worktree is refused (protected checkout); ExitWorktree(keep) before every SendMessage, as the loop already says for `cd` -- the `cd` alone does not work because the shell resets to the worktree.
- A fresh worktree needs `bcr.bazel.build` reachable for Bazel and the pre-commit hook; worth a line in the coder/tester agent files.
- A worktree-isolated session refuses compound shell commands that write outside it; screenshot scripts go through Write and a plain run outside the sandbox.
- The scene viewer grew `--fov`; it still cannot show `ViewMode::k_side` (its `--camera side` is a third-person orbit), a scrolled menu or a hover tooltip. A throwaway `UNBOUND_CONFIG_DIR` was enough for non-default loadout rows.
- Plans: the HUD plan's constants (0.45 peak under a 0.6 floor with `max`) contradicted its own design sentence; a planner check "do the stated numbers satisfy the stated behaviour" would have caught it. The scoreboard plan's stop rule was written for "no grey row", and a grey row from another path was a judgement call; say in a diagnosis plan whether a nearby cause counts.
- `scripts/dependency-graph.sh --check` stays red on main (tracked render edges), so criterion "passes" in plans cannot be met until that entry is fixed.
- `collision_performance_test` flaked once more under load (coder run, plan 1).
