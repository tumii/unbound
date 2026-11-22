# PLAN-funnel-fkey-screens: F1 opens the map screen, F2 the loadout screen

Status: ready
Pair: low
Backlog source: none (the developer's draft in the planning session; see PLAN-funnel-digit-keys.md for the verbatim draft)
Concept sources: none
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Depends on: `PLAN-funnel-digit-keys.md` merged into `main`. Until then F1 still picks team 1 on the spawn screen and would act twice.

Draft line: "Remove F1, F2,.. from the key binds for teams; instead bund F1 as secondary for M and F2 as secondary for L."

## Goal

F1 and F2 are free once teams moved to the digits. They become the default secondary keys of `bind_map` (M) and `bind_loadout_screen` (L), so the map and loadout screens sit next to the other F-keys.

## Scope

- In: the schema defaults `bind_map{"M", "F1"}` and `bind_loadout_screen{"L", "F2"}`. The shipped `configs/default.input.cfg` and the developer's profile `configs/tumi.input.cfg` say the same. One stale comment in `game_config.hpp` is fixed.
- Out: any routing change. Every reader of `bind_map`/`bind_loadout_screen` already honours the secondary key:
  - `app/binding_resolve.cpp:16-22` resolves `keys[0]` from primary and `keys[1]` from secondary.
  - The kill-cam map set comes from `bindings.map` (`shell/shell.cpp:131`).
  - Labels show the primary (`hud_weapon_keys.cpp:76-77`, `bindingKeyLabel`), so prompts keep saying "M" and "L".
  - Also out: KEYS.md, which the orchestrator updates.

## Current state

- `src/unbound/config/game_config.hpp:511` `Binding bind_map{"M", ""};`
- `game_config.hpp:515` `Binding bind_loadout_screen{"L", ""};`
- `game_config.hpp:561` comment "Inert while spectating or watching (F8)". This is stale once the digit plan has landed.
- `configs/default.input.cfg:58-59` and `configs/tumi.input.cfg:58-59`: `bind_map = M`, `bind_loadout_screen = L`. The file syntax is "two per action, comma-separated" (`default.input.cfg:2`). `configs/active.cfg` selects the `tumi` profile.
- No default binding uses F1 or F2 today (`grep -nE "F1|F2" configs/*.input.cfg` is empty).
- `src/unbound/config/default_input_keys_test.cc`:
  - `NoDefaultKeyDrivesTwoGameplayActions` lists `bind_map` and `bind_loadout_screen`. F1/F2 are unique, so it stays green.
  - The test of the shipped file against the schema compares field by field, so the cfg and schema edits go in one commit.
- In the tutorial, `bind_map` and `bind_loadout_screen` are gated as bindings (`RouteContext::tutorial_map_screen`, `tutorial_loadout_screen`), so F1/F2 follow the same gates as M/L.

## Design

- `game_config.hpp`: `Binding bind_map{"M", "F1"};`, `Binding bind_loadout_screen{"L", "F2"};`. In the comment at l. 561, "watching (F8)" becomes "watching".
- `configs/default.input.cfg` and `configs/tumi.input.cfg`: `bind_map = M, F1` and `bind_loadout_screen = L, F2`.
- No wire, sim, map or snapshot change.

### Public API sketch

No new declaration. The changed defaults, as `game_config.hpp` will read:

```cpp
    // ... Distinct from bind_respawn, which is the death/respawn path.
    Binding bind_map{"M", "F1"};
    // Opens/closes the in-game loadout screen ...
    Binding bind_loadout_screen{"L", "F2"};
```

### Blast radius

`//src/unbound/config:config`: 96 rdeps. One commit, two default strings and one comment word. Files: `game_config.hpp`, two `.cfg` files, and possibly a test pinning the old empty secondaries (retarget it). 1 module. About 10-20 coder turns.

### Derived data

None in code. The orchestrator updates `docs/KEYS.md` rows `bind_map` and `bind_loadout_screen` (defaults "M, F1" and "L, F2"). It also updates the tutorial sentence "F1-F10, L and M are inert until the map step", which stays true since F1/F2 follow the M/L gates, but should say F1/F2 open those screens once the gates are open.

## Acceptance criteria

- `GameConfig{}.bind_map` is `{"M", "F1"}` and `GameConfig{}.bind_loadout_screen` is `{"L", "F2"}`.
- `configs/default.input.cfg` and `configs/tumi.input.cfg` read `bind_map = M, F1` and `bind_loadout_screen = L, F2`.
- `default_input_keys_test` passes, including "no default key drives two gameplay actions".
- `grep -n "(F8)" src/unbound/config/game_config.hpp` is empty.
- `tools/run_tests.sh` and the merge-gate scripts pass.

## Test contract

- Schema defaults: `bind_map.secondary == "F1"` and `bind_loadout_screen.secondary == "F2"` (the documented contract), and the primaries are unchanged.
- Parsing `configs/default.input.cfg` yields the schema's `bind_map` and `bind_loadout_screen`.
- Router with resolved default bindings: an F1 key down does what an M key down does (`MapKey` in play, and the spawn-screen exit on the spawn screen). An F2 key down does what L does (`ToggleLoadoutScreen`).
- Not tested: label text (primary only, unchanged).

## Playtest steps

P-FUNNEL-23 F-key screens (`./play`, local tdm):
1. In play, F1 opens the map/spawn screen. F1 again (or M) closes it as M does.
2. F2 opens the loadout screen, and F2 closes it.
3. In the kill-cam, F1 skips to the spawn screen like M.
4. Tutorial: F1/F2 do nothing before the map and loadout steps, and act like M/L after them.

Wrong: F1 also picking a team, or F2 doing nothing.

## Sequencing

1. One commit: `game_config.hpp` defaults and comment, both `.cfg` files, and any existing test pinning the old empty secondaries (retarget it to the new value). Run `tools/run_tests.sh`.

## Open questions

None.

## Ready checklist (planner)

- [x] No new functions. The changed defaults are shown.
- [x] Numbers: none beyond the developer's key choice.
- [x] Current-state claims cited (game_config.hpp, binding_resolve.cpp, shell.cpp, cfg files, default_input_keys_test.cc).
- [x] No probe needed. Derived data is docs only.
- [x] P-FUNNEL-23 is free (P-FUNNEL-22 is taken by PLAN-funnel-digit-keys). No issue IDs.
- [x] No dependency edge change.
- [x] Blast radius: one 96-rdep header, in a single small commit.
- [x] Simulation invariants untouched.
- [x] Criteria cover the scope.
- [x] Open questions empty.
