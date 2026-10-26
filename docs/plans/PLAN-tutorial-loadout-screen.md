# PLAN-tutorial-loadout-screen: "press N" -- the real loadout screen, picks for the next respawn

Status: ready (after PLAN-tutorial-range-bots)
Pair: normal
Backlog source: docs/backlog/PRIO1-tutorial-major-overhaul.md ("Learning nugget once all bots were destroyed once: press N for loadout menu, see dps numbers and comparison"; "possibility to re-do the second phase with any armor (teach N and respawn position; no weapon select yet)")
Concept sources: guidance/unbound - menus.csv (the loadout screen); guidance/unbound - loadout.csv row `general,"players can choose from three armor classes ..."`. Series: plan 9 of 11.
Owner of the plan: planner + developer.

## Goal

Once every target bot has fallen once, the tutor teaches the real loadout screen (N). It shows every weapon's dps and per-hit numbers side by side, and lets the player build and pick loadouts. A picked loadout reaches the tutor and applies from the next respawn (death or K), as in the real game. From then on an M pick also carries the picked loadout's weapons, not just its suit.

## Decided with the developer

- N opens the real loadout screen in the tutorial once every bot was destroyed once.
- N picks apply on the next respawn, as in the real game. Booths still override them, because a booth equip replaces the respawn loadout.
- Before this step, an M pick takes only the suit (redo). From this step on, it takes the whole loadout.

## Scope

- In:
  - phase `k_loadout`, with the unlock `k_loadout_screen`, the gate, `{loadout}` and the completion rule `k_loadout_visited`;
  - the shell gates for N and the keypad loadout keys;
  - a pick counter in the funnel;
  - the pick and the screen visit carried to the director through `TutorialAppState`;
  - `notePick` taking the whole loadout.
- Out:
  - any loadout-screen change (its dps and comparison exist: `app/loadout_panel_model.hpp`);
  - weapon pickups;
  - the tunnel target (finale).

## Current state

After PLAN-tutorial-range-bots:
- Phases end `... k_booths, k_bots, k_done`; `k_phase_count` 34.
- `shell/routing.cpp`: `RouteStage::k_loadout_screen` and `k_keypad_loadout` are closed by `!session.tutorial_active`. Redo opened `k_map` and `k_funnel_keys` via `RouteContext::tutorial_map_screen`.
- `shell/funnel.hpp` `chooseLoadout(state, death, view, index, loadout)` sets `pending_loadout`, which is used by the next published spawn. In the tutorial that publish is reserve-only, so the director's `notePick(x, y, suit)` gets only the suit (redo).
- `app/tutorial_front.hpp`: `TutorialFrameFacts` (key walkthrough, view, key names, time) feeds `TutorialShell::update`, which publishes `TutorialAppState` to the director's buffer.
- The director's respawn uses its respawn suit and its respawn tools. Since the armory plan, the tools are a value: `RespawnTools {weapons, spawn_slot, keep_on_anchor_move}`. M picks store row tools that an anchor move clears; booths store kept tools.
- In a tutorial the map screen acts only on M and the digits 1-9 (redo, as merged): the team and spectate keys and the funnel panel's team, Auto and spectate buttons never act.

## Design

### Course

`Phase::k_loadout` goes after `k_bots`, before `k_done`; `k_phase_count` 35.
- Rule `k_loadout_visited`, new: `TutorialAppState::loadout_screen_visited`.
- Opens `Unlock::k_loadout_screen`, new. Weapons `k_w4` / slot 2, group 8.
- Task: "Look at the loadout screen".
- Message: "All six down. Press {loadout} for the loadout screen: every weapon's damage per second, per hit and more, side by side. Build a loadout and pick it -- you get it on your next respawn ({respawn}). Booths still hand out single weapons."

### Shell

- `ui::TutorialGates::loadout_screen`, true from `k_loadout`. `ui::TutorialKeyNames::loadout`, from `bind_loadout_screen`, placeholder `{loadout}`.
- `RouteContext::tutorial_loadout_screen` is `gates.loadout_screen || completed`. `RouteStage::k_loadout_screen` and `RouteStage::k_keypad_loadout` replace `!session.tutorial_active` with `(!session.tutorial_active || context.tutorial_loadout_screen)`.
- `FunnelState::loadout_picks` (`std::uint32_t`) counts accepted loadout picks: `chooseLoadout` returning true increments it.

### Front end to director

