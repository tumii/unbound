# Run log: commands series (2026-11-03)

Next: D3, O1

Plans, in run order: default-drop-duel, commands-1-force, commands-2-internal-maps, commands-4-ready-state, commands-5-ready-commands, commands-6-countdown-event, commands-7-ready-gate, commands-9-vote. Plans 3 and 8 of the series were not ready at the start.

## Decisions taken without the developer

- D1: All eight plans were committed to `main` before the run. Plans with disjoint file sets run two at a time: default-drop-duel beside commands-1-force; the rest follow the series' own sequencing lines.
- D2: Merges go around your uncommitted `docs/backlog/` edits, as answered in the speed lance run: no merge touches `docs/backlog/`.

## Open points for the developer

## Plans

### default-drop-duel
The shipped config and the compiled defaults now host the duel on `drop` with no bots. One review round, no findings beyond nits; the `game_mode` comment names `/force mode`, which commands-1-force delivers.
MERGED f18f378, 540 unit + 2 smoke.
Checklist: STATUS touched (Game modes bullet 1); issues unchanged (none filed or closed); PLAYTEST touched (setup line: default is duel, steps with bots mean tdm + 5 bots; P-MOD-45 added); KEYS unchanged (no binding); MAP unchanged (no header added or moved); plan deleted; worktree and branch removed; no journals.
