# PLAN-vgs-grid-keys: the 15 rebindable voice-grid keys and the key-to-letter rule

Status: ready
Pair: low
Backlog source: docs/backlog/add-full-vgs.md ("grid-based, where the default grid keys are Q-T (top row), A-G (middle row) and Z-B (bottom row). These keys shall be rebindable (voice_top_1-5, voice_mid_1-5, voice_bot_1-5)"). Part 2a of 4: PLAN-vgs-lines, this plan, PLAN-vgs-menu, PLAN-vgs-grid-view.
Concept sources: guidance/unbound - gameplay.csv row ",voicecommands (vgs),"especially in order to make public play more enjoyable, use the tribes-typical voice-command system"".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Add the 15 voice-grid bindings, and the pure rule that turns a pressed key into the menu's canonical letter. The menu (PLAN-vgs-menu) then reads keys by grid position, not by letter. Splitting it out keeps the edit to `game_config.hpp`, a header 114 targets depend on, in a small mechanical plan.

## Scope

- In:
  - `GameConfig::bind_voice_top_1..5`, `bind_voice_mid_1..5`, `bind_voice_bot_1..5` with their descriptor rows and lines in `configs/default.input.cfg`.
  - `ShellBindings::voice_grid` resolved from them.
  - The canonical grid letters `k_voice_grid_letters` in a new header-only leaf `//src/unbound/ui:voice_grid`. They sit in `ui` so that both `shell:keys` (here) and `ui:voice_menu` (PLAN-vgs-menu) can read them: `shell -> ui` is allowed, `ui -> shell` is not (`scripts/dependency_rules.txt`).
  - The key constants `k_key_y` and `k_key_n`.
  - `voiceMenuKeyOf(key, grid)`.
- Out:
  - Using `voiceMenuKeyOf` in routing; any menu change. Both are in PLAN-vgs-menu, and until then the new bindings do nothing.
  - `docs/KEYS.md`: the orchestrator adds the rows when PLAN-vgs-menu lands, because they only take effect then.
  - `configs/tester.input.cfg` and `configs/tumi.input.cfg`: they omit the new keys and keep the schema defaults when parsed.

## Current state

- `src/unbound/config/game_config.hpp:394-397`: `struct Binding { std::string primary; std::string secondary; }`. Line 538: `Binding bind_voice_menu{"V", ""};` with a two-line comment above it.
- `src/unbound/config/game_config_fields.cpp:699`: the descriptor row `{"bind_voice_menu", ConfigSection::k_input, BindingField{&GameConfig::bind_voice_menu}}`. The rows `bind_loadout_1..9` (lines 733-741) are the pattern for numbered bindings. The config menu and `GET /schema` list every descriptor row with no further table.
- `configs/default.input.cfg:63`: `bind_voice_menu = V`. Its header says "Key bindings are SDL scancode names". `config/default_input_keys_test.cc` checks the shipped file against the schema for its table fields.
- `src/unbound/app/binding_resolve.cpp`:
  - `resolveScancode` uses `SDL_GetScancodeFromName`, so names are positional scancodes: "Z" is the key left of X on any layout.
  - `resolveShellBindings` fills `ShellBindings` field by field; `loadout[i]` comes from `bind_loadout_<i+1>`.
- `src/unbound/shell/keys.hpp`:
  - `KeyCode` is numerically an SDL scancode. Named constants include `k_key_a`=4, `k_key_c`, `k_key_d`, `k_key_e`, `k_key_q`, `k_key_s`, `k_key_w`=26, `k_key_1`..`k_key_9` = 30..38 and `k_key_0` = 39. There is no Y or N constant.
  - `letterOf` maps 4..29 to 'A'..'Z'.
  - `ResolvedKey {keys[2], mouse_mask}`; `matches(binding, key)` is in `keys.cpp`, and `k_key_unknown` never matches.
  - `ShellBindings` holds the non-gameplay shell keys, `std::array<ResolvedKey, 9> loadout`.
- `src/unbound/app/frame_pump.cpp:18-27` static_asserts each named `k_key_*` against `SDL_SCANCODE_*`.

## Design

