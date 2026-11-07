# PLAN-small-3-offered-modes-config: unfinished modes leave the editors' mode list

Status: ready
Pair: low
Backlog source: docs/backlog/list-of-small-changes.md, line 6 under "page->host": "game modes: remove control/roughball/slice wars until they are more properly implemented."
Concept sources: guidance/unbound - gametypes.csv rows ",control,"imho a not too competetive mode, more for fun's sake"", ",roughball (experimental),"I plan on having a kind of rugby mode implemented. If a ""one objective"" mode works remains to be seen"". Slice wars has no sheet row (docs/backlog/REDO-BROKEN--add-gamemode-slice-wars.md). Nothing in the sheet is removed: the modes stay declared and reachable from a hand-edited config.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A player choosing a mode in the browser panel or the in-game config menu sees only modes that play as intended. `control` and `roughball` have presets but no rules of their own (issue 26-08-04-10 (a)); slice wars awaits a redo. Decided with the developer: they are hidden everywhere players pick, while a hand-edited server config can still start them for development. This plan covers the shared predicate and both editors; `PLAN-small-4` applies the same predicate to the chat commands.

## Scope

- In:
  - new leaf header `unbound/game/offered_modes.hpp` with `isOfferedMode`;
  - `EnumField` gains `unlisted` tokens: parsed and written, never offered;
  - the `game_mode` field's choices are derived from `k_all_mode_kinds`: offered modes as `choices`, the rest as `unlisted`;
  - `configSchemaJson` emits `"unlisted"`.
