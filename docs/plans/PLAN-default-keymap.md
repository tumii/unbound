# PLAN-default-keymap: new default movement keys, mouse buttons and a 9x2 keymap HUD

Status: in-progress
Pair: normal (recommended: config defaults plus a HUD element redesign across render and shell, with a `drawKeycaps` signature change and two HUD layouts; small, but more than a literal follow-along)
Backlog source: docs/backlog/playtest-findings-10-28.md, bullet "side note: default keys should not combine down and ski -> shift up, ctrl down, space ski+attach, hold ski as default attach mode; mouse 3 for laser? (can we bind capslock without ill side effect?) mouse 4 for melee?" (the loadout key move N -> L is PLAN-playtest-ui-quick, landed). The keymap HUD layout was decided with the developer in the planning session.
Concept sources: guidance/unbound - movement.csv rows "key-binds": "up, aka. jump","if jetting: jet upwards, if not: jump" and "down, aka. ski","if jetting: jet downwards, if not: ski". The developer decided that these rows describe the available actions, not the shipped defaults: the composites `bind_up_jump` and `bind_ski_down` stay bindable, and no deviation file is written. No `guidance/deviation-*.md` touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The shipped keys stop combining jet down with ski. Today Space skis and thrusts down at the same time while jetting, so a skier who jets cannot ski without diving. After this plan:

- Left Shift jumps on the ground and jets up in the air.
- Left Ctrl jets down.
- Space skis, and holding it attaches to a wall (`attach_mode = hold`).
- The mouse carries the marker laser (middle button), hold-zoom (thumb X1, second binding) and melee (thumb X2, second binding after E).

The HUD `keymap` element becomes a 9x2 grid. It shows every movement action on its own cap (UP, JUMP, DOWN, SKI, JET), the WASD cluster, and FIRE, RELOAD and MARK. The ATT cap, which reads as "attack", is gone. One rule holds on every cap: it lights by effect, and it is captioned by the most specialized bound key. So the HUD and the tutorial name the keys the player really presses. The weapon panel covers weapon slots, melee and the arm item.

## Scope

- In:
  - New code defaults in `GameConfig` and the same values in `configs/default.input.cfg` (the table in Design).
  - The `keymap` element's two sets (`k_free` 3D, `k_slice` 2D) as the 9x2 grid in Design. Both share one grid; `k_slice` omits FWD and BACK.
  - `HudKeyLevels`/`HudKeyLabels`: `attach` removed; `up`, `down`, `reload` and `mark` added (plus a `fire` level); `shell/hud_state` and `shell/hud_weapon_keys` fill them by the light/caption rule.
  - `tutorialKeyNames`' `up`, `down` and `jet` take the HUD captions (`jump`, `ski`, `jet`).
  - `render/keycaps`: the visual split comes from the grid's empty columns. `Keycap::group` and `drawKeycaps`' `group_gap_px` go; `render/hud.cpp` `drawKeymapElement` sizes caps without group gaps.
  - HUD layouts: the shipped `configs/default.hud.cfg` `hud_element_15` and the schema seed in `render/hud_layout.cpp` `defaultHudLines()` get the 9x2 size (Design).
  - Closing ISSUE 26-09-15-05 (the ATT cap no longer exists): delete `docs/issues/low-26-09-15-05-att-keycap-empty.md` and its two links, the `# ISSUE 26-09-15-05` line in `configs/default.input.cfg` and the `\todo ISSUE 26-09-15-05` line in `render/keycaps.hpp`.
  - The first-start wizard's key-step text in `serve/config_page/config_page.html`.
  - Comments in `game_config.hpp`, `render/keycaps.hpp`, `render/view_state.hpp`, `render/hud_layout.hpp/.cpp`, `shell/hud_state.hpp` and `shell/hud_weapon_keys.hpp` that describe the old defaults or the old caps.
  - Existing tests that pin the old layout or old literals: `config/game_config_test.cc` `EmptyTextYieldsDefaults`, `render/keycaps_test.cc`, `shell/hud_state_test.cc`, `shell/hud_weapon_keys_test.cc`, and any `render/hud_layout_test.cc` case that pins the seed keymap's rect.
- Out (non-goals; do not add):
  - Migration of existing player sets, input or HUD. No runtime migration and no re-offer of the wizard. `configs/tester*.{input,hud}.cfg`, `configs/le-testeur.*` and every set in a player's config dir keep their keys and their 230x90 keymap rect. That rect still draws all caps, just small.
  - Any change to `applyKeyScheme`'s code or Doxygen. "Advanced" is the defaults and follows them automatically. "Simplified" keeps its listed overrides; it unbinds `bind_up_jump`, `bind_down` and `bind_ski_down`, so its DOWN cap is empty (nothing thrusts down there) and UP, JUMP and JET all read Mouse Right.
  - Any change to `input/keymap.*` or to `KeymapSettings`' member defaults (`attach_mode = k_side` stays). The app always fills the struct from `GameConfig`, and keymap tests construct it on purpose.
  - Caps for attach, zoom, trajectory preview, throw, melee or weapon slots. The weapon panel shows slots, melee and the arm item; the attach rides on ski by default.
  - Dimming or hatching an empty cap.
  - Retuning cap fonts or the keycap short-form table.
  - Binding Caps Lock to anything. It is an OS lock key: the OS toggles its state and LED, and on some platforms only toggle events arrive.
  - The join prompt's `k_*_key_hint` strings. They name hard-coded keys (F1-F5, F8, 1-9, Enter), and the one binding among them (`L`) is already pinned to the schema by `app/loadout_screen_default_key_test.cc`.
  - Tutorial step texts or the `TutorialKeyNames` field list. Under the new defaults `{up}` resolves to Left Shift and `{down}`, which every step uses for ski, to Space. Leg A's text stays true in hold mode.

