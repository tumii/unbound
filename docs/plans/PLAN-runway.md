# PLAN-runway: planning runway (not a plan)

Status: runway (never run: no coder, tester or reviewer works from this file)

The planner's ranking of `docs/backlog/` for the next planning sessions. It is named `PLAN-` only because that is the one path the planner may write; the planner rewrites it when a draft is planned, lands or changes.

The commands series has landed (plans 1, 2, 4, 5, 6, 7, 9 merged and closed; 3 and 8 were never made ready). Nothing else touches `rules/match.*`, `server/game_host.cpp` or `app/session.cpp` right now.

## Ranked

1. **`fix-match-rules-and-lives.md`**, split in two by the developer:
   - Part 1: **merged** (f4076e6).
   - Part 2 `PLAN-match-rules-2-spawn-gate-and-flags.md`: **running** (short fix series). Decided:
     - A team at 0 lives in live gives no body to anyone, first spawns included; a team switch onto a team with lives stays allowed.
     - Nobody gets a body before a team pick in a mode with teams (roam and arena keep team 0, their only team). A joiner without one is refused "pick a team first". The host's bodiless start stays at the session and is documented and tested, not moved into the `GameHost` constructor (26-10-29-03). The tutorial's `setAgentWeapons` is accepted.
     - Flag carriers must lose the flag item when go-live's `ResetFlags` sends flags home (26-10-28-13; `GameServer`'s `ResetFlags` sets `m_world.flags` only).
     - The nits 26-10-28-14 and 26-10-29-08.
2. **Out-of-band terrain reply amplification** (26-10-26-01), carved out of `ship-v0-and-packaging.md`: `PLAN-oob-query-token.md` **ready**.
   - Queries carry the Hello's address-bound token; an unverified one gets only the 9-byte challenge.
   - The panel resends until answered, and `/overview`'s budget is 400 ms.
   - Pair normal (a wire behaviour change).
   - Independent of the match-rules plans (one comment line in `session.cpp`), so it can run beside part 1.
3. **`open-decisions-review.md`**: **reviewed** with the developer; verdicts in the section below. `PLAN-decisions-closeout.md` (**ready**, `Pair: low`) removes the code links of the issues closed outright. Developer: it merges right after match-rules-2 lands, alone, because it invalidates most of the build cache once. Plans A–E below are still to write.
4. **`playtest-findings-11-02.md`, UI half** (SELECT TEAM dim 60 %, loadout numbers in a key-styled column of their own): quick, likely `low`. The armour bullets wait for the pack-ridge backlog item named in the 11-02 polish run (O6).

## Open-decisions review: verdicts (developer, planning session)

### Closed outright (links removed by `PLAN-decisions-closeout.md`, which deletes the files)

- 26-07-19-06 (c) protector turn rate: keep 720 deg/s and 1440 deg/s².
- 26-09-28-21 `MatchStateData::mode_changes`: approved.
- 26-09-19-10 loadout hint placement: leave it where it is.
- 26-10-06-01 anatomy proportions, 26-10-21-14 helmet optics: superseded by the armour notes in `playtest-findings-11-02.md`.
- 26-09-19-04 idle railgun tip: the tip above the helmet is accepted; the texts that call it wrong are corrected.

### For the orchestrator, on the developer's word

- Delete `docs/issues/low-26-10-01-02-suit-look-taste-decisions.md` (no code link; superseded by the 11-02 armour notes).
- Rewrite `docs/issues/low-26-09-07-18-weapon-rule-decisions.md`: drop (b), whose verdict is "keep". The refill is sequential: one item per period from the tick the pouch first goes short, never restarted by a throw, so the first new grenade takes the same time after a spam as after a single throw (`unbound/state/agent.hpp` `refill_remaining_ns`). (c) and (d) go to plan A.
- `docs/issues/low-26-09-20-21-flag-interaction-decisions.md`: deleted by `PLAN-flag-events-2-wording.md`; no rewrite needed. (b) is decided:
  - protectors never shoot flags;
  - the unearth point stays the flag's centre of mass;
  - the containment backstop keeps its current behaviour (not planting).