- Modules: `config` (2 files plus `configs/default.input.cfg`), `ui` (new `voice_grid.hpp` and its BUILD target), `shell` (`keys.hpp`, `keys.cpp`, BUILD), `app` (`binding_resolve.cpp`, `frame_pump.cpp`).
- New target edge `//src/unbound/shell:keys -> //src/unbound/ui:voice_grid`; it is covered by the module rule `shell -> ui`. `ui:voice_grid` has no deps.
- Grid index i = row·5 + column: top row 0..4, middle 5..9, bottom 10..14. `bind_voice_top_<c>` is index c−1, `bind_voice_mid_<c>` is 5+c−1 and `bind_voice_bot_<c>` is 10+c−1.
- Defaults (draft) are the letters of `k_voice_grid_letters` = "QWERT" "ASDFG" "ZXCVB", one per binding with an empty secondary.
- Config comment above the 15 fields (one comment for the block): "The voice menu's 3x5 key grid (ui/voice_menu.hpp): top row Q-T, middle A-G, bottom Z-B by default; the menu names its entries by these positions, so rebinding moves an entry to another key."
- Key precedence in `voiceMenuKeyOf`: grid bindings first, in index order. Then the fixed digit keys (top-row 0-9). Then the fixed vote keys Y and N. These come from the developer decisions recorded in PLAN-vgs-lines: digits 1-9 are times and 0 is "no time"; Y and N stay fixed vote keys outside the grid. Mouse buttons in a grid binding are ignored, because the menu reads keys only.

### Public API sketch

`src/unbound/config/game_config.hpp` (15 fields after `bind_voice_menu`):

```cpp
    Binding bind_voice_top_1{"Q", ""};
    Binding bind_voice_top_2{"W", ""};
    Binding bind_voice_top_3{"E", ""};
    Binding bind_voice_top_4{"R", ""};
    Binding bind_voice_top_5{"T", ""};
    Binding bind_voice_mid_1{"A", ""};
    Binding bind_voice_mid_2{"S", ""};
    Binding bind_voice_mid_3{"D", ""};
    Binding bind_voice_mid_4{"F", ""};
    Binding bind_voice_mid_5{"G", ""};
    Binding bind_voice_bot_1{"Z", ""};
    Binding bind_voice_bot_2{"X", ""};
    Binding bind_voice_bot_3{"C", ""};
    Binding bind_voice_bot_4{"V", ""};
    Binding bind_voice_bot_5{"B", ""};
```

The descriptor rows `{"bind_voice_top_1", ConfigSection::k_input, BindingField{&GameConfig::bind_voice_top_1}}` and so on go right after the `bind_voice_menu` row, in this order. `configs/default.input.cfg` gets `bind_voice_top_1 = Q` and so on right after `bind_voice_menu = V`.

`src/unbound/ui/voice_grid.hpp` (new; `cc_library(name = "voice_grid", hdrs = ["voice_grid.hpp"], visibility = ["//visibility:public"])` in `src/unbound/ui/BUILD.bazel`), namespace `unbound::ui`:

```cpp
/// \brief Number of voice-grid keys: 3 rows of 5.
inline constexpr std::size_t k_voice_grid_size = 15;
/// \brief Keys per grid row.
inline constexpr std::size_t k_voice_grid_columns = 5;

/// \brief The voice menu's canonical letter of each grid position, index row * 5 + column:
///   top row "QWERT", middle "ASDFG", bottom "ZXCVB" (the default key of each position).
inline constexpr std::array<char, k_voice_grid_size> k_voice_grid_letters{
    'Q', 'W', 'E', 'R', 'T', 'A', 'S', 'D', 'F', 'G', 'Z', 'X', 'C', 'V', 'B'};

/// \brief The grid index of canonical letter `letter`; nullopt for any char not in
///   k_voice_grid_letters (digits, 'Y', 'N', lowercase). Pure.
[[nodiscard]] constexpr std::optional<std::size_t> voiceGridIndex(char letter);
```

`src/unbound/shell/keys.hpp` (includes `voice_grid.hpp`; `:keys` deps `//src/unbound/ui:voice_grid`):

```cpp
/// \brief The vote keys the voice menu reads (SDL_SCANCODE_Y, SDL_SCANCODE_N).
inline constexpr KeyCode k_key_y = 28;
inline constexpr KeyCode k_key_n = 17;

struct ShellBindings {
    // ... existing fields ...
    /// \brief bind_voice_top_1..5, bind_voice_mid_1..5, bind_voice_bot_1..5 at grid index
    ///   row * 5 + column (top_<c> at c - 1, mid_<c> at 4 + c, bot_<c> at 9 + c).
    std::array<ResolvedKey, k_voice_grid_size> voice_grid{};
};

/// \brief The voice menu's canonical key for `key`. Pure.
/// \detail In this order: k_voice_grid_letters[i] for the lowest i with matches(grid[i], key);
///   else '1'..'9' for k_key_1..k_key_9 and '0' for k_key_0 (fixed, not bindable); else 'Y' for
///   k_key_y and 'N' for k_key_n (fixed vote keys); else nullopt (every other key,
///   k_key_unknown included). Mouse buttons are not keys: a grid binding's mouse_mask is
///   ignored. A key bound to a grid position yields that position's letter even when it is
///   also a digit, Y or N.
[[nodiscard]] std::optional<char> voiceMenuKeyOf(
    KeyCode key, std::array<ResolvedKey, k_voice_grid_size> const& grid);
```

