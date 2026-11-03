# Run log: commands series (2026-11-03)

Next: D6, O3

Plans, in run order: default-drop-duel, commands-1-force, commands-2-internal-maps, commands-4-ready-state, commands-5-ready-commands, commands-6-countdown-event, commands-7-ready-gate, commands-9-vote. Plans 3 and 8 of the series were not ready at the start.

## Decisions taken without the developer

- D1: All eight plans were committed to `main` before the run. Plans with disjoint file sets run two at a time: default-drop-duel beside commands-1-force; the rest follow the series' own sequencing lines.
- D2: Merges go around your uncommitted `docs/backlog/` edits, as answered in the speed lance run: no merge touches `docs/backlog/`.
- D3: Commands-6-countdown-event ran no art critic: the scene viewer cannot show match banners, and nothing emits the countdown until plan 7, whose P-MOD-47 covers the banners. Merges also went around an uncommitted edit of `PLAN-wrist-laser-reload.md` on `main` (planner work, touched by no merge).
- D4: Commands-5-ready-commands waits for commands-2 to merge, though its own dependencies (1 and 4) have landed: both edit `chat_commands`, `game_host` and `app/session.cpp`.
- D5: Commands-7-ready-gate and commands-9-vote run in parallel after plan 5: they share only `game_host` test files; the later one merges `main` into its branch if they conflict.

## Open points for the developer

- O1: Plan 9 asks for a backlog item "restrict `/force` once authentication exists" (today every player may run every `/force` and `/dev_test_map`, as you decided). `docs/backlog/` is yours, so I did not write it; add it if you want it tracked.
- O2: A joiner's `/y` or `/n` sent within 1 s of their previous chat line is refused by the chat cooldown (`world/chat_rate.hpp`), so a quick change of ballot, or a ballot right after chatting, is lost with "chat blocked". The caller never needs `/y` (the call counts as yes) and the host has no cooldown. Answered: "A command is no chat message, the flood protection is only for chat messages other players see"; filed as ISSUE 26-11-03-17 for a plan.

## Plans

### default-drop-duel
The shipped config and the compiled defaults now host the duel on `drop` with no bots. One review round, no findings beyond nits; the `game_mode` comment names `/force mode`, which commands-1-force delivers.
MERGED f18f378, 540 unit + 2 smoke.
Checklist: STATUS touched (Game modes bullet 1); issues unchanged (none filed or closed); PLAYTEST touched (setup line: default is duel, steps with bots mean tdm + 5 bots; P-MOD-45 added); KEYS unchanged (no binding); MAP unchanged (no header added or moved); plan deleted; worktree and branch removed; no journals.

