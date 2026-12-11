Next: D7, O2

# Playtest automation series

Runway: PLAN-RUNWAY-playtest-automation. Pieces in the runway's order, starting with PA-1 (PLAN-playtest-check) and PA-2 (PLAN-scene-trace-expect).

## Decisions

- D1: no runway piece was planned when the series started; the orchestrator drafted PA-1 and PA-2 through two planner subagents in parallel (disjoint files: scripts/check_docs_refs.py vs tools/scene_viewer), each told to set `Status: ready` only when no decision is the developer's.
- D2: both planners returned `Status: ready` with no open points (PA-1 Pair low, PA-2 Pair normal); both plans were committed and run as two parallel coder lanes.
- D3: PA-1's gate goes live at its merge; PLAYTEST.md is cleaned on main from the branch checker's findings before that merge, so main never goes red.
- D4: the checker's 55 findings on PLAYTEST.md were all fixed in the file; `/info` (3 steps) is a URL path of the `--configure` server, not a chat command, so those steps now name the configure page's info tab instead of teaching the checker URLs.
- D5: F4 and F8 have no binding; KEYS.md gained a row for them rather than rewording the steps that check they do nothing. Spectate steps that said F8 now say 8 on the spawn screen.
- D6: the tester's last two contract gaps on PA-1 (the catalogue root of `playtest_errors` is unstated; `main`'s default skip and `cannot read` line untested because they need git) stay as nits; no third round.

## Open points

- O1: `configs/tester.server.cfg` (untracked, yours) sets `map_path = maps/arx_novena_ta.ubdmap`, which names no map file.

## Plans

### PLAN-playtest-check (PA-1)

`check_docs_refs.py --check` now runs a PLAYTEST.md pass (headings and step IDs, step and issue references, repo paths, map names, chat commands, keys, relative wording) and fails the merge gate on any finding; `--playtest PATH` runs it alone. PLAYTEST.md was cleaned of its 55 findings on main before the merge. Coder_low, tester (two passes), reviewer_low mergeable; one docstring-only contract-gap round.

MERGED 39604c4, 992 unit + 22 smoke tests.
- STATUS: unchanged (no game behaviour).
- issues: unchanged (none filed or closed).
- PLAYTEST: touched, 55 references fixed; 843 open steps, none added or retired.
- KEYS: touched, F4/F8 row.
- MAP: touched, `scripts/` list.
- ORCHESTRATION: touched, gate paragraph and "Setup that runs".
- plan file: deleted; runway PA-1 section trimmed to follow-ups, State updated.
- worktree and branch: removed.
- journals: none.

## Points of attention