- `TutorialFrameFacts` gains:
  - `loadout_screen_open` (the panel's state this frame);
  - `loadout_picks` and `pending_loadout` (the funnel's).
- `TutorialShell` latches `loadout_screen_visited` on the first frame the screen is closed after having been open. It mirrors `loadout_picks` and `pending_loadout` into `TutorialAppState`.
- Director, in beforeTick, while the loadout gate is open (`unlocksAt(phase)` holds `k_loadout_screen`, or completed): when `app_state.loadout_picks` differs from the last value seen, the respawn suit becomes `pending_loadout.suit`, and the tools become `RespawnTools{pending_loadout.weapons, defaultSpawnSlot(weapons), keep_on_anchor_move = true}`. The change takes effect at the next director respawn, and it survives anchor moves like a booth's tools.
- `notePick(x, y, loadout)` replaces `notePick(x, y, suit)`:
  - before the gate: as redo, the suit only, with the leg's tools;
  - after it: the anchor and the whole loadout (`defaultSpawnSlot` for the slot), kept on anchor moves.
  - `app/session.cpp` passes `respawn.loadout`.

### Dependencies

No new edge (app -> tutorial, shell -> ui). No wire or kernel change. The orchestrator updates KEYS (N and the keypad loadout keys in the tutorial from the loadout step), STATUS and PLAYTEST.

### Public API sketch

`src/unbound/tutorial/app_state.hpp`:

```cpp
// TutorialAppState gains:
/// \brief Set by the shell the first frame the loadout screen closes after having been open;
///   stays true. The k_loadout phase's completion rule.
bool loadout_screen_visited = false;
/// \brief How many loadout picks the shell accepted (shell::FunnelState::loadout_picks); the
///   director applies `pending_loadout` when this changes while the loadout gate is open.
std::uint32_t loadout_picks = 0;
/// \brief The funnel's pending loadout (what the last pick chose).
Loadout pending_loadout = defaultLoadout(suit::SuitType::k_light);
```

`src/unbound/tutorial/director.hpp`:

```cpp
/// \brief (redo's contract, with `loadout` instead of a suit) ... Accepted: the anchor as before;
///   while the k_loadout_screen unlock is not in force, the respawn suit becomes loadout.suit
///   and the tools the leg row's (as before); once it is in force (or completed), the respawn
///   suit becomes loadout.suit and the tools loadout.weapons with slot
///   defaultSpawnSlot(loadout.weapons).
/// \pre Between ticks; validateLoadout(loadout).
void notePick(double x_mm, double y_mm, Loadout const& loadout);
```

The `beforeTick` `\detail` adds the `loadout_picks` rule. The `afterTick` `\detail` adds `k_loadout_visited`.

`src/unbound/shell/funnel_state.hpp`: `FunnelState::loadout_picks` ("accepted loadout picks so far; chooseLoadout returning true adds one").

`src/unbound/ui/tutorial_view.hpp`:
- `TutorialGates::loadout_screen` ("Lets N (bind_loadout_screen) and the keypad loadout keys through: from k_loadout on");
- `TutorialKeyNames::loadout`;
- `{loadout}` in the placeholder list.

`src/unbound/shell/routing.hpp`: `RouteContext::tutorial_loadout_screen`, and the two stage rows in `routeEventStep`'s `\detail`.

`src/unbound/app/tutorial_front.hpp`: `TutorialFrameFacts::loadout_screen_open`, `loadout_picks` and `pending_loadout`.

`src/unbound/tutorial/shell_state.hpp`: the visited latch and the two mirrors in `update`'s contract.

`steps.hpp`: `Phase::k_loadout`, `CompletionRule::k_loadout_visited`, `Unlock::k_loadout_screen`; the derived-function docs.

## Acceptance criteria

1. `k_steps` has 35 rows, with `k_loadout` after `k_bots`. Before it, N and the keypad loadout keys do nothing in the tutorial. From it on, N opens the real loadout screen with its dps comparison.
2. Closing the screen after opening it completes `k_loadout`.
3. Picking a saved loadout (screen row or keypad), then K: the respawn has that loadout's suit and weapons, at the current anchor. The next respawn has them too, until another pick or booth.
4. A booth equip after an N pick wins on the next respawn.
5. An M pick after `k_loadout` respawns with the full pending loadout. Before `k_loadout`, an M pick only carries the suit.
6. `chooseLoadout` counts accepted picks. Refused ones (a suit the team may not use) do not count.
7. `tools/run_tests.sh` and the merge-gate scripts pass.

## Test contract

Do not pin texts or tick counts.

- routing_test, for N, the keypad loadout keys, and the map screen's 1-9 (unchanged): yield nothing in a tutorial with the gate false; yield their commands with it true; unchanged outside a tutorial.
- funnel tests: `loadout_picks` +1 on an accepted `chooseLoadout`, +0 on a refused one.
- shell_state_test:
  - `loadout_screen_visited` latches only on open then close, and stays set;
  - the mirrors follow the facts.
- director_test:
  - at `k_bots`, a changed `loadout_picks` has no effect;
  - at `k_loadout`: a pick of a heavy loadout (`app_state`), then kill and delay: the respawn is heavy with those weapons, slot `defaultSpawnSlot`;
  - a booth after it wins;
  - `notePick` at an unlocked anchor with a medium loadout: after `k_loadout`, the respawn carries the loadout's weapons; before (at `k_map`), the leg's tools;
  - `k_loadout` completes on `loadout_screen_visited`.
- tutorial_front_test: the facts reach `appState()` as documented.
- Smoke: from `k_bots`, kill the six bots, open and close the screen (app state), pick a loadout, die, and get it back at the top floor.

## Playtest steps

P-MOD-16 extension:
1. After the sixth bot the loadout step appears. N opens the loadout screen, which owns the keyboard: the dps numbers show, and changing a weapon shows better or worse arrows. Close it: the step completes.
2. Pick your own loadout (keypad or screen), press K: you respawn on the top floor with it. Step on a booth, press K: the booth's weapon is kept.
3. M, pick pillar A, K: you are at A with your loadout (not the leg's tools).
4. 720p and 1080p: the step's message fits.

## Sequencing

1. ui: gate, key name, `{loadout}`; shell: `RouteContext` and stages, `FunnelState::loadout_picks`; tests.
2. tutorial: app state fields, `TutorialShell` latch and mirrors, `TutorialFrameFacts`, `main.cpp` filling them; tests.
3. steps (`k_loadout`), director (picks, `notePick` with a loadout, rule), `session.cpp` passing `respawn.loadout`; tests.

Not in parallel with other tutorial plans.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] No new constants.
- [x] No new dependency edge.
- [x] Simulation invariants hold (between-tick edits only).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
