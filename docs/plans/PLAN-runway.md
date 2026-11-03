# PLAN-runway: planning runway (not a plan)

Status: runway (never run: no coder, tester or reviewer works from this file)

The planner's ranking of `docs/backlog/` for the next planning sessions. It is named `PLAN-` only because that is the one path the planner may write; the planner rewrites it when a draft is planned, lands or changes.

The commands series has landed (plans 1, 2, 4, 5, 6, 7, 9 merged and closed; 3 and 8 were never made ready). Nothing else touches `rules/match.*`, `server/game_host.cpp` or `app/session.cpp` right now.

## Ranked

1. **`fix-match-rules-and-lives.md`**, split in two by the developer:
   - Part 1 `PLAN-match-rules-1-scores-and-local-respawn.md`: **ready**. Teamless score limit per player, teamless lives, local respawn in place.
   - Part 2 `PLAN-match-rules-2-spawn-gate-and-flags.md`: **ready**, starts after part 1 merges. Decided:
     - A team at 0 lives in live gives no body to anyone, first spawns included; a team switch onto a team with lives stays allowed.
     - Nobody gets a body before a team pick in a mode with teams (roam and arena keep team 0, their only team). A joiner without one is refused "pick a team first". The host's bodiless start stays at the session and is documented and tested, not moved into the `GameHost` constructor (26-10-29-03). The tutorial's `setAgentWeapons` is accepted.
     - Flag carriers must lose the flag item when go-live's `ResetFlags` sends flags home (26-10-28-13; `GameServer`'s `ResetFlags` sets `m_world.flags` only).
     - The nits 26-10-28-14 and 26-10-29-08.
2. **Out-of-band terrain reply amplification** (26-10-26-01), carved out of `ship-v0-and-packaging.md`: the only open item that gates a public v0 without a plan. Small, `net` responders + `session.cpp`, done-when stated in the issue; likely `Pair: low`. Disjoint from part 1 except `session.cpp`; run it after part 1.
3. **`open-decisions-review.md`**: a session with the developer, no coder cost; closes about 19 decisions and lagging guidance (`deviation-boom-blaster-push-only.md` stale, `configs/tester*.server.cfg` set a removed key, deviation files that belong in `under-playtest-*`). Makes later drafts cheaper.
4. **`playtest-findings-11-02.md`, UI half** (SELECT TEAM dim 60 %, loadout numbers in a key-styled column of their own): quick, likely `low`. The armour bullets wait for the pack-ridge backlog item named in the 11-02 polish run (O6).

## After those, in order

5. **`LATER-revisit-event-handling.md` with `fix-muzzle-and-aim-line.md`**: the muzzle draft's first decision (fix the moving-shooter origin now or with shooter-authored shots) is that session's question. One interactive session for both.
6. **`carry-remote-presentation.md`**: gates v0 through P-NET-18 to -22; its decision (carry authoritative remote presentation, wire cost) belongs with item 5's wire and event decisions.
7. **`clear-arm-ready-paths.md`**: two highs (26-10-20-03, -04), animation and art; decide the clearance rule (hard assert vs. measured graze depth) first.
8. **`finish-tutorial-for-v0.md`**: blocked on one full developer run (its "Decide first").
9. **`ship-v0-and-packaging.md`**: re-derive the open rows after items 1 and 2 land; Linux tarball (`dist/` has only the Windows zip) and Windows verification (P-WIN-05) remain.

## Not now

- `style-the-flags.md`: one line, no content yet.
- `MUCH-LATER-proximity-voice-chat.md`, `REDO-BROKEN--add-gamemode-slice-wars.md`, `ZZZ-housekeeping.md`: not asked for now.
- `watch-git-lock-and-worktrees.md`: a watch item, not work.
- `FIX-verify-map-editor-js.md`: low issues only.
- `commands-and-voting.md`: plans 3 and 8 of the series are not ready; the developer decides whether they come before item 1.

## Possibly unrecorded findings

A keyword search of `docs/issues/` and `docs/STATUS.md` found nothing for these `playtest-findings-10-28.md` bullets; if that holds, the draft is their only record:

- ball launcher ball gets stuck on self on the arm slot;
- shotgun on the arm slot reloads with the left arm;
- mortar and similar take too much screen space when moving straight;
- leg animation reads as walking while the player is practically sprinting;
- minimap draws the glowing outlines of buildings;
- the page no longer showed the server on the correct address (the server-address plan was removed until the next playtest; `open-decisions-review.md` "Parked work without a home").
