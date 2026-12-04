# VGS series: lines, grid keys, menu, grid view

Next: D6, O5

Plans in order: PLAN-vgs-lines, PLAN-vgs-grid-keys, PLAN-vgs-menu, PLAN-vgs-grid-view.

## Decisions (D)

- D1: The four plans run one after the other, as the developer asked, although PLAN-vgs-grid-keys allows a parallel lane beside PLAN-vgs-lines.
- D2: PLAN-vgs-menu merges although, with the menu open during a vote, the Y/N rows fall below the 240x120 box's cut-off (art critic finding; a regression against the old 5-row root). Accepted as transitional because PLAN-vgs-grid-view, which draws every row in the grid, runs right after it in this series; its critic batch checks the vote rows explicitly.
- D3: The art critic's predicted sideways overflow of role-page digit rows ("[0-9] Enemy capper incoming! [1-9: 5-45 s]", about 42 characters in a box that fits about 32 at 720p) is not fixed in PLAN-vgs-menu; PLAN-vgs-grid-view replaces the list drawing and its `--voice-role` makes the role pages shootable, so its critic batch checks them.
- D4: In PLAN-vgs-grid-view's fix round, cut cell labels end in "..." and line 2 is cut back to the last whole word or hyphen-ended part ("the best...", "the flag-..."), rather than mid-word; chosen by the orchestrator after the coder's first mark cut "the best yo...".
- D5: The fix round's pictures (gutters, one-line "[C] Compliment", marks) were judged by the orchestrator from a 12-shot batch (`generated/sv/vgs-grid-view/r2/`), not by a second critic run, after the critic's mergeable verdict.

## Open points (O)

- O1: The four plan files were committed on main (921c408) with `git commit --only`, leaving the developer's staged backlog, PLAYTEST and routes changes untouched. Right after it, `routes/arx_novena_ta.json` showed as untracked instead of staged; its file is unchanged on disk. Resolved: the developer committed it in c121460.