## Current state

- Defaults: `src/unbound/config/game_config.hpp` `GameConfig::Binding` members (lines ~376-475) and `configs/default.input.cfg`. STATUS: "Shipped `default.*.cfg` may differ from code defaults"; this plan makes them agree for every field it touches. `config/default_config_files_test` pins that the default file lists every key; `game_config_test.cc:59-61` pins `bind_jump` empty and `bind_up_jump == {"Up", "Left Ctrl"}`.
- Today's relevant values:

  | Field | Code / shipped default |
  |---|---|
  | `bind_up`, `bind_down`, `bind_jump`, `bind_ski`, `bind_attach` | unbound |
  | `bind_ski_down` | `Down, Space` |
  | `bind_up_jump` | `Up, Left Ctrl` |
  | `bind_marker_laser` | `Left Shift` |
  | `bind_fov_hold_in` | `Mouse Middle` |
  | `bind_melee` | `E` |
  | `attach_mode` | `side` |
  | `attach_with_ski` | `true` |
  | `jet_down_enabled` | `true` |

- Every `InputAction` binding accepts mouse buttons. `app/binding_resolve.cpp` `mouseMaskForName` accepts "Mouse X1"/"Mouse X2" for any action resolved in `app/main.cpp` `apply_bindings`. `config/game_config.cpp` `parseBinding`/`bindingToText` round-trip an empty primary with a set secondary as `", Mouse X1"`.
- `keymap` element:
  - `render/keycaps.hpp/.cpp`: `Keycap {label, key_name, lit, col, row, group}`; `drawKeycaps(draw_list, origin, cap_px, gap_px, group_gap_px, caps, show_key_names, lit_color)`; `keymapCaps(set, levels, labels)`; `keymapGrid(set)` (k_free 5x2, k_slice 4x2).
  - k_free has UP/DOWN, the WASD cluster and JET/ATT in three groups. Its `label` is the bound key (big) and `key_name` the action tag (small).
  - k_slice is an inverted T plus JET. Its `label` is the action word (big) and `key_name` the bound key (small).
  - `render/hud.cpp` ~1186 `drawKeymapElement` sizes `cap_px` from `keymapGrid` with two half-cap group gaps budgeted.
  - `render/keycaps_test.cc` pins the cells.
