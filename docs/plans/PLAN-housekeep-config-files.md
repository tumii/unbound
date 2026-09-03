# PLAN-housekeep-config-files: complete default configs, wheel bindings, slot keys by loadout position

Status: in-progress (coder live since 2026-09-03 from main `02b1f6b`, alongside PLAN-jetpack-blast Phase A)
Backlog source: docs/backlog/housekeep-config-files.md
Concept sources: `csvs/unbound - loadout.csv` row "general — ... Slots in comon: melee, sidearm and small weapon slots; arm-slot and pack-slot are also available to all."; `csvs/unbound - movement.csv` rows "up, aka. jump", "down, aka. ski", "jet"; `docs/TARGET.md` "Config as data. All user settings (bindings, resolution, identity, ...) are plain key = value data, editable by hand or through the browser UI, which round-trips the same text"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The shipped `configs/default.*.cfg` files have fallen behind the schema (18 of 40 `input` keys are missing, and the file still binds the *elemental* `bind_jump`/`bind_ski` where the shipped feel is the *composite* `bind_up_jump`/`bind_ski_down`), the mouse wheel cannot be bound at all (not a name, not capturable in the in-game menu), and the weapon keys `1..5` map to raw inventory indices so `1` equips the melee blade that already has its own key. This plan makes every default file complete and pinned by a test, adds "Mouse Wheel Up/Down" as bindable names (default: weapon prev/next) that the in-game menu and browser panel can capture, and renames the slot keys to what the player sees: `bind_weapon_slot_1..4` pick the N-th *occupied* non-melee slot of the current loadout, `bind_weapon_slot_melee` / `bind_weapon_slot_arm` are named entries.

## Scope

- In:
  - `configs/default.<domain>.cfg` for all six domains lists every descriptor key of that domain, in `fieldDescriptors()` order, unbound bindings included as `bind_x =` (empty value). A gtest pins this for every domain.
  - The stale lines `bind_jump = Up, Left Ctrl` / `bind_ski = Down, Space` in `default.input.cfg` become `bind_up_jump = Up, Left Ctrl` / `bind_ski_down = Down, Space`; `bind_jump`, `bind_ski` become empty.
  - Bindable names `Mouse Wheel Up` / `Mouse Wheel Down` for every `InputAction`; a wheel notch is a one-frame action level; a notch whose direction is bound to any action is consumed (not passed to `Renderer::onMouseWheel`), an unbound direction still dollies/zooms as today.
  - The in-game menu's keybind capture accepts a wheel event; the browser panel's capture widget accepts a `wheel` DOM event; both produce the same two names.
  - Slot-key rename: `bind_weapon_1..5` → `bind_weapon_slot_1..4`, `bind_weapon_slot_melee`, `bind_weapon_slot_arm`; `InputAction::k_weapon_1..5` → `k_weapon_slot_1..4`, `k_weapon_slot_melee`, `k_weapon_slot_arm`; mapper semantics per Design; defaults per Design; `docs/KEYS.md` rows updated by the orchestrator from this plan.
  - `bind_weapon_next` default `Mouse Wheel Down`, `bind_weapon_prev` default `Mouse Wheel Up`.