### commands-1-force
Commands take `/`, `\` or `!` plus a letter; every change sits under `/force`, `/map` and `/mode` only list, and `/help` prints the list. One review round, two nits. A joiner's second command line within 1 s is refused by the existing chat cooldown (`world/chat_rate.hpp`), which the smoke had to work around.
MERGED a5415c8, 540 unit + 2 smoke.
Checklist: STATUS touched (Server, admission, commands: grammar bullet); issues unchanged (26-09-15-15 and 26-09-28-22 stay open as the plan says); PLAYTEST touched (46 old command forms moved to `/force`, P-MOD-42 and P-MOD-43 added); KEYS touched (Chat commands section with the help list); MAP unchanged (no header added or moved); plan deleted; worktree and branch removed; no journals.

### commands-6-countdown-event
`MatchEventKind::k_countdown` decodes, shows as a neutral "3", "2", "1", "GO" centre banner and stays out of the event log; nothing emits it yet. One review round, no defects; unphotographed (D3).
MERGED 296befe, 540 unit + 2 smoke.
Checklist: STATUS unchanged (nothing emits the event yet; plan 7 rewrites the match-flow bullet); issues touched (26-11-03-13 filed: net decoders without Doxygen, linked in `net/messages.hpp`); PLAYTEST unchanged (plan 7's P-MOD-47 covers the banners); KEYS unchanged (no binding); MAP unchanged (no header added or moved); plan deleted, references to plans 1 and 6 in the remaining plans rewritten; worktree and branch removed; no journals.

### commands-4-ready-state
Match state now records who is ready per warmup, with the per-team strict majority, `/force ready`'s forced flag and the clearing rules; nothing gates on it yet. Round 1 closed contract gaps only (one Doxygen clause, a four-team test and a server-level refusal test), so it did not count against the budget.
MERGED 0bdf237, 540 unit + 2 smoke.
Checklist: STATUS touched (Game modes, match flow: ready bullet); issues unchanged (none filed or closed); PLAYTEST unchanged (plans 5 and 7 carry the steps); KEYS unchanged (no binding); MAP unchanged (no header added or moved); plan deleted, references in plans 5 and 7 repointed; worktree and branch removed; no journals.

### commands-2-internal-maps
`maps/internal_maps.txt` marks cave_stress, rolling_hills_1600x1600, testbed and tutorial internal: a server config may still start on one, `/map` and `/force map` see only the listed maps, and the unlisted `/dev_test_map` reaches all. One review round, nits only; `/dev_test_map` has no permission gate, like every command (ISSUE 26-09-15-15 stays open).
MERGED 30b2772, 540 unit + 2 smoke.
Checklist: STATUS touched (Server, admission, commands: internal maps); issues unchanged (26-09-15-15 stays open); PLAYTEST touched (9 internal-map steps moved to `/dev_test_map`, P-MOD-44 added); KEYS unchanged (`/dev_test_map` is undocumented by design); MAP touched (`world` leaves: map catalogue); plan deleted; worktree and branch removed; no journals.

### commands-5-ready-commands
`/ready` toggles a player's ready in warmup and `/force ready` passes the warmup; `GameHost` broadcasts each change with the per-team tally, and local play answers "local play starts without ready". One review round, nits only. The local-play answer has no test seam and rests on P-MOD-46.
MERGED 7303219, 540 unit + 2 smoke.
Checklist: STATUS touched (Game modes, match flow: ready commands); issues unchanged (none filed or closed); PLAYTEST touched (P-MOD-46 added); KEYS touched (help list gains `/ready` and `/force ready`, ready sentence); MAP unchanged (no header added or moved); plan deleted; worktree and branch removed; no journals.

### commands-9-vote
`/vote <map> [<mode>]` and `/vote <player> kick|spec|core|deep|merc` run one vote at a time with `/y` and `/n`; the caller counts yes, a majority of all humans passes it at once, silence for 30 s or an unreachable yes fails it, a map change cancels it. Round 1 closed contract gaps only (public line formats, the tick timing, a wrap; the idle test made exact), so it did not count against the budget. The `session.cpp` vote paths have no test seam (ISSUE 26-11-03-14); the ballot cooldown is O2.
MERGED 9720364, 541 unit + 2 smoke.
Checklist: STATUS touched (Server, admission, commands: votes); issues touched (26-11-03-14 filed and linked in `app/session.cpp`); PLAYTEST touched (P-MOD-48 added); KEYS touched (14-line help list, vote sentence); MAP touched (`server`: chat_commands description, `vote.hpp`); plan deleted; worktree and branch removed (forced past a stray empty `.vscode` file); no journals.

### commands-7-ready-gate
With counting humans present, warmup lasts at least `warmup_s`, then waits for the ready majority (or `/force ready`), counts down 3, 2, 1 as banners and goes live; local play and bot-only matches keep the clock. One review round, no defects; about 30 warmup tests now force ready. Joiners see the new phase up to 2 s late (ISSUE 26-11-03-15). The banners are unphotographed (scene viewer cannot show them); P-MOD-47 covers them.
MERGED 049c8dc, 541 unit + 2 smoke.
Checklist: STATUS touched (Game modes, match flow: ready gate); issues touched (26-11-03-15 match-state lag and 26-11-03-16 test leftovers filed, linked in `server/game_host.cpp` and `server/game_host_commands_test.cc`); PLAYTEST touched (setup line: `--host` warmup waits for `/ready`; P-MOD-45 and P-MOD-46 reworded; P-MOD-47 added); KEYS unchanged (no new binding or command); MAP unchanged (no header added or moved); plan deleted; worktree unlocked and removed; no journals.

## Points of attention

- Splitting the series by file set paid off: eight plans landed in one sitting with no impasse and no counted fix round, and two coders could run side by side on disjoint sets. Plans 5 and 9 named only their dependencies, not their file overlap with plan 2; checking that by hand avoided a conflict.
- Three plans needed a contract-gap-only round, each for the same pattern: behaviour documented on a private member or missing from a `\detail` bullet the plan named. The planner could add "every format and timing a test asserts sits in a public `\detail`" to the ready checklist.
- The existing 1 s chat cooldown shaped tests in four plans (fresh hosts per line) and is now a design question for ballots (O2). Agents found it by surprise each time; it is now named in STATUS-adjacent issue text and in this log.
- `app/session.cpp` executors have no test seam; every command plan leaves a piece there to playtest only (ISSUE 26-11-03-14).
- The scene viewer cannot show match banners, so the countdown went unphotographed; a banner flag in the viewer would let the critic judge them.
- A worktree locked by its coder survives the coder's end; unlocking is needed before removal. Stray read-only empty `.vscode` files appear in worktrees and block a plain `git worktree remove`.