- O2: 13 older worktrees from earlier sessions are still registered under `.claude/worktrees/` (agent-a1d2…, agent-a2868…, playtest-2649A, route-pass-clusters and others). This run leaves them alone; say which can go.
- O3: Seven voice-menu cells cut their label ("Awww, / that's too...", "What is / the flag-...", "Enemy / stand is...", and four more). Short menu labels separate from the spoken text, or a different cell rule, is your call: ISSUE 26-12-04-06 lists them with a suggestion.
- O4: Art-critic taste items for you: the closed poll panel is now a 408x124 slab with its lower half empty all warmup; empty grid positions are nearly invisible on dark ground; the 10 px text is soft (the HUD's small-text look; "l" reads as "1"); the 168 px speed bars are shorter than the minimap is tall at 720p; the voice box's grey border beside the teal status box and its fixed amber keys are filed in ISSUE 26-12-04-05 (d).

## Plans

### PLAN-vgs-lines

The 47-line catalogue, direction and time arguments on a 6-byte voice wire, and `//unbound/game:voice_rules` with the server's role gate landed in one coder pass and one review round with no defects; the empty-sample loader skip moved into step 1 to keep it green. Review nits: a malformed delivered call reaches `voiceChatText` against its `\pre` (filed as ISSUE 26-12-04-01); the "timed_text non-empty exactly for timed shapes" promise has no whole-table test. No pictures (nothing visible beyond chat text).

MERGED 897ef50, 914 unit + 19 smoke tests.

- touched: STATUS `docs/status/network.md` (new voice commands bullet); STATUS.md summary unchanged (still holds)
- touched: issues (nit-26-12-04-01 with code link in `session/voice_feed.cpp`); none closed
- unchanged: PLAYTEST (no line reachable from the menu yet), KEYS (no binding)
- touched: MAP (`//unbound/game` voice line: `voice_rules`, the new `voice_line` types)
- plan file deleted; worktree and branch removed; no journals


### PLAN-vgs-grid-keys

The 15 voice-grid bindings (`bind_voice_top/mid/bot_1..5`, defaults Q-T, A-G, Z-B), the header-only leaf `//src/unbound/ui:voice_grid` and `shell::voiceMenuKeyOf` landed in one `coder_low` pass and one `reviewer_low` round, nits only; the bindings take effect with PLAN-vgs-menu. One file beyond the plan's list: `app/binding_resolve.hpp` Doxygen (accepted by the reviewer).

MERGED cb8fd6f, 915 unit + 19 smoke tests.

- unchanged: STATUS (the bindings do nothing until the menu reads them), issues (none filed or closed), PLAYTEST (nothing reachable), KEYS (rows come with PLAN-vgs-menu, as the plan says)
- touched: MAP (`ui` `voice_grid`; `shell` `keys.hpp` with `voiceMenuKeyOf`)
- plan file deleted; worktree and branch removed; no journals

### PLAN-vgs-menu

The full grid-keyed voice menu landed: pages by canonical path, role pages with direction and time arguments, Ready on W, keys read through `voiceMenuKeyOf`, role gating only through `voiceCallAllowed`. Fix round 1 closed the reviewer's two must-fix findings (undocumented stale-page fallback, now contract; one-frame empty box, close check moved after the funnel sync) and the plan-conformance point that R and its sub-pages exist only over an allowed leaf; re-review mergeable. Art critic: no blockers, pictures at 720p and 1080p of every stageable page; vote rows cut off while the menu is open (D2) and role-page digit-row width (D3) carried to PLAN-vgs-grid-view; role pages and Unready unphotographed (viewer cannot stage them), so they are in P-VGS-07/08.

MERGED f785a99, 915 unit + 19 smoke tests.

- touched: STATUS `docs/status/network.md` (voice commands bullet: the menu; poll bullet: W and the ready hint); STATUS.md summary unchanged
- touched: issues nit-26-12-04-02 (`letterOf` unused), -03 (page rebuild cost), -04 (forced-team close untested, stale `buildPage` comment), each with its code link; none closed
- touched: PLAYTEST new section VGS with P-VGS-07, P-VGS-08 (plan steps plus the critic's width and vote-row checks)
- touched: KEYS (voice-menu row rewritten, three rows for the 15 grid bindings)
- touched: MAP (`ui` `voice_menu`)
- plan file deleted; worktree and branch removed; no journals
- review nits left in code: `entryFor` returns a raw nullable pointer; one inline comment in `routing_test.cc`; the digit-row suffix " [1-9: 5-45 s]" is asserted literally (as header and plan write it)

### PLAN-vgs-grid-view

The open voice menu is a 3x5 keyboard grid at 10 px in a 408x124 box at the bottom-left edge, the speed bars shortened to 168 px so it fits under the left one (the fit bounds them by the menu), the event log 252 px tall, and the scene viewer stages role pages with `--voice-role`. Reviewer mergeable twice (nits); art-critic-ultra no blockers, both carried checks (vote rows, digit-row width) pass; its should-fixes inside scope (uneven gutters, "[C] Compliment" wrapping with the key alone, unmarked cut labels) were fixed in one round with 76 px cells and 3 px gutters and a "..." mark, judged from a new batch by the orchestrator (D4, D5). The reviewer was cut off once by the usage limit and resumed.

MERGED 2555d82, 915 unit + 19 smoke tests.

- touched: STATUS `docs/status/presentation.md` (HUD-is-data bullet: fit rule with the voice menu, the grid drawing), `docs/status/network.md` (voice menu draws as a grid); STATUS.md summary unchanged
- touched: issues low-26-11-10-20 rewritten to current numbers (left "km/h" 2 px above the menu box), nit-26-12-04-05 (voice-menu element leftovers), low-26-12-04-06 (Decide: short menu labels), each with its code link; none closed
- touched: PLAYTEST P-HUD-57 added, P-HUD-38's "Press V" line rewritten
- unchanged: KEYS (no binding), MAP (no header added, moved or deleted)
- plan file deleted; worktree and branch removed; no journals; scene scripts in `generated/sv/vgs-grid-view/`

## Points of attention

- Plans: a plan that changes a drawn text layout should state the measured characters per line at the default size and list which catalogue texts it cuts; PLAN-vgs-grid-view's two-line rule cut seven labels that the plan did not foresee, which turned into a fix round and a decision for the developer.
- Plans: when a plan in a chain makes a visible regression that the next plan repairs (the menu list hid the vote rows until the grid landed), say so in the first plan's playtest text, so the critic does not report it as new.
- Agents: art-coder-ultra cannot see pictures; a headless text-measurement probe gave it accurate numbers, but its hand-worked results of a later rule change were off once ("the flag-grab..." needs 16 of 14 characters). A one-line "measure, don't compute" in its brief for text layout would help.
- Tools: in a worktree-isolated session, a background `git rev-parse` watcher is refused as "too complex"; watchers on a branch head have to run from the main checkout.
- Tools: the sandbox has no git identity, so every agent committed with `-c user.name/user.email`; a repository-local identity (`git config user.name`) would remove that step from every brief.