- Out (non-goals and follow-ups):
  - Folding the hard-coded keys (Tab, F1–F8, Enter, 1–9 on the map screen) into bindings — ISSUES "Not every key is configurable" stays open.
  - A per-loadout ordering of numbered slots (the `loadouts` domain deciding that slot key 2 is the medium weapon): follow-up; today the order is inventory order (sidearm, small, medium, large) skipping empties.
  - Any behaviour for `bind_weapon_slot_arm` beyond being a bindable, stored, resolvable entry: the arm has no equip state yet (it is direct-use via `bind_throw`); the mapper treats it as a no-op. Follow-up: "arm as an equippable slot".
  - Back-compat readers for `bind_weapon_1..5` in personal configs (GUIDELINES: no back-compat in dev; the parser's existing unknown-key warning names the stale key).
  - Regenerating personal/gitignored `configs/<name>.*.cfg`.
  - Two notches in one frame counting as two presses (documented: one press per frame per direction).

## Current state

- `config/game_config.hpp` `GameConfig::Binding{primary, secondary}`; `bind_weapon_1{"1","Delete"}` … `bind_weapon_5{"5","Home"}`, `bind_weapon_next{}`, `bind_weapon_prev{}`, `bind_weapon_last{"Q"}`; comment says "Mouse ..." names are for movement actions only. `config/game_config_fields.hpp/.cpp` `fieldDescriptors()` — one `FieldDescriptor{key, section, spec}` per field, `BindingField{&GameConfig::bind_x}` rows at lines ~134–176. `serializeDomain`/`parseDomain` (game_config.hpp), `ensureConfigDir` seeds `default.<domain>.cfg` from schema defaults only when the dir does not exist.
- `configs/default.input.cfg` has 16 keys of 40; `default.graphics.cfg` lacks `screenshot_dir`; hud/loadouts/player/server are complete (checked 2026-09-03 by grepping descriptor keys against the files).
- `input/keymap.hpp` `enum class InputAction { …, k_fire, k_throw, k_melee_attack, k_weapon_1..k_weapon_5, k_weapon_next, k_weapon_prev, k_weapon_last, k_count }`, `ActionLevels = std::array<bool, k_count>`, `KeyMapper` (keymap.cpp ~106–132: a slot key's rising edge sets `desired_slot = slot` iff `ego.weapons[slot] != k_none`; next/prev via `nextOccupiedSlot`, last via `m_last_slot`).
- `input/input_sampler.hpp` `InputBindings::Action{SDL_Scancode keys[2]; SDL_MouseButtonFlags mouse_mask}`, `sampleActions(bindings)` polls `SDL_GetKeyboardState`/`SDL_GetMouseState` — levels only, no events, so a wheel notch cannot be represented today.
- `app/binding_resolve.hpp` `resolveScancode`, `resolveBinding`, `mouseMaskForName` ("Mouse Left/Middle/Right/X1/X2"), `resolveAction`, `matchesBinding`.
- `app/main.cpp`: event loop; ~1181 feeds `SDL_EVENT_KEY_DOWN`/`SDL_EVENT_MOUSE_BUTTON_DOWN` to the menu capture while `config_menu.capturing`; ~1387 routes `SDL_EVENT_MOUSE_WHEEL` (respecting `SDL_MOUSEWHEEL_FLIPPED`) to `renderer->onMouseWheel(wheel_y, view_mode)` when neither the menu nor the loadout screen is open; ~1517 `sampleActions(bindings)` per frame when `input_live`.
- `app/config_menu.hpp/.cpp` (~380–400): the capture feeder handles key-down (Escape cancels, Backspace clears, else `SDL_GetScancodeName`) and mouse-button-down (`mouseButtonName`); returns false for any other event type.
- `serve/config_server.cpp` ~35, ~238–255: JS capture via `window.addEventListener('keydown', onKey, true)` mapping `KeyboardEvent.code` → SDL scancode name.
- `physics/loadout.hpp`: `InventorySlot{k_melee=0, k_sidearm, k_small, k_medium, k_large}`, `k_inventory_slot_count = 5`, `Loadout`, `validateLoadout`, `defaultLoadout`. `physics/state.hpp` `PlayerState::weapons[5]`, `current_slot`; `PlayerInputState::desired_slot`.
- `docs/KEYS.md` "Weapon 1-5 | bind_weapon_1 … bind_weapon_5 | 1/Delete, 2/End, 3/PageDown, 4/Insert, 5/Home". ISSUES "Dash double-tap window is hardcoded" is stale (`dash_double_tap_ms` is a field) — orchestrator closes it when this lands.

## Design

Modules touched: `config` (fields + defaults + new test with a data dep on `//configs`), `input` (`InputAction` rename, `Action::wheel_mask`, `WheelNotches`, `applyWheelNotches`, `wheelDirectionBound`, mapper), `physics/loadout.hpp` (`nthWeaponSlot`, pure, `:types`), `app` (`binding_resolve`, `config_menu` capture, `main.cpp` wheel routing), `serve` (JS capture), `configs/default.*.cfg`. No new package edge: `input:keymap` already depends on `physics:types`; `render:hud` (the HUD plan's `weapons keys=1` element) may call `nthWeaponSlot` through its existing `physics` edge. No sim or wire change (`desired_slot` semantics unchanged).

### Wheel as a binding

- Names (exact, case-sensitive, like the mouse-button names): `Mouse Wheel Up`, `Mouse Wheel Down`. Accepted for every action, keyboard-only restrictions are gone for the wheel (a slot key on the wheel is the point of this plan).
- `InputBindings::Action` gains `std::uint8_t wheel_mask` with bits `k_wheel_up_bit = 1`, `k_wheel_down_bit = 2`.
- `struct WheelNotches { bool up = false; bool down = false; }` accumulated by `main.cpp` from the frame's `SDL_EVENT_MOUSE_WHEEL` events (`wheel_y > 0` after the FLIPPED correction → `up`, `< 0` → `down`, `0` → nothing), cleared after `sampleActions` consumed them.
- `sampleActions(bindings, notches)` = polled levels OR-ed with `applyWheelNotches`. The level is true for exactly the frame the notch arrived; `KeyMapper`'s rising-edge logic turns it into one select event. Holding a key bound to the same action across a notch is a no-op (already true).
- Consumption: `main.cpp` calls `renderer->onMouseWheel` only if `!wheelDirectionBound(bindings, direction)` for that notch's direction. Gate unchanged otherwise (`!config_menu.open && !loadout_screen.open`).
- Menu capture: the feeder accepts `SDL_EVENT_MOUSE_WHEEL`; `main.cpp` ~1181's gate adds that event type. Browser: `onWheel` listener alongside `onKey` while a slot captures, `deltaY < 0` → `Mouse Wheel Up`, `> 0` → `Mouse Wheel Down`, `preventDefault()`.

### Slot keys

- `GameConfig`: `bind_weapon_slot_1{"1","Delete"}`, `bind_weapon_slot_2{"2","End"}`, `bind_weapon_slot_3{"3","PageDown"}`, `bind_weapon_slot_4{"4","Insert"}`, `bind_weapon_slot_melee{"",""}`, `bind_weapon_slot_arm{"",""}`, `bind_weapon_next{"Mouse Wheel Down",""}`, `bind_weapon_prev{"Mouse Wheel Up",""}`. Descriptor keys equal the member names; they replace the five `bind_weapon_N` rows at the same table position. (Secondary Delete/End/PageDown/Insert are today's values, kept; Home is dropped with `bind_weapon_5`.)
- `InputAction`: `k_weapon_slot_1, k_weapon_slot_2, k_weapon_slot_3, k_weapon_slot_4, k_weapon_slot_melee, k_weapon_slot_arm` replace `k_weapon_1..5` at the same enum position (`k_count` grows by one).
- Mapper: on the rising edge of `k_weapon_slot_n` (n = 1..4), `desired_slot = *nthWeaponSlot(ego.weapons, n)` if it has a value, else unchanged; `k_weapon_slot_melee` rising edge → `desired_slot = 0` (the melee slot is never empty per `validateLoadout`); `k_weapon_slot_arm` → no change to any output (reserved). Everything else (next/prev/last, `weapon_event` gating) unchanged.
- The number of a slot is its position among the OCCUPIED non-melee slots in `InventorySlot` order, so a light suit with `{melee, pistol, disc_s, none, none}` has keys 1 = pistol, 2 = disc; a medium with an empty small slot `{melee, pistol, none, disc_m, none}` has 1 = pistol, 2 = disc_m. This is what the developer asked for ("we do not want to restrict the sidearm/small/medium/large slot to a certain number").

### Default files

- Every `configs/default.<domain>.cfg` is rewritten to contain, for each descriptor of that domain in table order, exactly one `key = value` line; the value is what `serializeDomain(GameConfig{}, domain)` writes EXCEPT the deliberate seeds already in the files today (`mouse_cm_per_360 = 22`, `bind_screenshot = PrintScreen, P`, and every non-input file's existing values). Header comments stay. Unbound bindings serialize as `bind_x =` and parse back to `Binding{"",""}` with no warning (add that to the round-trip test if it is not already covered).
- `default.input.cfg` in particular: all 40 (now 41) input keys; `bind_up_jump = Up, Left Ctrl`, `bind_ski_down = Down, Space`, `bind_jump =`, `bind_ski =`, `bind_up =`, `bind_down =`, `bind_attach =`, `bind_up_jump_jet =`, `bind_fire = Mouse Left`, `bind_throw = F`, `bind_melee = E`, slot keys and wheel defaults as above, `bind_weapon_last = Q`, `jet_down_enabled = 1`, `attach_with_ski = 1`, `attach_with_direction = 0`, `attach_mode = hold`, `dash_double_tap_ms = 300`, `bind_loadout_screen = N` (bool spelling: whatever `serializeDomain` emits for `BoolField` today — match it, do not invent).
- Test `config/default_config_files_test.cc` (`data = ["//configs:default_cfgs"]`, a new `filegroup` of the six `default.*.cfg`): for each domain, parse the file, assert zero warnings, assert the set of keys present == the set of descriptor keys for that domain, each exactly once, and that `parseDomain(serializeDomain(parseDomain(file)))` is a fixed point.

### Public API sketch

```cpp
// physics/loadout.hpp (physics:types)
/// \brief The inventory index of the n-th OCCUPIED non-melee slot (1-based) of `weapons`, in
///   `InventorySlot` order (sidearm, small, medium, large), skipping `k_none`.
/// \pre None; every input is answered.
/// \detail Returns nullopt when `n == 0`, `n > 4`, or fewer than `n` non-melee slots are occupied.
///   The melee slot (index 0) is never counted and never returned. Pure, constexpr.
[[nodiscard]] constexpr std::optional<std::uint8_t> nthWeaponSlot(
    std::array<WeaponType, k_inventory_slot_count> const& weapons, std::uint8_t n);

// input/input_sampler.hpp (input:input, SDL)
inline constexpr std::uint8_t k_wheel_up_bit = 1;
inline constexpr std::uint8_t k_wheel_down_bit = 2;
struct InputBindings {
    struct Action {
        SDL_Scancode keys[2]{SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_UNKNOWN};
        SDL_MouseButtonFlags mouse_mask = 0;
        /// OR of k_wheel_*_bit: which wheel directions fire this action for one frame.
        std::uint8_t wheel_mask = 0;
    };
    std::array<Action, static_cast<std::size_t>(InputAction::k_count)> actions{};
};
/// \brief The wheel notches seen since the last sample, one flag per direction.
struct WheelNotches { bool up = false; bool down = false; };
/// \brief ORs `notches` into `levels` for every action whose `wheel_mask` contains a notched
///   direction. Pure; no SDL state read.
/// \detail An action with wheel_mask 0 is untouched; a notch with no bound action changes nothing.
void applyWheelNotches(InputBindings const& bindings, WheelNotches notches, ActionLevels* levels);
/// \brief Whether any action binds wheel direction `bit` (k_wheel_up_bit or k_wheel_down_bit).
/// \pre `bit` is exactly one of the two bits.
[[nodiscard]] bool wheelDirectionBound(InputBindings const& bindings, std::uint8_t bit);
/// \brief Reads the current SDL keyboard/mouse state into action levels, then applies `notches`.
/// \pre Must be called from the thread pumping SDL events.
[[nodiscard]] ActionLevels sampleActions(InputBindings const& bindings, WheelNotches notches);

// app/binding_resolve.hpp
/// \brief "Mouse Wheel Up" -> k_wheel_up_bit, "Mouse Wheel Down" -> k_wheel_down_bit, anything
///   else (including empty and the mouse-button names) -> 0. Exact, case-sensitive match.
[[nodiscard]] std::uint8_t wheelMaskForName(std::string const& name);
/// \brief A two-slot binding -> an Action: each name becomes a mouse-button mask bit, a wheel
///   mask bit, or a scancode (an unknown scancode name warns and leaves that key slot unbound).
void resolveAction(unbound::GameConfig::Binding const& binding, unbound::InputBindings::Action* out);

// app/config_menu.hpp -- the existing capture feeder, doc extended:
/// \brief Feeds one SDL event to an in-progress keybind capture. Key-down: Escape cancels,
///   Backspace clears the slot, any other key assigns its scancode name. Mouse-button-down assigns
///   the button name. Mouse-wheel: y > 0 (after SDL_MOUSEWHEEL_FLIPPED correction) assigns
///   "Mouse Wheel Up", y < 0 "Mouse Wheel Down", y == 0 is ignored (returns false, capture stays).
///   Returns true iff a binding was assigned or cleared; false when nothing is capturing or the
///   event is of another type.
```

## Acceptance criteria

- `fieldDescriptors()` has rows `bind_weapon_slot_1..4`, `bind_weapon_slot_melee`, `bind_weapon_slot_arm` and no `bind_weapon_1..5`; parsing a line `bind_weapon_1 = 1` yields the unknown-key warning.
- `GameConfig{}` defaults: slot_1..4 = 1/Delete, 2/End, 3/PageDown, 4/Insert; melee and arm unbound; next = Mouse Wheel Down; prev = Mouse Wheel Up.
- Every `configs/default.<domain>.cfg` contains every descriptor key of its domain exactly once and parses with zero warnings; `default_config_files_test` pins it.
- `default.input.cfg` binds `bind_up_jump`/`bind_ski_down` to Up, Left Ctrl / Down, Space and leaves `bind_jump`/`bind_ski` empty.
- A wheel notch on a bound direction fires the action for one frame and does not reach `Renderer::onMouseWheel`; an unbound direction still dollies/zooms.
- In-game menu: clicking a binding slot and rolling the wheel assigns "Mouse Wheel Up/Down"; browser panel: same via the capture widget.
- `KeyMapper`: slot_n equips the n-th occupied non-melee slot, does nothing when there is no n-th; melee equips slot 0; arm changes nothing.
- `nthWeaponSlot` present in `physics/loadout.hpp`, constexpr, tested.
- `docs/KEYS.md` rows: "Weapon slot 1-4 (n-th occupied non-melee slot of the loadout) | bind_weapon_slot_1..4 | 1/Delete, 2/End, 3/PageDown, 4/Insert", "Equip melee | bind_weapon_slot_melee | unbound", "Equip arm (reserved, no-op) | bind_weapon_slot_arm | unbound", "Weapon next/prev | bind_weapon_next / bind_weapon_prev | Mouse Wheel Down / Mouse Wheel Up" (orchestrator edits).
- `bazel test //...` green; `scripts/dependency-graph.sh --check` unchanged.

## Test contract

- `nthWeaponSlot(weapons, n)`: classes — full inventory (heavy default: n=1..4 → 1,2,3,4), gaps (`{melee,pistol,none,disc_m,none}`: n=1 → 1, n=2 → 3, n=3 → nullopt), only melee (`n=1` → nullopt), n = 0 → nullopt, n = 5 → nullopt, n = 255 → nullopt. Melee slot occupied never counts (`{melee,none,none,none,none}`, n=1 → nullopt).
- `wheelMaskForName`: the two exact names → their bits; `"mouse wheel up"`, `"Mouse Wheel"`, `""`, `"Mouse Left"` → 0.
- `resolveAction`: `{"Mouse Wheel Up",""}` → wheel_mask = up bit, keys both UNKNOWN, mouse_mask 0; `{"Q","Mouse Wheel Down"}` → keys[0] = Q, wheel_mask = down bit; `{"Mouse Left","Mouse Wheel Up"}` → mouse_mask LMASK and wheel up bit.
- `applyWheelNotches`: with next bound to down and prev to up — `{up}` sets only prev, `{down}` only next, `{up,down}` both, `{}` none; an action already true stays true; no bindings → levels unchanged.
- `wheelDirectionBound`: true/false per direction for the default bindings; false for both with all wheel_masks 0.
- `KeyMapper` (existing test file): rising edge of `k_weapon_slot_2` on a light default loadout → `desired_slot == 2`; on `{melee,pistol,none,disc_m,none}` → `desired_slot == 3`; `k_weapon_slot_3` on a light loadout → `desired_slot == ego.current_slot` and no weapon event; holding the level two frames → one change; `k_weapon_slot_melee` → 0; `k_weapon_slot_arm` → output identical to no input.
- Menu capture feeder: wheel event y = +1 → target "Mouse Wheel Up", capture ends, returns true; y = −1 (or +1 with FLIPPED) → "Mouse Wheel Down"; y = 0 → false and still capturing; wheel event when nothing captures → false.
- `default_config_files_test`: per domain — key set equality, uniqueness, zero warnings, serialize/parse fixed point; and `parseDomain(serializeDomain(GameConfig{}, k_input))` round-trips empty bindings without a warning.
- Descriptor table: presence/absence of the renamed keys; `bind_weapon_1 = 1` warns.
- Smoke: resolve `GameConfig{}` bindings → `InputBindings`; `applyWheelNotches({down})` → mapper → `desired_slot` advances by one occupied slot on a default heavy loadout.
- Must not test: the exact secondary key choices, the order of keys in the files beyond "table order", `Renderer::onMouseWheel` internals, the browser JS.

## Playtest steps

1. Delete nothing; start `./play` with the shipped `default.input.cfg`. In play with a medium suit: wheel down cycles pistol → chaingun → disc_m and wraps; wheel up cycles back. The third-person camera distance does NOT change on the wheel. Correct: exactly one weapon change per notch. Wrong: two changes per notch, or the camera dollies.
2. Escape → input tab → click `bind_weapon_next` primary → roll the wheel down: the slot reads "Mouse Wheel Down". Backspace on the slot clears it; back in play, wheel down now dollies the camera (2D: zooms) and no longer changes weapons.
3. `./play --configure` → input tab → click a binding slot → roll the wheel: the field shows "Mouse Wheel Up"/"Down"; save; the game reads it after restart.
4. Keys 1/2 on a light suit equip pistol/disc; 3 and 4 do nothing; on a heavy, 1–4 equip pistol/chaingun/disc_m/mortar. E still swings without changing the equipped slot.
5. Rename your personal `<name>.input.cfg` away, start once: the seeded `default.input.cfg` has 41 lines of keys and no warnings in the log.

## Sequencing

1. `physics/loadout.hpp`: `nthWeaponSlot` + tests (`loadout_test`). Buildable alone.
2. `input/keymap.hpp/.cpp`: enum rename, mapper semantics, tests updated. `input/input_sampler.hpp/.cpp`: `wheel_mask`, `WheelNotches`, `applyWheelNotches`, `wheelDirectionBound`, new `sampleActions` signature + `input_sampler_test.cc` (pure parts only).
3. `config`: field rename + defaults + descriptor rows; `game_config_test` updated (rename, wheel defaults, empty-binding round trip).
4. `app/binding_resolve`: `wheelMaskForName`, `resolveAction` extension + tests. `app/config_menu`: wheel capture + `config_menu_test`. `app/main.cpp`: notch accumulation, consumption gate, capture gate. Tree must build after each file.
5. `serve/config_server.cpp`: `onWheel` in the capture widget.
6. `configs/default.*.cfg` rewrite + `//configs:default_cfgs` filegroup + `config/default_config_files_test.cc`.
7. Hand-over notes for the orchestrator: KEYS.md rows, close ISSUES "Dash double-tap window is hardcoded", follow-ups (per-loadout slot order; arm as equippable slot).

Parallel with: PLAN-jetpack-blast (disjoint files). Not parallel with PLAN-hud-layout's `weapons keys=1` element if that coder touches `keymap.hpp` (coordinate: the HUD reads `nthWeaponSlot`, never `InputAction`).

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (defaults are today's values or the developer's decisions above).
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