`src/unbound/app/binding_resolve.cpp`: `out.voice_grid[i] = resolveShellKey(config.bind_voice_<row>_<c>)` for all 15. `frame_pump.cpp`: add `sh::k_key_y == SDL_SCANCODE_Y && sh::k_key_n == SDL_SCANCODE_N` to the static_asserts.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `src/unbound/config/game_config.hpp` | `//src/unbound/config:config` | 114 |
| `src/unbound/shell/keys.hpp` | `//src/unbound/shell:keys` | 33 |
| `binding_resolve.cpp` (source only) | `//src/unbound/app:binding_resolve` | 9 |
| `src/unbound/ui/voice_grid.hpp` (new) | `//src/unbound/ui:voice_grid` | new leaf |

- The config step is its own commit; it only adds fields.
- Size: 10 files, modules config, ui (one new 20-line leaf), shell, app. Four modules is over the guideline. Every edit is mechanical, and the ui leaf exists only to keep the dependency direction legal. About 20-30 coder turns.

### Derived data

- `configs/default.input.cfg` gains 15 lines (in scope).
- A player's saved `*.input.cfg` without the keys keeps the defaults (the parser starts from the schema).
- No snapshot, wire, map or layout change.

## Acceptance criteria

1. `GameConfig{}` has the 15 bindings with the defaults above, and each has a descriptor row in the `k_input` section.
2. `configs/default.input.cfg` names all 15 with the same values.
3. `resolveShellBindings` fills `voice_grid` in the index order of the `keys.hpp` doc.
4. `voiceMenuKeyOf` follows its `\detail` for every class below.
5. `//src/unbound/ui:voice_grid` exists with no deps; `shell/keys.hpp` takes the grid letters from it and does not restate them.
6. `k_key_y` and `k_key_n` are static_asserted against SDL in `frame_pump.cpp`.
7. `bazel build //...` and `tools/run_tests.sh` pass; so do `unused_deps.py --check` and `dependency-graph.sh --check`.

## Test contract

- `voiceGridIndex`: for every i, `voiceGridIndex(k_voice_grid_letters[i]) == i`; nullopt for '0', '9', 'Y', 'N', 'H', 'q' and '\0'.
- `voiceMenuKeyOf`:
  - With the grid resolved from the defaults:
    - every grid position's letter key yields `k_voice_grid_letters[i]`;
    - k_key_1..9 yield '1'..'9' and k_key_0 yields '0';
    - k_key_y yields 'Y' and k_key_n yields 'N';
    - k_key_unknown, Escape and an unbound letter (H) yield nullopt.
  - With grid[0] rebound to H (primary) and grid[0]'s secondary set to Q: H and Q both yield 'Q'.
  - With grid[1] bound to k_key_1: k_key_1 yields 'W', not '1'.
  - With grid[0] and grid[3] both bound to the same key: the result is grid[0]'s letter.
  - A grid binding with only a mouse mask matches no key.
- `GameConfig` and parse:
  - Defaults equal `k_voice_grid_letters` by position (compare through the relation, not 15 literals).
  - Parsing `configs/default.input.cfg` over a scrambled config restores all 15 (the existing pattern in `default_input_keys_test.cc`).
  - A serialize then parse round trip keeps a rebound grid key.
- `resolveShellBindings`: a config with `bind_voice_mid_3 = K` yields `voice_grid[7]` matching the K scancode.
- Smoke: none beyond the parse test; the bindings have no effect until PLAN-vgs-menu.
- Do not test: the order of the descriptor rows, or comment text.

## Playtest steps

None (no effect in play yet).

## Sequencing

1. `config/game_config.hpp`, `config/game_config_fields.cpp`, `configs/default.input.cfg`: the 15 fields, rows and lines.
2. `ui/voice_grid.hpp` and its BUILD target; then `shell/keys.hpp`, `keys.cpp` and the `:keys` dep: `k_key_y`, `k_key_n`, `ShellBindings::voice_grid`, `voiceMenuKeyOf`.
3. `app/binding_resolve.cpp` and `app/frame_pump.cpp`.

This plan can run in parallel with PLAN-vgs-lines (disjoint files). PLAN-vgs-menu needs both.

## Out of scope / follow-ups

- PLAN-vgs-menu: routing uses `voiceMenuKeyOf`; KEYS.md rows.
- A conflict check between voice-grid keys and other bindings in the config menu. It is not needed: the open menu captures its keys, and the defaults overlap movement on purpose.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (scancodes 28 and 17 are SDL_SCANCODE_Y and SDL_SCANCODE_N, asserted at the SDL boundary).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometry premise; derived data listed.
- [x] No playtest or issue IDs; no "with tests" in coder steps.
- [x] One new target edge (`shell:keys -> ui:voice_grid`), allowed by `shell -> ui`; no cycle (voice_grid has no deps).
- [x] Blast radius filled in; the config header is step 1 on its own; 10 files across 4 modules, and the reason is stated.
- [x] No sim change.
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.