- `docs/issues/low-26-10-01-09-impact-armor-cost-decisions.md`: absorbed by the developer's collision-tuning draft (text below). Delete it, with its link in `src/unbound/physics/impact_damage.hpp`, when that draft's plan lands.
- `docs/issues/low-26-09-06-02-classic-map-orientation-check.md`: parked by the developer; stays open.
- Guidance:
  - Delete `guidance/deviation-boom-blaster-push-only.md` (the developer's explicit wish).
  - Rename `guidance/deviation-dash-energy.md` to `guidance/under-playtest-dash-energy.md`.
  - `guidance/deviation-mortar-fuse.md` stays a deviation.
  - The wrist crossbow needs no row in the weapons CSV; no open issue claims otherwise (searched).
- The server-address display problem (`playtest-findings-10-28.md`) is dropped: Connect works. Nothing to file.
- `docs/issues/low-26-10-01-07-ski-lock-behaviour.md` has no part (a) any more (only b–f, all fixes), so the review had nothing to decide there.

### For the developer by hand

- `configs/tester2.server.cfg` line 17 `shockwave_damage_percent = 0`: the key was removed from the game. The `configs/tester*` files are gitignored personal configs, so no plan can reach them: delete the line. `tester.server.cfg` no longer has it.
- Move this collision-tuning draft into `docs/backlog/` (agents do not write there):

  ```markdown
  # Collision tuning: player/player, player/ground, dash

  Player/player and player/ground collisions get one fine-tuning pass; the dash is handled in it too.

  ## Absorbs
  - 26-10-01-09: surface impact damage above 15 m/s costs armour on ski grabs and landings;
    a heavy dash head-on into a wall costs 13-19 % armour, and every dash overcharges
    1.6 / 2.13 / 3.2 s (light/medium/heavy), disarming the arm and dropping a carried flag.

  ## Decide first
  - One impact rule for agent-agent and agent-surface (today: `impactHitpoints` with the 15 m/s
    dead zone for crashes, a linear rule without dead zone for surface landings), or two?
  - Does a dash into a wall cost armour at all, and does the dash overcharge stay?
  ```

### Plans to write (planner), from the verdicts

- A. **Sim rule fixes**: `PLAN-sim-rule-fixes.md` **ready** (after the closeout). Kernel hash changes. Developer: no owner handling for mines; the placer must clear 4.8 m within the 3 s arming, friend and foe. Items:
  - a throw committed when overcharge starts refunds its item and clears the cooldown (26-09-07-18 d);
  - the mine placer: accepted as is, documented in `stepMine` (26-09-07-18 c);
  - a round in flight counts for the team it was fired with, for both the damage gate and the midair mark (26-10-07-00).
- B. **Bots and flag wording**, revised with the developer:
  - Bots: "the names are the mark" ("bot_light", "bot_medium", "bot_heavy"); 26-07-09-01 closes through `PLAN-decisions-closeout.md`.
  - The flag pair: not a same-tick event. A shocked carrier's flag drops in place and the 1 s overcharge blocks the re-grab, so it reads as two lines about a second apart. The developer's request instead: "a field pickup shall not read grab, but 'picked up'; if the flag did not hit the ground it should read 'caught' the flag, if a flag is thrown, not dropped, let it say 'threw'; record longest (hang time) pass (thrown and caught) for highlight stats."
  - `PLAN-flag-events-1-origin.md` **ready** (after match-rules-2). `FlagEvent::origin` (stand, ground, timer) becomes `detail` on the flag match events. It also fixes agent id 0 (the host's ego) being read as "nobody": the host's drops, throws and returns are now announced and credited.
  - `PLAN-flag-events-2-wording.md` **ready**, `low`, after part 1: grabbed, picked up, threw, returned. It deletes 26-09-20-21, so the orchestrator need not rewrite that issue.
  - Part 3 `PLAN-flag-events-3-catch.md` **ready** (after part 1, best after part 2). A flying flag is caught by an enemy ("caught") or intercepted by its own team ("intercepted", a mid-air return; developer). The launcher has a 250 ms grace (planner). Physics only, kernel hash changes. Parts 1 and 2 now carry the k_air origin and the two words.
  - Part 4, **the longest-pass highlight**: a throw by A caught in the air by a teammate of A or by A itself (developer: "as 1", then "Self pass may also be longest pass"). Hang time runs from the throw tick to the catch tick, and the pass is credited to the thrower (planner).
    - `PLAN-flag-events-4a-longest-pass-stat.md` **ready** (rules and state; after part 1).
    - `PLAN-flag-events-4b-longest-pass-award.md` **ready** (after 4a): the CTF award "Longest pass" and the summary wire. It bumps the replay format version to 4. Five packages, forced by one enum; see its containment note.
  - Series order: part 1 -> part 2 -> part 3; 4a after part 1 (may run beside 2 and 3) -> 4b after 4a.
- C. **Aim and beam visuals**: three **ready** plans, run in this order:
  - `PLAN-beam-screen-edge.md`;
  - `PLAN-laser-hit-dot.md`;
  - `PLAN-grapple-aim-flight.md`. Developer: the dropped sphere is the reach shell, and the orb stays.

  The items:
  - without a drawn wrist the marker beam enters from the lower-left screen edge (26-10-24-06);
  - the wrist laser draws a small dot where it hits a surface, not at 750 m in the sky (26-10-30-04);
  - the grapple aim help draws the hook's predicted flight and drops its sphere (developer: "like 2 and drop the sphere", 26-10-25-11).
- D. **Info page**: `PLAN-info-page-graph-marks-and-suit-toggles.md` **ready**, `low`, independent of every other plan.
  - A graphed weapon whose colour and column repeat an earlier one's gets `o` marks; today that is the shotgun beside the pistol (26-10-31-00). A third repeat fails the build.
  - Light, Medium and Heavy checkboxes show or hide each suit's dashed line and its time-to-kill verticals (developer's request).
- E. **Bend faceting** (`render/structure_mesh`; art critic): each bend's angle step comes from its arc length, so the outer chord stays under the cross-section's own chord (26-10-11-12). Done when `pipe_park` shots show smooth rims at 10–40 m.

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
- minimap draws the glowing outlines of buildings.

(The server-address display bullet was dropped by the developer in the open-decisions review.)