- Out:
  - chat commands (`PLAN-small-4`);
  - shootout, which stays offered (developer's choice);
  - removing presets, enumerators or wire values;
  - the in-game menu's combo code (it already previews a current value that is not in `choices`, `app/config_menu.cpp:172-186`, and keeps it until changed).

## Current state

- `unbound/game/game_mode.hpp` (`//unbound/game:game_mode`, 659 dependents): `ModeKind`, `k_all_mode_kinds`, `modeName`, `modeKindFromName`, `rulesFor`. After `PLAN-small-1` the fourth enumerator is `k_ffa` with token `"ffa"`.
- `src/unbound/config/game_config_fields.hpp:40`: `struct EnumField { std::string GameConfig::* member; std::vector<std::string_view> choices; };`.
- Readers of `EnumField::choices`:
  - the parser, `game_config.cpp:224-231` (accepts a value equal to a choice, else the field keeps its default and the parse warns);
  - the schema, `game_config.cpp:354-359` (`"choices":[...]` then `"default"`);
  - the in-game menu combo, `app/config_menu.cpp:176`;
  - the browser, `makeSelectRow` in `serve/config_page/config_page.html` (after `PLAN-small-2` it shows a current value that is not in `choices` as an extra selected option).
- `setEnumFieldChoices` (`game_config_fields.hpp:122`) replaces `choices` only (loadout fields at startup).
- `game_config_fields.cpp:485-488`: `game_mode`'s choices are a hand-written token list duplicating `modeName`.
- `modeRulesFromConfig` (`game_config.cpp:25`) maps `game_mode` through `modeKindFromName` (unknown gives `k_roam`).
- `//src/unbound/config:config` already depends on `//unbound/game:game_mode` (`config/BUILD.bazel:21`).

## Design

- Modules: game (new leaf target only), config. No new package edge (config to game exists).
- New file `unbound/game/offered_modes.hpp`; target in `unbound/game/BUILD.bazel`:

  ```
  # Which declared modes players may pick (editors, chat); data beside game_mode, no algorithm.
  cc_library(name = "offered_modes", hdrs = ["offered_modes.hpp"], deps = [":game_mode"])
  ```

  Visibility: as `:game_mode`'s.
- `isOfferedMode` is a `switch` over every enumerator (no `default:`, so a new mode forces a decision). False for `k_control`, `k_roughball`, `k_slice_wars`; true for the rest.
- `EnumField` gets a third member `std::vector<std::string_view> unlisted{};`. Aggregate initialisers with two members keep compiling.
- The parser accepts a value equal to an entry of `choices` or of `unlisted`. Serialization writes the member as-is (unchanged).
- `configSchemaJson` emits `,"unlisted":[...]` after `"choices"` only when `unlisted` is non-empty.
- `setEnumFieldChoices` leaves `unlisted` alone.
- `game_mode` descriptor: `choices` = `modeName(k)` for every `k` in `k_all_mode_kinds` with `isOfferedMode(k)`, in that order; `unlisted` = the others, in that order. The hand-written list is deleted. `//src/unbound/config:config` gains the dep `//unbound/game:offered_modes`.
- `FieldDescriptor` docs: extend the `EnumField` comment to say what `unlisted` means for both editors.

### Public API sketch

```cpp
// unbound/game/offered_modes.hpp

/// \brief Whether players may pick `kind` in an editor or a chat command: false for k_control,
///   k_roughball and k_slice_wars (declared, but without finished server logic), true for every
///   other ModeKind. A hidden mode still runs when a server config names it.
/// \todo ISSUE 26-08-04-10 Unimplemented game modes and open CTF/flag features
[[nodiscard]] constexpr bool isOfferedMode(ModeKind kind);
```

```cpp
// src/unbound/config/game_config_fields.hpp

/// \brief A field whose value is one token of a fixed set.
/// \detail `choices` are the tokens both editors offer, in display order. `unlisted` are tokens
///   the parser also accepts and serialization writes back unchanged, which neither editor
///   offers: a file may name one, and an editor then shows it as the current value until the
///   player picks an offered one. A value in neither list fails the parse (warning, the field
///   keeps its default). `configSchemaJson` lists `unlisted` as `"unlisted":[...]` after
///   `"choices"`, and leaves the key out when `unlisted` is empty. `setEnumFieldChoices`
///   replaces `choices` only.
struct EnumField {
    std::string GameConfig::* member;
    std::vector<std::string_view> choices;
    std::vector<std::string_view> unlisted{};
};
```

`game_mode` schema entry after this plan (once `PLAN-small-1` has landed):
`"choices":["roam","duel","shootout","ffa","tdm","ctf"],"unlisted":["control","roughball","slice_wars"]`.

### Blast radius

- `unbound/game/offered_modes.hpp`, new `//unbound/game:offered_modes`: 0 dependents before, config and (after `PLAN-small-4`) server after.
- `src/unbound/config/game_config_fields.hpp`, `//src/unbound/config:config`: 86 dependents. The struct gains a defaulted member; existing aggregate initialisers are unchanged.
- `game_mode.hpp`: not touched.
- Size: 5 files (new header, game BUILD, `game_config_fields.hpp`, `game_config_fields.cpp`, `game_config.cpp`) plus config BUILD; modules game and config; about 30 coder turns.

### Derived data

- `configs/default.server.cfg` (`game_mode = duel`): unchanged. Shipped configs use duel, tdm and roam, all offered.
- `config/default_config_files_test` is unaffected (no key added).
- The schema test's pinned `game_mode` list (`config/game_config_test.cc:2097`) splits into choices and unlisted (tester).
- Snapshot, kernel hash, replays: none.

## Acceptance criteria

- `isOfferedMode` is false for exactly `k_control`, `k_roughball`, `k_slice_wars` over `k_all_mode_kinds` (`unbound/game` test).
- `configSchemaJson()`'s `game_mode` entry:
  - its `choices` are the offered modes' names in enum order;
  - its `unlisted` are the hidden ones in enum order;
  - no other field carries `"unlisted"` (`config/game_config_test.cc`).
- `parseGameConfigDomain(k_server, "game_mode = roughball")` sets `game_mode` to `roughball` without a warning; `modeRulesFromConfig` then gives `rulesFor(ModeKind::k_roughball)`.
- `game_config_fields.cpp` contains no hand-written mode token list (diff).
- On the panel's host tab, the `game_mode` select lists only offered modes; a config holding `control` shows `control` selected and saves it unchanged (P-MOD-58).

## Test contract

- `isOfferedMode`: every enumerator; the hidden three false; the rest true.
- `EnumField` parse via `parseGameConfigDomain`:
  - an offered token is accepted;
  - an unlisted token is accepted (no warning);
  - a token in neither list warns and leaves the schema default;
  - case differs (`"Control"`): rejected.
- Serialize round trip: a server domain with `game_mode = slice_wars` parses and serializes back to the same line.
- `configSchemaJson`:
  - `game_mode` has both lists, partitioning the `modeName`s of `k_all_mode_kinds` (union equals all, no overlap);
  - a field with empty `unlisted` (e.g. `server_clamp`) has no `"unlisted"` key.
- `setEnumFieldChoices` on `game_mode` (only in a test that already resets choices) leaves `unlisted` unchanged; skip if the existing seam cannot reset it.
- Smoke: parse a full server domain with `game_mode = control`, run `modeRulesFromConfig`, and check `kind == ModeKind::k_control`. Then `configSchemaJson` lists `control` under `unlisted`, not `choices`.
- Do not test: the order or count of offered modes beyond "enum order" and the partition.

## Playtest steps

- P-MOD-58 Mode lists. `./play --configure`, play > host:
  - the `game_mode` dropdown shows roam, duel, shootout, ffa, tdm, ctf;
  - with `game_mode = control` written by hand into the active server config and the page reloaded, the dropdown shows `control` selected, and Save keeps it;
  - in game (Esc menu, config, server section), the `game_mode` combo lists the same six and previews `control` while it is set.
  - Wrong: control, roughball or slice_wars offered; a hand-set hidden mode replaced on save.

## Sequencing

1. `unbound/game/offered_modes.hpp` and its BUILD target. Builds alone.
2. `game_config_fields.hpp`: `EnumField::unlisted` with its doc. `game_config.cpp`: parse accepts `unlisted`; schema emits it.
3. `game_config_fields.cpp`: derive `game_mode`'s `choices` and `unlisted`; config BUILD dep on `//unbound/game:offered_modes`.

Requires `PLAN-small-1` (same choice list, `k_ffa`) and `PLAN-small-2` (the browser shows an unlisted current value) on `main`. `PLAN-small-4` follows. Disjoint from `PLAN-small-5`.

## Open questions

None. Decided with the developer: hide control, roughball and slice_wars wherever players pick; keep shootout; keep config parse.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