- `render/view_state.hpp`: `HudKeyLevels` {move_left, move_right, move_forward, move_back, jump, ski, jet, attach}; `HudKeyLabels` {move_*, jump, ski, jet, attach, fire} (`fire` is filled but no cap shows it).
- Who fills those structs:
  - `shell/hud_state.hpp/.cpp`: `hudKeyLevelsFromActionLevels(levels)` (from `shell/frame_assembly.cpp:301`; `levels` are the controls' gated action levels, so a tutorial-gated or panel-swallowed key stays dark) and `hudKeyLevelsFromInput(input)` (scene viewer).
  - `shell/hud_weapon_keys.hpp/.cpp`: `hudKeyLabels(config)` prefers the composite (`bind_up_jump` before `bind_jump`, `bind_ski_down` before `bind_ski`), and `tutorialKeyNames(config)` copies that rule.
- `PlayerInputState` (scene viewer path) carries `controls.{move_*, thrust_z, ski_held, jet_held, fire_held, laser_held, attach_held}` and `intents.{jump_pressed, reload_pressed}`.
- HUD layouts:
  - Shipped `configs/default.hud.cfg` `hud_element_15 = type=keymap name=keys anchor=bottom offset=0,-60 size=230,90 set=auto`. Its neighbours at the 1280x720 reference: compass bottom-centre at offset 0,-16 and size 784x36 (its top at y = 720-52); status box bottom-left (186 wide); weapons box bottom-right (216 wide, 176 tall).
  - Schema seed `defaultHudLines()` (`render/hud_layout.cpp` ~1311): keymap bottom-right, pivot bottom-right, offset -248,-24, 230x90. The seed's compass is bottom-centre at offset 0,-16 and size 320x36.
- The attach engage itself (`input/keymap.hpp` `KeyMapper`, `AttachMode`) is not touched. In `k_hold` with `attach_with_ski` the ski level engages it.
- Wizard: `serve/first_start.hpp` `applyKeyScheme` (advanced = the defaults copied field by field; simplified = defaults plus listed overrides) and its key-step text at `serve/config_page/config_page.html:148-149`.
- Hard-coded Shift uses are disjoint from play: free-fly boost, replay 30 s seek, spectator glide. `shell/routing.cpp` reads `k_mod_shift` only there. No in-play Ctrl combination exists.
- STATUS "Wall lock" line says `AttachMode::k_side` is the default; the STATUS HUD line mentions keycaps. KEYS.md describes the old defaults, and its "Key setup" paragraph under Tutorial describes a key panel that the tutorial no longer has. All are orchestrator files (see Sequencing, docs step).

## Design

Modules touched: `config` (defaults), `configs/` (shipped input and HUD files), `render` (keycaps, view-state structs, HUD layout seed, keymap drawing), `shell` (levels and labels), `serve` (page text). There is no new dependency edge, and no change to the sim, wire, threads, input mapper or map format.

### New defaults (decided with the developer; source: the backlog bullet and the planning session)

| Field | New code default and `configs/default.input.cfg` line |
|---|---|
| `bind_up_jump` | `{"Left Shift", ""}`, `bind_up_jump = Left Shift` |
| `bind_down` | `{"Left Ctrl", ""}`, `bind_down = Left Ctrl` |
| `bind_ski` | `{"Space", ""}`, `bind_ski = Space` |
| `bind_ski_down` | `{"", ""}`, `bind_ski_down = ` (the arrow Up/Down defaults go away; Left/Right stay on the move keys) |
| `bind_marker_laser` | `{"Mouse Middle", ""}`, `bind_marker_laser = Mouse Middle` |
| `bind_fov_hold_in` | `{"", "Mouse X1"}`, `bind_fov_hold_in = , Mouse X1` (thumb button 4 as the SECOND binding, slot one left free for a key) |
| `bind_melee` | `{"E", "Mouse X2"}`, `bind_melee = E, Mouse X2` |
| `attach_mode` | `"hold"`, `attach_mode = hold` |
| `attach_with_ski` | `true` (unchanged) |
| `jet_down_enabled` | `true` (unchanged) |
| `bind_up`, `bind_jump`, `bind_attach`, `bind_up_jump_jet`, `bind_jet`, `bind_fire`, `bind_reload` | unchanged (unbound, unbound, unbound, unbound, `Mouse Right`, `Mouse Left`, `R`) |

Every other input field keeps its value. With these defaults:

- `KeyMapper` gives Left Shift both jump and up. Jump acts on the ground or attached; up thrusts only while the jet is held.
- Left Ctrl thrusts down only while jetting.
- Space skis, and in `k_hold` with `attach_with_ski` it also holds the attach.

Comment edits in `game_config.hpp` (describe the present, no history):

- Elemental block (above `bind_up`): "Elemental bindings: each names one action the key mapper composes into commands (input/keymap.hpp). The shipped layout binds the elemental down (Left Ctrl, jet down) and ski (Space, ski and, with `attach_mode = hold`, attach) apart, so a skier who jets is not pulled down."
- Composite block: "Composite bindings: each expands to more than one elemental action in the key mapper (`bind_ski_down` = ski + down, `bind_up_jump` = jump + up, `bind_up_jump_jet` = jump on the ground/attached, jet + up airborne). Only `bind_up_jump` (Left Shift) is bound by default."
- Laser and trajectory comment: "Left Alt shows the own 2 s trajectory tube, the middle mouse button shines the marker laser."
- `attach_mode` comment: "hold" becomes "(the default)" and the word "(the default)" leaves "side".
- `bind_melee` and `bind_fov_hold_in` comments: name the thumb buttons ("E, or the second thumb button"; "the first thumb button as second binding, aim-down-sights style").

The wizard text at `config_page.html:148-149` becomes:

```html
<p>Keys. Simplified: right mouse jumps on the ground and jets in the air, Space skis and holds
an attach, no down-jet. Advanced: the default bindings: Left Shift jumps and jets up, Left Ctrl
jets down, right mouse jets, Space skis and holds an attach.</p>
```

### Keymap grid (decided with the developer)

One 9x2 grid for both sets; columns 2 and 6 are always empty and are the visual split (no group gaps any more). `(col, row)`:

| row \ col | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|---|
| 0 | UP | JUMP | | | FWD | | | FIRE | JET |
| 1 | DOWN | SKI | | LEFT | BACK | RIGHT | | RELOAD | MARK |

- `k_free` (3D) draws all twelve caps. `label` = the bound key (big), `key_name` = the tag above (small).
- `k_slice` (2D) draws the same cells except FWD (4,0) and BACK (4,1), ten caps, so nothing moves when the view switches. `label` = the tag word above (big), `key_name` = the bound key (small); this is today's slice convention.
- `keymapGrid` returns `{9, 2}` for both sets.

Light by effect, caption by the most specialized bound binding:

| Cap | Caption: first bound binding's label, in this order | Lit while any of these is held |
|---|---|---|
| UP | `bind_up`, `bind_up_jump`, `bind_up_jump_jet` | `k_up`, `k_up_jump`, `k_up_jump_jet` |
| JUMP | `bind_jump`, `bind_up_jump`, `bind_up_jump_jet` | `k_jump`, `k_up_jump`, `k_up_jump_jet` |
| DOWN | `bind_down`, `bind_ski_down` | `k_down`, `k_ski_down` |
| SKI | `bind_ski`, `bind_ski_down` | `k_ski`, `k_ski_down` |
| JET | `bind_jet`, `bind_up_jump_jet` | `k_jet`, `k_up_jump_jet` |
| LEFT / RIGHT / FWD / BACK | `bind_move_left` / `_right` / `_forward` / `_back` | `k_move_left` / … |
| FIRE | `bind_fire` | `k_fire` |
| RELOAD | `bind_reload` | `k_reload` |
| MARK | `bind_marker_laser` | `k_marker_laser` (the key, not the toggle state) |

- Elemental beats a two-action composite, which beats the three-action `bind_up_jump_jet`.
- A binding counts as bound when its primary or secondary is non-empty; its label is the primary, else the secondary.
- So a composite captions every cap it feeds when nothing more specialized is bound, and holding it lights all of them.
- The light rule is context-free (an `up_jump_jet` press lights UP, JUMP and JET whether grounded or not).
- Under the new defaults: UP "LShift", JUMP "LShift", DOWN "LCtrl", SKI "Space", FWD "W", LEFT "A", BACK "S", RIGHT "D", FIRE "LMB", RELOAD "R", JET "RMB", MARK "MMB" (short forms from `render/keycaps.cpp` `k_short_forms`). UP and JUMP both read LShift because only the composite is bound; that is the rule, not a defect.
- `tutorialKeyNames`: `up` = the JUMP caption (the tutorial's "Jump with {up}"), `down` = the SKI caption (`{down}` means ski in every step), `jet` = the JET caption.

Element size. A 9x2 grid at the existing ~44 px cap needs 414x92 (cap = min(414/9, 92/2) - 2 gap = 44 px; the engineering choice is to keep today's cap size, at which "LShift" and "Space" fit the tag):

- Shipped `configs/default.hud.cfg`: `hud_element_15 = type=keymap name=keys anchor=bottom offset=0,-60 size=414,92 set=auto`.
  - At 1280x720 it spans x 433..847 and y 568..660, clear of the compass (top at 668), the status box (right edge 202) and the weapons box (left edge 1048).
  - The anchor is unchanged, so 1920x1080 scales the same way.
- Schema seed `defaultHudLines()`: the keymap moves to the shipped placement: `anchor = k_bottom`, `pivot = k_bottom`, `offset 0,-60`, `414x92`, `k_auto`. The bottom-right spot would overlap the seed's compass once widened. Update the `defaultHudLines` Doxygen sentence "a `keymap` named `keys` bottom-right (`set=auto`), 16px left of the weapons box" to "a `keymap` named `keys` bottom-centre above the compass (`set=auto`)" and the code comment above it. In `fitHudLines`' Doxygen, change the parenthetical "(one right-hand `speed` bar, keys bottom-right)" to "(one right-hand `speed` bar)".
- `fitHudLines` has no rule for `keys` and gets none. Its shipped-file guarantee (no two enabled sized elements intersect, fitted or unfitted, at any viewport of at least 1280x720) must still hold with the 414x92 rect. Its existing test is the check; if it fails, the offset or size above is wrong, not the guarantee.
- `drawKeymapElement`: `cap_px = min(rect.w / cols, rect.h / rows) - k_cell_gap`, with no group-gap budget.

### Public API sketch

`src/unbound/render/view_state.hpp` (data):

```cpp
/// \brief Which of the `keymap` HUD element's caps are lit this frame (render/keycaps.hpp's
///   `keymapCaps`, one field per cap).
/// \detail Lit by effect: a field is true while any held action has that cap's effect, the
///   elemental action or any composite that includes it (`app::hudKeyLevelsFromActionLevels`
///   in shell/hud_state.hpp lists the sources), so one composite can light several caps.
struct HudKeyLevels {
    bool up = false;      ///< UP: jet up
    bool jump = false;    ///< JUMP
    bool down = false;    ///< DOWN: jet down
    bool ski = false;     ///< SKI
    bool jet = false;     ///< JET
    bool move_left = false;
    bool move_right = false;
    bool move_forward = false;
    bool move_back = false;
    bool fire = false;    ///< FIRE
    bool reload = false;  ///< RELOAD
    bool mark = false;    ///< MARK: the marker laser key
};

/// \brief Display names for the keys the `keymap` HUD element's caps show, one per
///   `HudKeyLevels` field.
/// \detail Filled by `app::hudKeyLabels` (shell/hud_weapon_keys.hpp) from `GameConfig`: each
///   cap names the most specialized bound binding with that cap's effect; an empty field means
///   nothing is bound and draws no key name.
struct HudKeyLabels {
    std::string up;
    std::string jump;
    std::string down;
    std::string ski;
    std::string jet;
    std::string move_left;
    std::string move_right;
    std::string move_forward;
    std::string move_back;
    std::string fire;
    std::string reload;
    std::string mark;
};
```

`src/unbound/render/keycaps.hpp`:

```cpp
/// \brief One drawn key cap: a headline (centred) and a secondary line (lower-left, small), its
///   lit state and its grid cell.
/// \detail Which one names the bound key and which one names the action differs by set (see
///   `keymapCaps`); `drawKeycaps` only draws `label` big and `key_name` small, clipped and
///   shortened to fit either way.
struct Keycap {
    std::string_view label;
    std::string_view key_name;
    bool lit = false;
    int col = 0;
    int row = 0;
};

/// \brief Draws `caps` as `cap_px` squares on a grid whose (0, 0) cell's top-left is `origin`,
///   `gap_px` between cells. A lit cap fills `lit_color` with dark text, an unlit one dark grey
///   with light text; `key_name` is drawn small in the cap's lower-left corner when
///   `show_key_names` and non-empty, the label centred. (Font fitting and truncation as today.)
/// \pre `cap_px > 0`; `gap_px >= 0`; `draw_list` non-null.
void drawKeycaps(ImDrawList* draw_list, ImVec2 origin, float cap_px, float gap_px,
                 std::span<Keycap const> caps, bool show_key_names, ImU32 lit_color);

/// \brief The cap list for a `keymap` element's set. Pure.
/// \detail Both sets use one 9x2 grid; columns 2 and 6 hold no cap and are the visual split.
///   Cells (col, row) and tags: UP (0,0), JUMP (1,0), FWD (4,0), FIRE (7,0), JET (8,0); DOWN
///   (0,1), SKI (1,1), LEFT (3,1), BACK (4,1), RIGHT (5,1), RELOAD (7,1), MARK (8,1). k_free
///   draws all twelve with `label` = the bound key (`labels.<field>`) and `key_name` = the tag;
///   k_slice draws the same cells except FWD and BACK (ten caps) with `label` = the tag and
///   `key_name` = the bound key. Every cap is lit from the `levels` field of the same name (UP
///   `up`, JUMP `jump`, DOWN `down`, SKI `ski`, JET `jet`, LEFT/RIGHT/FWD/BACK `move_left/
///   move_right/move_forward/move_back`, FIRE `fire`, RELOAD `reload`, MARK `mark`). No two caps
///   share a cell.
/// \pre `set != HudKeySet::k_auto` (resolve through `resolveKeySet` first); given `k_auto` anyway
///   it behaves as `k_free` (a documented fallback, not an error).
[[nodiscard]] std::vector<Keycap> keymapCaps(HudKeySet set, HudKeyLevels const& levels,
                                             HudKeyLabels const& labels);

/// \brief Grid columns x rows a set occupies: 9x2 for k_free and k_slice. Pure.
/// \pre as `keymapCaps` (k_auto behaves as k_free).
[[nodiscard]] constexpr std::pair<int, int> keymapGrid(HudKeySet set);
```

`src/unbound/shell/hud_state.hpp`:

```cpp
/// \brief This frame's `HudKeyLevels` off the sampled `ActionLevels`, for the `keymap` HUD
///   element -- render:api may not depend on `input`, so this is the one place the two
///   vocabularies cross.
/// \detail Lit by effect: `up` = `k_up || k_up_jump || k_up_jump_jet`; `jump` = `k_jump ||
///   k_up_jump || k_up_jump_jet`; `down` = `k_down || k_ski_down`; `ski` = `k_ski || k_ski_down`;
///   `jet` = `k_jet || k_up_jump_jet`; `move_left/right/forward/back` = `k_move_left/
///   k_move_right/k_move_forward/k_move_back`; `fire` = `k_fire`; `reload` = `k_reload`; `mark` =
///   `k_marker_laser`. Every other action (`k_attach`, `k_throw`, melee, weapon, view, FOV and
///   trajectory keys) is ignored. Pure.
[[nodiscard]] HudKeyLevels hudKeyLevelsFromActionLevels(ActionLevels const& levels);

/// \brief `HudKeyLevels` off a `PlayerInputState`, for a caller that drives the sim without the
///   key mapper (tools/scene_viewer's scripted input).
/// \detail By effect, as far as the input shows it: `up = controls.thrust_z > 0`, `jump =
///   intents.jump_pressed`, `down = controls.thrust_z < 0`, `ski = controls.ski_held`, `jet =
///   controls.jet_held`, `move_*` copy the same-named controls, `fire = controls.fire_held`,
///   `reload = intents.reload_pressed`, `mark = controls.laser_held`. `attach_held`,
///   `dash_pressed`, throw/switch edges and the view angles are ignored. A default-constructed
///   input yields all-false levels. Pure.
[[nodiscard]] HudKeyLevels hudKeyLevelsFromInput(PlayerInputState const& input);
```

`src/unbound/shell/hud_weapon_keys.hpp`:

```cpp
/// \brief Reads `config`'s bindings into a `HudKeyLabels` (the `keymap` HUD element's key names).
/// \detail A binding's label is its primary name, else its secondary, else empty (unbound). Each
///   cap takes the label of the first BOUND binding in its list, most specialized first (an
///   elemental before a two-action composite before `bind_up_jump_jet`): `up` = `bind_up`,
///   `bind_up_jump`, `bind_up_jump_jet`; `jump` = `bind_jump`, `bind_up_jump`, `bind_up_jump_jet`;
///   `down` = `bind_down`, `bind_ski_down`; `ski` = `bind_ski`, `bind_ski_down`; `jet` =
///   `bind_jet`, `bind_up_jump_jet`; empty when none of its list is bound. `move_left/move_right/
///   move_forward/move_back/fire/reload/mark` are the labels of `bind_move_left/move_right/
///   move_forward/move_back/fire/reload/marker_laser`. A set bound only through a composite shows
///   that key on every cap the composite feeds. `bind_attach` is not read. Pure.
[[nodiscard]] HudKeyLabels hudKeyLabels(GameConfig const& config);

/// \brief Reads `config`'s bindings into a `ui::TutorialKeyNames` (the tutorial panel's
///   placeholder substitution table).
/// \detail `up` = `hudKeyLabels(config).jump` (the tutorial's `{up}` is the jump key), `down` =
///   `hudKeyLabels(config).ski` (`{down}` is the ski key), `jet` = `hudKeyLabels(config).jet`;
///   the other fields as today: `left/right/fire/forward` take `bind_move_left/move_right/fire/
///   move_forward`, `slot1`/`slot2` `bind_weapon_slot_1/2`, `respawn` `bind_respawn`,
///   `side_view` `bind_toggle_slice_view`, `toggle_view` `bind_toggle_view`, `chat` `bind_chat`,
///   `throw_grenade` `bind_throw`, `melee` `bind_melee`, `map` `bind_map`, `loadout`
///   `bind_loadout_screen` (each primary, else secondary, else empty). Pure.
[[nodiscard]] ui::TutorialKeyNames tutorialKeyNames(GameConfig const& config);
```

`GameConfig` defaults are data, not functions. Their contract is the "New defaults" table above: the schema defaults (`GameConfig{}`) carry exactly those values, and `configs/default.input.cfg` parses to the same values for every field in the table.

## Acceptance criteria

- `GameConfig{}` has every value of the "New defaults" table. `configs/default.input.cfg` parsed with `parseGameConfigDomain(ConfigSection::k_input, …)` onto a base with other values yields the same value for every field in that table.
- `configs/default.input.cfg` still lists every input descriptor key (`default_config_files_test` green).
- No default input binding names the same key or button for two of these actions: `bind_up_jump`, `bind_down`, `bind_ski`, `bind_jet`, `bind_fire`, `bind_marker_laser`, `bind_fov_hold_in`, `bind_melee`, `bind_trajectory_preview`, `bind_throw`, `bind_reload`, `bind_weapon_last`, `bind_toggle_view`, `bind_voice_menu`, `bind_move_*`, `bind_weapon_slot_1..4`.
- `applyKeyScheme(x, defaults, k_advanced)` input domain equals `defaults`' input domain. `k_simplified` leaves `bind_up_jump`, `bind_down`, `bind_ski_down` unbound and `bind_ski = {"Space", ""}`. There is no code change in `first_start.*`.
- `keymapCaps` matches its Doxygen for both sets:
  - twelve caps in k_free and ten in k_slice;
  - every cell inside `keymapGrid` = 9x2;
  - columns 2 and 6 empty;
  - no "ATT" tag;
  - each cap's key name and lit state taken from the same-named field.
- `Keycap` has no `group`, `drawKeycaps` no `group_gap_px`, and `HudKeyLevels`/`HudKeyLabels` no `attach`. `grep -rn 'group_gap\|\.group\b' src/unbound/render/keycaps* src/unbound/render/hud.cpp` and `grep -rn 'labels\.attach\|keys\.attach\|levels\.attach' src tools` find nothing.
- The caption and light tables in Design hold for every cap:
  - an elemental beats a composite for the caption whenever both are bound;
  - a composite alone captions every cap it feeds;
  - holding a composite lights every cap it feeds.
- `hudKeyLabels(GameConfig{})` gives the names listed under "Under the new defaults" (full names: "Left Shift", "Left Shift", "Left Ctrl", "Space", "W", "A", "S", "D", "Mouse Left", "R", "Mouse Right", "Mouse Middle"). `tutorialKeyNames(c)`'s `up`/`down`/`jet` equal `hudKeyLabels(c)`'s `jump`/`ski`/`jet` for every `c`.
- The shipped `hud_element_15` and the seed keymap both read `anchor=bottom offset=0,-60 size=414,92 set=auto`. Each layout parses with zero errors.
- Art-critic screenshots at 1280x720 and 1920x1080, 3D and 2D, default sets:
  - the keymap rect overlaps no other enabled element of the same layout;
  - every tag and key name is drawn whole ("LShift", "Space", "RELOAD" included).
- ISSUE 26-09-15-05's file and both of its links are gone (`grep -rn 26-09-15-05` finds nothing outside git history).
- The wizard key-step paragraph reads as given in Design.
- No comment in the touched files still names Left Shift as the laser, Mouse Middle as zoom, Up/Left Ctrl/Down/Space as the composites' defaults, "side" as the default attach mode, an ATT cap, cap groups, or the seed keymap as bottom-right.
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` green.

## Test contract

The tester works from `render/keycaps.hpp`, `render/view_state.hpp`, `render/hud_layout.hpp`, `shell/hud_state.hpp`, `shell/hud_weapon_keys.hpp`, `config/game_config.hpp` and `serve/first_start.hpp`. The default key names, the cap cells and tags, the grid size and the element rect are this plan's documented contract and may be pinned. Elsewhere assert relations (a cap's key name equals the `labels` field it names; the shipped file equals the schema).

- `keymapCaps(set, levels, labels)` with twelve distinct label strings:
  - Per set: every documented cell holds the documented tag and the same-named label (in the set's big/small convention).
  - Counts are 12 (k_free) and 10 (k_slice); k_slice has no cap at (4,0) or (4,1).
  - No two caps share a cell; every `col < 9` and `row < 2`; nothing at col 2 or 6; no "ATT".
  - Levels: each `HudKeyLevels` field set alone lights exactly the cap of that name. In k_slice `move_forward`/`move_back` alone light nothing.
  - `k_auto` equals k_free.
- `keymapGrid`: 9x2 for k_free, k_slice, k_auto.
- `drawKeycaps`: no new test needed beyond compiling the existing ones against the new signature. Do not test pixels.
- `hudKeyLevelsFromActionLevels(levels)`, one action held at a time:
  - Elementals: `k_up` lights `up` only; `k_jump` `jump` only; `k_down` `down` only; `k_ski` `ski` only; `k_jet` `jet` only; `k_fire` `fire` only; `k_reload` `reload` only; `k_marker_laser` `mark` only; each move action its own field only.
  - Composites: `k_up_jump` lights `up` and `jump`; `k_ski_down` lights `down` and `ski`; `k_up_jump_jet` lights `up`, `jump` and `jet`.
  - Ignored: `k_attach`, `k_throw`, `k_melee_attack`, `k_weapon_slot_1`, `k_fov_hold_in` and `k_trajectory_preview` alone yield all false.
  - Two held actions light the union of their fields.
  - Replace the case at `hud_state_test.cc` ~101 that maps `k_attach` to `.attach`. Reword the comment at ~117-122 to "lit by effect" without naming defaults.
- `hudKeyLevelsFromInput(input)`:
  - `thrust_z` +1 gives `up` only; -1 gives `down` only; 0 gives neither.
  - `jump_pressed` gives `jump`; `fire_held` gives `fire`; `reload_pressed` gives `reload`; `laser_held` gives `mark`.
  - `attach_held` alone gives all false; default input gives all false.
- `hudKeyLabels(config)`, per cap over its source list from the Design table:
  - only the k-th source bound gives its label, for each k;
  - two bound gives the earlier one;
  - none bound gives empty;
  - a secondary-only binding gives its secondary.
  - Only-composite sets: `bind_ski_down` alone gives `down == ski ==` its label; `bind_up_jump` alone gives `up == jump`; `bind_up_jump_jet` alone gives `up == jump == jet`.
  - `bind_attach` never changes any field.
  - `fire`/`reload`/`mark` follow their one binding.
  - Rewrite the existing `hud_weapon_keys_test.cc` cases that assert the composite wins (around lines 120-250) to the new order. Remove the `labels.attach` assertion (~209).
- `tutorialKeyNames(config)`: `up`/`down`/`jet` equal `hudKeyLabels(config).jump/ski/jet` over the configs above. Other fields as today.
- HUD layouts:
  - `parseHudLayout` of `configs/default.hud.cfg` (data `//configs:default_cfgs`) and of `defaultHudLines()` each yield a `keymap` element named `keys` with `anchor=bottom`, offset (0,-60), size 414x92, `set=auto`.
  - At 1280x720 its resolved rect intersects no other enabled element's resolved rect in that layout (use the layout's own rect resolver from `hud_layout.hpp`).
  - Replace any existing seed-rect pin for the keymap.
- Defaults:
  - (a) Schema test: `GameConfig{}` carries the table's values (replaces the literal pin at `game_config_test.cc:60-61`).
  - (b) Relation test, pattern of `app/loadout_screen_default_key_test.cc`, data `//configs:default_cfgs`: parsing `configs/default.input.cfg` onto a scrambled base equals `GameConfig{}` for every table field.
  - (c) The no-duplicate-key relation from the acceptance criteria, over `GameConfig{}`'s primaries and secondaries of the listed fields (empty names excluded).
- `applyKeyScheme`: the existing relation tests stay. Add one for `k_advanced`: the output's `bind_down`, `bind_ski`, `bind_ski_down` and `attach_mode` equal `defaults`'.
- Smoke scenario:
  1. Parse `configs/default.input.cfg` into a `GameConfig` and take `hudKeyLabels` of it.
  2. For `ActionLevels` with only `k_down`, then only `k_ski`, then only `k_up_jump` held, take `hudKeyLevelsFromActionLevels`.
  3. Build `keymapCaps(k_free, …)` and `keymapCaps(k_slice, …)`.
  4. Assert:
     - the DOWN cap carries the `bind_down` name and is lit only in the first frame;
     - the SKI cap carries the `bind_ski` name and is lit only in the second;
     - UP and JUMP carry the `bind_up_jump` name and are both lit only in the third;
     - under the shipped defaults, UP and JUMP are the only two caps sharing a key name.
- Do not test: keycap short forms, font sizes or pixel positions; the HTML paragraph text; other input fields' values; `KeymapSettings`' member defaults; `tester*.cfg` contents; `KeyMapper`'s attach behaviour (unchanged, covered by its own tests).

## Playtest steps

Use a fresh config dir so the shipped defaults seed it: `rm -rf "$TMPDIR/ub-keys"; ./play --config-dir "$TMPDIR/ub-keys"`. In the wizard choose a name, any display, Keys "Advanced", skip the tutorial, then play local on the skatepark map, 3D first person.

- P-CFG (new) Default movement keys:
  - Left Shift on the ground jumps; held while jetting (right mouse) it climbs.
  - Left Ctrl while jetting dives; Left Ctrl alone on the ground does nothing visible.
  - Space skis downhill and never pulls you down while jetting.
  - Wrong: Space dives while jetting, or Shift does nothing on the ground.
- P-MOV (new) Hold-ski attach:
  - Holding Space beside a steep wall in reach locks on without a side key; releasing Space or Shift (jump) lets go.
  - Wrong: you need the side key toward the wall.
  - Over-corrected: skiing through the half pipe or a corridor with Space held snaps you onto every steep side wall so often that a straight run is impossible. Report this; it is the cost of the hold mode the developer chose.
- P-CFG (new) Mouse buttons:
  - The middle button shines the wrist laser.
  - Thumb X1 (back) holds the zoom in.
  - Thumb X2 (forward) swings melee, as E does.
  - Wrong: the browser's or OS's back/forward action fires (watch the browser panel tab if open), or the laser shows on Left Shift.
- P-HUD (new) Keymap grid, at 1280x720 and at 1920x1080 (`window_width/height`), first in 3D, then in the 2D side view (bind `bind_toggle_slice_view` in the menu, or the tutorial's 2D lessons):
  - 3D, bottom centre above the compass:
    - top row UP LShift, JUMP LShift, gap, FWD W, gap, FIRE LMB, JET RMB;
    - bottom row DOWN LCtrl, SKI Space, gap, LEFT A, BACK S, RIGHT D, gap, RELOAD R, MARK MMB.
  - Each key lights its own cap while held: Shift lights UP and JUMP together; R lights RELOAD; middle mouse lights MARK.
  - 2D: the same cells without FWD/BACK, words big and keys small.
  - Wrong: the grid overlaps the compass, the status or the weapons box; a cap reads ATT; a tag is cut ("LShi…", "RELO…"). A cut tag at 44 px caps is a fit defect: report it, do not retune here.
  - Combined keys: in the in-game menu set `bind_ski = ` and `bind_down = ` and leave `bind_ski_down = Space`. DOWN and SKI both read Space, and holding Space lights both.
  - Then set `bind_ski = J`: SKI reads J and DOWN still reads Space.
  - Wrong: a caption stays on the combined key while its elemental key is bound.
- P-MOD (new) Tutorial names: `./play --config-dir "$TMPDIR/ub-keys" --tutorial`:
  - The jump lesson says "Jump with Left Shift".
  - The ski lesson says "Hold Space…".
  - SKI lights while skiing in 2D.
  - Leg A's wall ride works by holding Space against the wall.
- Windows only (P-WIN, new): jump with Left Shift five times quickly. If the Sticky Keys prompt opens, report it (follow-up below).

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.

1. Keycap drawing without groups:
   - `render/keycaps.hpp/.cpp`: drop `Keycap::group` and `drawKeycaps`' `group_gap_px`, keeping today's two sets at their current cells.
   - `render/hud.cpp` `drawKeymapElement`: the new `cap_px` formula without a group budget.
   - Update `keycaps_test.cc`.
   Today's caps simply lose their group spacing in this intermediate state. That is acceptable for one commit; the next step restores the split with empty columns.
2. HUD vocabulary and grid, one commit, because the struct change breaks every reader at once:
   - `render/view_state.hpp` structs.
   - `render/keycaps.*` `keymapCaps`/`keymapGrid` 9x2 and its doc, removing the `\todo ISSUE 26-09-15-05` line.
   - `shell/hud_state.hpp/.cpp` both level functions.
   - `shell/hud_weapon_keys.hpp/.cpp` `hudKeyLabels` and `tutorialKeyNames`.
   - The shipped `configs/default.hud.cfg` line and the `defaultHudLines()` seed with its doc.
   - Update `keycaps_test.cc`, `hud_state_test.cc`, `hud_weapon_keys_test.cc` and `hud_layout_test.cc`.
   - `grep -rn '\.attach\b\|HudKeyLevels{\|HudKeyLabels{' src tools` for remaining readers (the scene viewer uses `hudKeyLevelsFromInput`).
   No BUILD change is expected; check that the layout test's `data` includes `//configs:default_cfgs`.
3. Input defaults:
   - `config/game_config.hpp` values and comments.
   - `configs/default.input.cfg` lines, deleting the `# ISSUE 26-09-15-05` comment line.
   - Delete `docs/issues/low-26-09-15-05-att-keycap-empty.md`.
   - Replace `config/game_config_test.cc:60-61` with the schema-default test; add the shipped-file relation and no-duplicate tests.
   - `serve/config_page/config_page.html:148-149` text.
   Run the whole suite: tests that build `GameConfig{}` and expect side-mode behaviour must be found here. Fix such a test by setting `attach_mode = "side"` explicitly where side mode is what it checks.
4. Docs, by the orchestrator when the plan lands (not the coder):
   - KEYS.md rows:
     - `bind_ski_down` unbound;
     - `bind_up_jump` Left Shift;
     - jet up/down: `bind_down` Left Ctrl;
     - ski: `bind_ski` Space;
     - the attach row's default mode is now `hold` (hold ski near a face of 60 degrees or more; release or jump lets go), with `side` described as the option;
     - FOV hold in `, Mouse X1`;
     - marker laser Mouse Middle;
     - melee `E, Mouse X2`.
   - KEYS.md wizard paragraph.
   - Delete KEYS.md's stale tutorial "Key setup" paragraph (the tutorial has no key step).
   - STATUS:
     - "Wall lock": `AttachMode::k_hold` is the default;
     - the HUD line: the keymap is a 9x2 grid, lit by effect, captioned by the most specialized binding.
   - PLAYTEST:
     - P-MOV-13 ("`attach_mode = side` (default)");
     - P-MOD-36 ("wrist laser (Left Shift)");
     - the zoom step at PLAYTEST.md:735 ("hold zoom (Mouse Middle)");
     - P-VGS-05 ("hold Left Shift the marker laser … Middle Mouse still zooms in");
     - P-HUD-03 (its keycap layout and "ATT cap empty on default config" are replaced by the new grid step);
     - add the steps above.

Parallel with other plans: steps 1-2 touch `render/keycaps.*`, `render/view_state.hpp`, `render/hud.cpp` (`drawKeymapElement` only), `render/hud_layout.cpp` (seed only), `configs/default.hud.cfg` and `shell/hud_*`. Do not run them in parallel with a plan editing those (check `docs/plans/` for in-progress HUD plans). Step 3 conflicts only with plans editing input defaults or `config_page.html`'s setup section.

## Open questions

None.

## Out of scope / follow-ups

- Windows Sticky Keys: five quick Shift presses open the OS prompt. If P-WIN confirms it, the follow-up is to switch the shortcut off while the game has focus (Windows `SystemParametersInfo(SPI_SETSTICKYKEYS)`, restored on exit).
- An empty keymap cap (e.g. DOWN in the simplified scheme) draws as a plain dark square. Dimming or hatching it is a HUD art item.
- Old HUD files (`tester*.hud.cfg`, existing player dirs) keep a 230x90 keymap and draw the 9x2 caps at about 23 px. A HUD reset or a per-element "restore default rect" would fix them.
- KEYS.md still says Z for the spectator first/third toggle and for "view toggle" in the tutorial paragraph while `bind_toggle_view` defaults to C. That is a separate KEYS.md correction.
- `game_config.hpp:364-366` claims mouse buttons are for "movement actions only -- weapon slots are keyboard-only", but `apply_bindings` accepts them everywhere. Verify, then fix the comment or the resolver.
- A "reset input to the defaults" button in the panel, for players who want the new keys on an old set.
- The tutorial placeholders `{up}`/`{down}` mean jump/ski. Renaming them `{jump}`/`{ski}` would match the HUD's vocabulary.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (`keymapCaps`/`keymapGrid` keep the `k_auto` rule, `drawKeycaps` its pointer and size preconditions).
- [x] Every number has a source: key names, cells and the 9x2 grid come from the developer's decisions. 414x92 is an engineering choice that keeps today's ~44 px cap; offset 0,-60 is the existing shipped anchor.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (no sim or mapper code touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
