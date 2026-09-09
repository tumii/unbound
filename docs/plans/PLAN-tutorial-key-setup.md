# PLAN-tutorial-key-setup: the key walkthrough, the player's own config, full-slice task zones

Status: ready
Backlog source: docs/backlog/extend-tutorial-map.md (part 1 of two plans; part 2 is
[PLAN-tutorial-3d-parcours.md](PLAN-tutorial-3d-parcours.md))
Concept sources: `csvs/unbound - progression.csv` rows "tutorials / idea: since the experience in this game is radically different from a mainstream fps, people need to be guided climbing the learning cliff", "core tutorials: all core mechanics (skiing, jetting, inheritance) have dedicated core tutorials that are (kind-of) obligatory"; `csvs/unbound - movement.csv` rows "for-, backward, left, right: business as usual", "up, aka. jump: if jetting: jet upwards, if not: jump", "down, aka. ski: if jetting: jet downwards, if not: ski", "jet: use jet (costs energy!)"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

Draft lines this plan implements, verbatim: "First: key picker"; "Note that at the point when the real keys are set, the tutorial shall write a `<given_name>.player.cfg`, and input.cfg. At this point, the uuid will be generated."; "Remove the uuid id from all editors (web-based and ingame), it will live hidden in the config (so it is still accessible, but only with a _bit_ of effort)."; "Set that new config as active then."; "As a side bugfix, make sure the zones for the tasks are always complete slices (from x_start_zone_0 to x_start_zone_1) -> right now it is easily possible to, e.g., miss the roof checkpoint (when jetting over it and not landing on it)".

Developer decisions (2026-09-09): the walkthrough asks the **twelve essentials** one by one, then offers the remaining thirteen default-bound actions in one yes/no question — the original draft's "all keys that are bound in the default config are asked" without a 25-step wall for a player who just wants to play. The preset question is **two** answers only ("keep the recommended keys" / "choose my own"); the shipped default config already binds W/A/S/D, so it *is* the draft's "was preset" and no second preset table is invented. The identity write covers **all six domains** under the player's own name, not just player+input, so the game stops writing `default.*.cfg` after the tutorial. Task zones become **pure x-slabs** with no z bound — "overhang can be made small so that the user does not get the completion message once they land but 2 m later; stays simple". The tutorial boss's shotgun is **not** part of this plan (see Out of scope).

## Goal

A first-launch player leaves the tutorial owning their controls and their identity: after the three view steps the course asks whether to keep the recommended keys or set their own, walks them through the essentials one press at a time, then writes every config domain to `<their name>.<domain>.cfg`, mints their `player_uid` there and makes that config active — so the second launch is *their* game, not `default`'s. The same pass fixes the checkpoint class of bug the draft reports: a task's position trigger becomes a full slice of the world between two x values, so no checkpoint can be flown past. `csvs/unbound - progression.csv` calls the core tutorials "kind-of obligatory"; a tutorial that hands back a half-configured game undoes that.

## Scope

- In:
  - `app/binding_capture` — one SDL-event-to-binding-name reader, shared by the settings menu's capture widget and the new walkthrough.
  - `app/key_picker` — the walkthrough's step table and stage machine (pure over `GameConfig` + one SDL event).
  - `app/shell_panels` — `drawKeyPickerPanel`, the walkthrough's own modal window.
  - `app/player_config` — display name → config name, name uniquing, and the six-domain install + active selection.
  - `config`: `FieldDescriptor::hidden`, `player_uid` marked hidden, `generatePlayerUid` exported, `configSchemaJson` emitting `"hidden"`.
  - Editors: the in-game settings menu and the browser panel skip hidden fields while still round-tripping their values.
  - Tutorial: a new `Phase::k_keys` between `k_view_first` and `k_done`; `TutorialAppState::keys_configured`; `TutorialView::awaiting_keys`.
  - `physics/tutorial_course.hpp`: `phaseAdvanceXMm` replacing the six ad-hoc position rules; the dead landmark constants deleted.
  - `maps/tutorial_source/gen_tutorial.py`: the two shore pylons become one solid shore bank, so no walkable route exists under the shore plate.
  - `app/sim_input_gate.hpp` + `main.cpp` wiring.
- Out (non-goals and follow-ups):
  - The 3D parcours, the map growth, the longer ramp and the two extra rooms — [PLAN-tutorial-3d-parcours.md](PLAN-tutorial-3d-parcours.md).
  - **The tutorial boss's shotgun.** The developer's finding stays a finding: the orchestrator files an ISSUES entry "investigate shotgun tracer visibility in the 2D view" (the boss fires the shotgun as shot 4 of 4 per volley — 6 `k_chaingun_round` pellets at 833 m/s, which draw almost nothing in the slice view; `ISSUES.md` already records that no code defect was found). No boss, weapon-table or tracer change here.
  - `bind_attach` (unbound by default, not taught yet), `bind_up`/`bind_down`/`bind_jump`/`bind_ski` (the elemental halves of the composite binds), `bind_weapon_slot_melee`/`_arm`, `bind_weapon_next`/`_prev`, the four `fov_step/min/max/reset` binds and `bind_open_menu` — none are asked (see `keyPickerExtras`'s `\detail` for why Escape is excluded).
  - Making F1–F9/N/M/Tab bindable (ISSUES "Not every key is configurable").
  - A pre-engine first-launch setup dialog (ISSUES "No first-launch setup flow" is narrowed, not closed, by this plan).
  - Rebinding the mouse look axes, sensitivity or invert — the walkthrough only touches `BindingField`s.

## Current state

- **The 2D course is landed and playtested-pending** (STATUS "Tutorial course (part 1)", PLAYTEST §AQ/§AW/§AX). `physics/tutorial_course.hpp` holds 19 phases + `k_done` (`k_phase_count = 20`), `sectionSpawnXmm`/`sectionSpawnZmm`, `weaponsForPhase`, `spawnSlotForPhase`, the `*VisibleForPhase` predicates, `zoneStartPhase`/`zoneEndPhase` (phases sharing a `sectionSpawnXmm`) and the landmark constants `k_slope_x_mm`, `k_bowl_exit_x_mm`, `k_roof_x_min_mm`/`k_roof_x_max_mm`, `k_far_shore_x_mm`, `k_tunnel_wall_x_min_mm`, `k_room_entry_x_mm`, `k_arena_entry_x_mm`.
- `app/tutorial_director.cpp` `phaseComplete()` reads those constants directly: `k_building` needs `ego->grounded && x in [-50000, -30000]` (the miss the draft reports — jetting over the house roof never lands there), `k_gap` needs `ego->grounded && x in [46000, 66000)`, the other four are plain `x >= …`. `advancePhase()` moves `k_view_first` → completed + `k_done`. `afterTick` also updates `m_displayed_zone_start` from `sectionSpawnXmm`.
- `app/tutorial_channels.hpp`: `TutorialAppState{view, name_answered, player_name, key_names}`, the `TutorialDirectorInterface` seam, `TutorialChannels`.
- `ui/tutorial_view.hpp`: `TutorialGates`, `TutorialTask`, `TutorialView` (with `awaiting_name`, `hide_melee`, `hide_arm`, `show_energy_bar`, `show_health_bars`), `substituteKeyNames`, `tutorialNameFromChat`.
- `maps/tutorial_source/gen_tutorial.py`: 11 structures. `shore_wall_near` (x 96..104) and `shore_wall_far` (x 172..180) are two pylons from the valley floor (−41 m, seated to −44.5 m) up to 10.5 m, carrying `shore_plate` (x 54..184, top 14 m). **The space under the plate between and beside the pylons is open walkable valley all the way east** — the reason a pure x-slab trigger for `k_gap` would be dishonest today.
- `app/config_menu.cpp`: `ConfigMenuState::capturing`, `drawBindingField` (two capture buttons), `feedConfigMenuEvent` (Escape cancels / Backspace clears / key, mouse button, wheel assign; file-local `mouseButtonName`), `copyDomainFields`, `loadDomainInto`, `saveConfigDomain`. The field loop at `config_menu.cpp` ~line 420 renders every `fieldDescriptors()` row whose `section` matches.
- `serve/config_server.cpp`: the page's `values`/`keyOrder` maps, the initial render loop (~line 694, keyed by `keyOrder`), `renderDomainForm` (~line 784, keyed by `fieldsForDomain`), `serializeDomain` (~line 848) and `serializeAll` (~line 867) — the last two are what a save posts, and they must keep emitting hidden fields.
- `config/game_config.cpp`: `generatePlayerUid()` in the anonymous namespace; `loadGameConfigFromDomains` mints a uid into the resolved player-domain file whenever it is empty or the player domain fell back to `default.player.cfg`; `fieldSchemaJson`/`configSchemaJson`; `ensureConfigDir`; `writeActiveSelectionForName`; `isValidConfigName` (`[a-z0-9][a-z0-9_-]{0,31}`); `domainFileName`.
- `app/main.cpp`: `apply_bindings()` (~380) re-resolves every binding + `hudKeyLabels`/`tutorialKeyNames`; `tutorial_active` (~387); the chat-line name capture (~1050) writing `config.player_name` through `saveConfigDomain` under the *active* player name; the completion write (~1299) setting `tutorial_completed = 1` the same way; `simInputLive` (~1747); `apply_mouse_mode` (~912); the X/Z handlers (~1486/1521) gated on `tutorial_view.gates.view_toggle`.
- ISSUES: "No first-launch setup flow" (narrowed here), "`configs/default.loadouts.cfg` keeps turning up modified on main after playtests" and "`default_config_files_test` reads `configs/default.*.cfg` from the working tree" (both caused by the game saving into `default.*`; this plan removes the tutorial's contribution to them), "Tutorial boss never fires the shotgun at a player behind it" (untouched, see Out of scope).

## Design

### 1. Full-slice task zones (`physics/tutorial_course.hpp`, `app/tutorial_director.cpp`)

A phase's position trigger becomes a slab bounded only in x — open in y and z — so a phase can never be missed by flying over or beside its landmark. The six landmark constants are deleted and replaced by one table.

```cpp
/// \brief The x (mm) the ego must reach for `phase` to complete, or nullopt when `phase` has a
///   completion rule of its own (a key press, a world event, a counter).
/// \detail The course's position triggers are FULL SLICES: bounded only in x, open in y and z,
///   so a phase can never be missed by passing over or beside its landmark -- the house roof used
///   to demand a landing (`grounded` inside the house's own footprint), which a jetting player
///   flies straight past. Values, in phase order: k_step -150000 (the slope's foot),
///   k_bowl_exit -70000 (the bowl's east lip), k_building -40000 (the house's mid-plane: the
///   house is solid from 14.5 m to its 24 m roof over x -50000..-30000, so the roof is the only
///   way through that x), k_gap 56000 (2 m past the shore plate's west edge at 54000, so the
///   task ticks just after the landing rather than in mid-air over it), k_room 86000,
///   k_lessons 110000. Every other phase returns nullopt. Pure.
[[nodiscard]] constexpr std::optional<double> phaseAdvanceXMm(Phase phase);
```

`phaseComplete()` becomes: `if (auto const advance_x = tutorial::phaseAdvanceXMm(m_phase)) return ego.has_value() && xMm(*ego) >= *advance_x;` followed by the existing switch for the non-position phases. `k_building`'s `grounded`/upper-bound clause and `k_gap`'s `grounded`/`k_tunnel_wall_x_min_mm` clause are gone.

Deleted from `tutorial_course.hpp`: `k_slope_x_mm`, `k_bowl_exit_x_mm`, `k_roof_x_min_mm`, `k_roof_x_max_mm`, `k_far_shore_x_mm`, `k_tunnel_wall_x_min_mm`, `k_room_entry_x_mm`, `k_arena_entry_x_mm`. Kept: `k_valley_x_min_mm` / `k_valley_x_max_mm` (the valley-stuck hint, unchanged), `k_move_left_x_mm` / `k_move_right_x_mm`, the block/boss constants. `zoneStartPhase`/`zoneEndPhase` and the `m_displayed_zone_start` logic are untouched — the checklist's zone grouping still keys on `sectionSpawnXmm`.

### 2. The shore bank (`maps/tutorial_source/gen_tutorial.py`)

The `k_gap` slab at x ≥ 56 000 is only honest if no walkable route to that x exists other than the shore plate. Today the valley floor (−41 m) runs east under the plate forever. Fix: the two pylons become **one** box with the plate's own footprint.

| structure | replaces | `boxFromTopBottomZ(cx, cy, half_x, half_y, top_z, bottom_z)` |
|---|---|---|
| `shore_bank` | `shore_wall_near` + `shore_wall_far` | `(119000, 0, 65000, 40000, (10.0 + SHORE_PLATE_OVERLAP_M) * 1000.0, (VALLEY_FLOOR_Z_M - TERRAIN_SEAT_MARGIN_M) * 1000.0)` |

x 54 000..184 000, z −44 500..10 500 — the same span as `shore_plate` (x 54..184, top 14 m), which now rests on it with the 0.5 m overlap the pylons had. Structure count 11 → 10. The valley becomes a closed pit (x 22..54, floor −41 m) whose east face is the bank's unclimbable structure face; `SHORE_PLATE_OVERLAP_M`, `TERRAIN_SEAT_MARGIN_M` and `VALLEY_FLOOR_Z_M` keep their current values and meanings. No terrain-layer change, no manifest schema change, no other structure moves.

Consequence for the pinned sim invariants (`physics/tutorial_course_test.cc`): a ski-only launch off the kicker now clips the bank's west face at x = 54 000 instead of settling on open valley floor around x ≈ 66 000. Invariant (a) is **restated** from "never grounded at x ≥ 46 000" to **"never reaches x ≥ 56 000"** (`phaseAdvanceXMm(k_gap)`) — the property that actually matters, and the one the new trigger reads. Invariants (b), (c) and (d) are unchanged in wording and must still pass.

### 3. `Phase::k_keys` (`physics/tutorial_course.hpp`, `app/tutorial_*`, `ui/tutorial_view.hpp`)

One new phase, inserted between `k_view_first` and `k_done`; `k_phase_count` 20 → 21.

| table | value for `k_keys` |
|---|---|
| `sectionSpawnXmm` | `106000` (the arena group, same as `k_boss`..`k_done`) |
| `sectionSpawnZmm` | `14000` |
| `weaponsForPhase` | same as `k_view_first`: `{melee, pistol, disc_launcher_s, none, none, none}` |
| `spawnSlotForPhase` | `1` |
| `phaseAdvanceXMm` | `nullopt` |
| `meleeVisibleForPhase` / `armVisibleForPhase` / `energyBarVisibleForPhase` / `healthBarsVisibleForPhase` | all true (they are `>=` comparisons against earlier phases and need no edit) |
| checklist task text | `"Set up your keys"` |
| message | `"Last thing: your controls. Keep the recommended keys, or press your own -- {chat} still opens chat if you want to say something."` |
| gates | identical to `k_view_first`'s (everything open) |
| completion | `m_last_app_state.keys_configured` |

`advancePhase()`: `k_view_first` now advances to `k_keys` (no completion); `k_keys` sets `m_completed = true`, moves to `k_done` and queues `k_done`'s lines — i.e. the `if (m_phase == Phase::k_view_first)` special case moves to `k_keys`.

`app/tutorial_channels.hpp` — `TutorialAppState` gains:

```cpp
    /// \brief Set by the shell the frame the key walkthrough finished AND the player's own
    ///   config was written to disk; stays true. The k_keys phase's completion rule.
    bool keys_configured = false;
```

`ui/tutorial_view.hpp` — `TutorialView` gains:

```cpp
    /// \brief True exactly while the active phase is k_keys: the shell opens the key
    ///   walkthrough (app/key_picker.hpp) on the rising edge and keeps it open until it
    ///   finishes. Mirrors `awaiting_name`'s contract for the chat name prompt.
    bool awaiting_keys = false;
```

### 4. `app/binding_capture` (target `app:binding_capture`, deps: SDL only)

The event-to-name half of `feedConfigMenuEvent`, lifted out so the walkthrough does not copy it. `config_menu.cpp`'s `mouseButtonName` moves here and `feedConfigMenuEvent` is rewritten on top of it with **identical observable behaviour** (its tests must pass unchanged).

```cpp
namespace unbound::app {

/// \brief What one SDL event means to a keybind capture.
enum class BindingCaptureKind : std::uint8_t { k_none, k_assign, k_clear, k_cancel };

/// \brief A capture result; `name` is meaningful only for `k_assign`.
struct BindingCapture {
    BindingCaptureKind kind = BindingCaptureKind::k_none;
    std::string name;
};

/// \brief The binding name a mouse button index uses ("Mouse Left", "Mouse Right",
///   "Mouse Middle", "Mouse X1", "Mouse X2"), or an empty view for any other index.
[[nodiscard]] std::string_view mouseButtonBindingName(std::uint8_t button);

/// \brief Reads one SDL event as a keybind capture.
/// \detail SDL_EVENT_KEY_DOWN: Escape -> k_cancel; Backspace -> k_clear; any other scancode ->
///   k_assign with `SDL_GetScancodeName`'s text, except a scancode with a null/empty name,
///   which is k_none (the caller keeps capturing). SDL_EVENT_MOUSE_BUTTON_DOWN -> k_assign with
///   mouseButtonBindingName, k_none for an index that has none. SDL_EVENT_MOUSE_WHEEL -> after
///   the SDL_MOUSEWHEEL_FLIPPED sign correction, y > 0 is k_assign "Mouse Wheel Up", y < 0 is
///   k_assign "Mouse Wheel Down", y == 0 is k_none. Every other event type is k_none. Reads
///   nothing but `event` and SDL's static scancode-name table.
[[nodiscard]] BindingCapture captureBinding(SDL_Event const& event);

}  // namespace unbound::app
```

### 5. `app/key_picker` (target `app:key_picker`, deps `config`, `app:binding_capture`)

```cpp
namespace unbound::app {

/// \brief One action the tutorial's key walkthrough asks the player to press a key for.
struct KeyPickerStep {
    std::string_view config_key;  ///< A `fieldDescriptors()` key whose spec is a BindingField.
    std::string_view title;
    std::string_view detail;
};

/// \brief Where the walkthrough is.
/// \detail k_idle: not running. k_offer: the "keep the recommended keys / choose my own"
///   question. k_essentials and k_rest: capturing, `index` naming the step inside
///   keyPickerEssentials() / keyPickerExtras(). k_offer_rest: the "set the remaining keys too?"
///   question. k_done: finished -- the shell writes the config and closes the panel.
enum class KeyPickerStage : std::uint8_t {
    k_idle, k_offer, k_essentials, k_offer_rest, k_rest, k_done,
};

/// \brief The walkthrough's whole state. `stolen_from` is the title of the action a
///   just-assigned key was taken away from, for the panel's note; empty when the key was free.
struct KeyPickerState {
    KeyPickerStage stage = KeyPickerStage::k_idle;
    std::size_t index = 0;
    std::string stolen_from;
};

/// \brief The twelve essential actions, in ask order: bind_move_forward, bind_move_back,
///   bind_move_left, bind_move_right, bind_up_jump, bind_ski_down, bind_jet, bind_fire,
///   bind_weapon_slot_1, bind_weapon_slot_2, bind_throw, bind_melee.
/// \detail `detail` carries the one line the panel prints under the title -- the composite
///   binds say what they do in both states ("jump on the ground, jet upward while jetting" /
///   "ski on the ground, jet downward while jetting", `csvs/unbound - movement.csv`), jet says
///   it costs energy, the grenade says it is a limited supply you hold to cook, and melee says
///   it is always ready. Every `config_key` names a BindingField in the input domain.
[[nodiscard]] std::span<KeyPickerStep const> keyPickerEssentials();

/// \brief The thirteen further actions, in ask order: bind_weapon_slot_3, bind_weapon_slot_4,
///   bind_weapon_last, bind_toggle_view, bind_toggle_slice_view, bind_respawn, bind_map,
///   bind_loadout_screen, bind_chat, bind_chat_team, bind_fov_hold_in, bind_fov_hold_out,
///   bind_screenshot.
/// \detail Together with keyPickerEssentials() this is every action the shipped
///   `configs/default.input.cfg` binds, minus `bind_open_menu`: Escape is the walkthrough's own
///   "keep this key" answer, so asking for it would make the question unanswerable. The menu key
///   stays whatever the config says and is editable in the settings menu like any other.
[[nodiscard]] std::span<KeyPickerStep const> keyPickerExtras();

/// \brief The step `state` is asking for, or nullptr when `state.stage` is not a capturing
///   stage or `state.index` is out of that stage's range.
[[nodiscard]] KeyPickerStep const* keyPickerCurrentStep(KeyPickerState const& state);

/// \brief Whether the walkthrough owns the keyboard right now (stage k_essentials or k_rest):
///   the shell must route every key/mouse/wheel event to feedKeyPickerEvent and to nothing else.
[[nodiscard]] bool keyPickerCapturing(KeyPickerState const& state);

/// \brief Whether the walkthrough owns the screen at all: any stage but k_idle and k_done.
///   The shell's modal gates (sim input, mouse capture, the settings/loadout/chat keys) read this.
[[nodiscard]] bool keyPickerOpen(KeyPickerState const& state);

/// \brief Starts the walkthrough at its first question (stage k_offer, index 0, no steal note).
/// \pre `state != nullptr`. Call once, on the rising edge of `TutorialView::awaiting_keys`.
void keyPickerBegin(KeyPickerState* state);

/// \brief Answers the k_offer question.
/// \detail `choose_own == false` copies the whole `input` domain of a default-constructed
///   `GameConfig` onto `config` -- the recommended keys exactly as shipped, discarding whatever
///   the player had -- and jumps to k_done. `choose_own == true` enters k_essentials at index 0
///   and changes no binding. No-op unless `state->stage == k_offer`.
/// \pre `state != nullptr && config != nullptr`.
void keyPickerAnswerOffer(KeyPickerState* state, GameConfig* config, bool choose_own);

/// \brief Answers the k_offer_rest question: `true` enters k_rest at index 0, `false` jumps to
///   k_done leaving every extra action bound as it already is. No-op unless
///   `state->stage == k_offer_rest`.
/// \pre `state != nullptr`.
void keyPickerAnswerOfferRest(KeyPickerState* state, bool set_rest);

/// \brief Binds `key_name` to the current step and advances one step.
/// \detail First clears `key_name` (exact, case-sensitive match) from BOTH slots of EVERY
///   BindingField in the input domain, so the walkthrough can never leave one key on two
///   actions; the title of the first step it was taken from -- searched over
///   keyPickerEssentials() then keyPickerExtras() -- lands in `state->stolen_from`, which is
///   cleared when the key was free or belonged to an action the walkthrough does not list.
///   Then writes `key_name` into the step's binding as `primary` and clears its `secondary`.
///   Advancing past the last essential enters k_offer_rest (index 0); past the last extra
///   enters k_done.
/// \pre `state != nullptr && config != nullptr`, `keyPickerCapturing(*state)`, and `key_name`
///   non-empty. A violated precondition is a no-op: nothing is written and the stage stands.
void keyPickerAssign(KeyPickerState* state, GameConfig* config, std::string_view key_name);

/// \brief Advances one step without touching any binding -- the player answered "keep what I
///   have" (Escape). Same stage transitions as keyPickerAssign; clears `stolen_from`.
/// \pre `state != nullptr`. A call while `!keyPickerCapturing(*state)` is a no-op.
void keyPickerKeep(KeyPickerState* state);

/// \brief Steps back one question, leaving every binding as it is (a key already assigned stays
///   assigned; the player simply gets asked again).
/// \detail At index 0 of k_essentials it returns to k_offer; at index 0 of k_rest it returns to
///   k_offer_rest. Clears `stolen_from`.
/// \pre `state != nullptr`. A call while `!keyPickerCapturing(*state)` is a no-op.
void keyPickerBack(KeyPickerState* state);

/// \brief Routes one SDL event into the walkthrough.
/// \detail `captureBinding` (app/binding_capture.hpp) decides: k_assign -> keyPickerAssign,
///   k_cancel (Escape) -> keyPickerKeep, k_clear (Backspace) -> keyPickerBack, k_none -> nothing.
///   Note the deliberate difference from the settings menu's capture widget, where Escape
///   cancels and Backspace clears the slot: the walkthrough has no "unbound" answer, so its two
///   control keys mean "keep this one" and "go back one".
///   Returns true when the event was consumed, so the shell drops it before its own key handlers.
/// \pre `state != nullptr && config != nullptr`. A call while `!keyPickerCapturing(*state)`
///   returns false and changes nothing.
[[nodiscard]] bool feedKeyPickerEvent(KeyPickerState* state, GameConfig* config,
                                      SDL_Event const& event);

}  // namespace unbound::app
```

### 6. `app/player_config` (target `app:player_config`, deps `config`)

```cpp
namespace unbound::app {

/// \brief A player's display name rendered into the saved-config name grammar.
/// \detail ASCII 'A'-'Z' are lowered; every byte that is not [a-z0-9_-] becomes '-'; runs of
///   '-' collapse to one; leading bytes that are not [a-z0-9] are dropped and trailing '-' and
///   '_' trimmed; the remainder is truncated to 32 bytes and re-trimmed. An empty result --
///   including an entirely non-ASCII name -- becomes "player". The return value always satisfies
///   config/game_config.hpp's isValidConfigName. Pure.
[[nodiscard]] std::string configNameFromPlayerName(std::string_view player_name);

/// \brief A config name in `dir` that no `<name>.player.cfg` occupies yet.
/// \detail `base` itself when `dir`/`<base>.player.cfg` does not exist; otherwise the first free
///   `<base>-<n>` for n = 2..99, `base` truncated (and re-trimmed of trailing '-'/'_') so the
///   suffixed name still fits the grammar's 32 bytes. With all 99 taken it returns `<base>-99`,
///   which the caller will overwrite. Only the player domain's file is probed -- the six domains
///   are always installed together, so one is a faithful witness for all.
/// \pre `isValidConfigName(base)`.
[[nodiscard]] std::string uniqueConfigName(std::string const& dir, std::string const& base);

/// \brief Writes every domain of `config` to `dir`/<name>.<domain>.cfg and makes `name` the
///   active selection for all six domains.
/// \detail Creates `dir` if needed, truncates and rewrites each of the six files from
///   `serializeGameConfigDomain`, then calls `writeActiveSelectionForName(dir, name)`. Returns
///   false -- leaving active.cfg untouched -- when `name` fails `isValidConfigName` or any
///   domain file cannot be opened for writing; files written before a failure are left behind
///   (an unwritable config dir is not recoverable here and never fatal to the session).
[[nodiscard]] bool installPlayerConfig(std::string const& dir, std::string const& name,
                                       GameConfig const& config);

}  // namespace unbound::app
```

`config/game_config.hpp` exports the uid minter (the definition moves out of `game_config.cpp`'s anonymous namespace, unchanged):

```cpp
/// \brief A fresh stable-per-player uid: 16 lowercase hex digits of a random 64-bit value
///   (`GameConfig::player_uid`).
/// \detail Not cryptographic -- it only needs to be unlikely to collide, not unguessable; the
///   server never authenticates it. Two calls never return the same value in practice, and the
///   result always parses through `parsePlayerUid` to a non-zero number unless the draw was
///   literally zero.
[[nodiscard]] std::string generatePlayerUid();
```

### 7. Hidden fields (`config`, both editors)

```cpp
struct FieldDescriptor {
    std::string_view key;
    ConfigSection section;
    FieldSpec spec;
    /// \brief True for a field the EDITORS must not show. Parsing, serialization and the config
    ///   files are unaffected -- a hidden field still round-trips through every save -- but the
    ///   in-game settings menu and the browser panel skip its row and `configSchemaJson` marks
    ///   it `"hidden":true`. Today only `player_uid`: identity stays reachable in the file, but
    ///   not one click away from being edited into a collision.
    bool hidden = false;
};
```

- `game_config_fields.cpp`: `{"player_uid", ConfigSection::k_player, StringField{&GameConfig::player_uid}, true}`. Every other row is unchanged (the new member defaults to `false`).
- `fieldSchemaJson`: appends `,"hidden":true` when set, nothing when clear.
- `app/config_menu.cpp`: the per-section field loop (~line 420) gains `if (field.hidden) continue;` before the widget dispatch. `widgetKindForField` and `fieldAppliesLive` are untouched.
- `serve/config_server.cpp` JS: the initial render loop (`for (const key of keyOrder)`) gains `if (field && field.hidden) continue;` and `renderDomainForm`'s loop gains `if (field.hidden) continue;`. **`serializeDomain` and `serializeAll` are not touched** — they read `values[key]`, which still holds the loaded uid, so a save round-trips it. `GET /config` and `POST /configs/...` are untouched.

### 8. The shell (`app/shell_panels`, `app/sim_input_gate.hpp`, `app/main.cpp`)

`app/shell_panels.hpp` gains the walkthrough's window (this module already owns the shell's non-HUD ImGui windows, and already depends on `config`):

```cpp
/// \brief What the key walkthrough's buttons do. Each may be empty (the button draws, a click
///   is a no-op) so tools/scene_viewer can submit the window without a live picker.
struct KeyPickerActions {
    std::function<void(bool choose_own)> answer_offer;
    std::function<void(bool set_rest)> answer_offer_rest;
};

/// \brief Submits the tutorial's key-walkthrough window: a centred, auto-sized modal titled
///   "CONTROLS".
/// \detail k_offer draws the question plus two buttons, "Keep the recommended keys" and "Choose
///   my own keys" (-> `actions.answer_offer(false/true)`). k_offer_rest draws "Set the remaining
///   <n> keys too?" plus "Set them" / "Keep the defaults" (-> `actions.answer_offer_rest`).
///   k_essentials and k_rest draw the step's title, its detail line, the key currently bound to
///   it (from `config`, primary else secondary else "(unbound)"), a "<i> / <n>" progress line,
///   "Press a key or mouse button. Escape keeps the current one, Backspace goes back.", and
///   `state.stolen_from`'s note ("taken from <title>") when non-empty. k_idle and k_done draw
///   nothing. Takes input (the two question stages need clicks), unlike the other panels here.
/// \pre window_width > 0 && window_height > 0.
void drawKeyPickerPanel(KeyPickerState const& state, GameConfig const& config, int window_width,
                        int window_height, KeyPickerActions const& actions);
```

`app/sim_input_gate.hpp`:

```cpp
/// \detail ... The tutorial's key walkthrough is a fourth modal owner: while it is open the
///   player is pressing keys AT it, and none of those presses may reach the sim.
[[nodiscard]] constexpr bool simInputLive(AppMode app_mode, bool config_menu_open,
                                          bool chat_input_open, bool loadout_screen_open,
                                          bool key_picker_open);
```

`main.cpp`, all of it gated on `tutorial_active`:

1. Owns `unbound::app::KeyPickerState key_picker;` and `bool tutorial_keys_written = false;` next to `tutorial_completion_written`.
2. After reading `tutorial_view` each frame: `if (tutorial_view.awaiting_keys && key_picker.stage == KeyPickerStage::k_idle && !tutorial_keys_written) { keyPickerBegin(&key_picker); apply_mouse_mode(); }`.
3. Event loop, immediately after `ImGui_ImplSDL3_ProcessEvent` and the `SDL_EVENT_QUIT` check: `if (unbound::app::keyPickerCapturing(key_picker) && unbound::app::feedKeyPickerEvent(&key_picker, &config, event)) continue;` — plus a bare `if (keyPickerCapturing(key_picker)) continue;` for any remaining key/mouse-down event, so nothing leaks into the game's own handlers while a key is being captured. Every other `!config_menu.open && …` guarded handler additionally gets `!unbound::app::keyPickerOpen(key_picker)`.
4. `apply_mouse_mode`'s `want_relative` gains `&& !unbound::app::keyPickerOpen(key_picker)`; `simInputLive(...)` gains the same as its fifth argument.
5. `drawKeyPickerPanel(key_picker, config, window_width, window_height, actions)` is submitted next to `drawTutorialPanel`, in both backends, with `actions.answer_offer = [&](bool own){ keyPickerAnswerOffer(&key_picker, &config, own); }` and `actions.answer_offer_rest = [&](bool rest){ keyPickerAnswerOfferRest(&key_picker, rest); }`.
6. The frame `key_picker.stage == KeyPickerStage::k_done && !tutorial_keys_written`:
   ```
   tutorial_keys_written = true;
   apply_bindings();                                   // the new keys go live, panel labels too
   config.player_uid = unbound::generatePlayerUid();   // identity is minted HERE, not at load
   std::string const slug = unbound::app::uniqueConfigName(
       config_dir, unbound::app::configNameFromPlayerName(config.player_name));
   bool const ok = unbound::app::installPlayerConfig(config_dir, slug, config);
   std::printf(ok ? "[tutorial] keys saved -- config '%s' is now active\n"
                  : "[tutorial] could not write config '%s' -- keys apply for this session only\n",
               slug.c_str());
   ```
   `apply_mouse_mode()` afterwards (the picker released the cursor).
7. `tutorial_app_buffer.publish(TutorialAppState{kind, tutorial_name_answered, tutorial_player_name, tutorial_key_names, tutorial_keys_written})` — so the director completes `k_keys` whether or not the write succeeded; a failed write must not strand the player in the tutorial.
8. The existing completion write (`tutorial_completed = 1`) is unchanged in code and now lands in `<slug>.player.cfg`, because `readActiveSelection(config_dir)` returns the slug after step 6.

Order matters: the *identity* write (step 6) happens before the *completion* write (`k_keys` completes on the next tick at the earliest), so `tutorial_completed = 1` is never orphaned in `default.player.cfg`.

### Numbers

| number | value | source |
|---|---|---|
| `phaseAdvanceXMm(k_gap)` | 56 000 mm | engineering: 2 m past `shore_plate`'s west face at 54 000 mm — the developer's "not once they land but 2 m later" |
| `phaseAdvanceXMm`, other five | −150 000 / −70 000 / −40 000 / 86 000 / 110 000 mm | the landmark constants they replace, unchanged except `k_building` (was the roof footprint's `[-50 000, -30 000]`, now its mid-plane) |
| `shore_bank` extents | x 54 000..184 000, y ±40 000, z −44 500..10 500 mm | `shore_plate`'s own footprint; top and bottom from the existing `SHORE_PLATE_OVERLAP_M` (0.5 m) and `TERRAIN_SEAT_MARGIN_M` (3.5 m) below `VALLEY_FLOOR_Z_M` (−41 m) |
| essentials / extras | 12 / 13 | developer decision; 25 of the 26 actions `configs/default.input.cfg` binds, `bind_open_menu` excluded |
| config-name cap, uniquing range | 32 bytes, `-2`..`-99` | `isValidConfigName`'s grammar `[a-z0-9][a-z0-9_-]{0,31}` |
| uid | 16 hex digits | existing `generatePlayerUid` |

## Acceptance criteria

- `phaseAdvanceXMm` returns the six values above and `nullopt` for every other phase, including `k_keys`; `k_slope_x_mm`, `k_bowl_exit_x_mm`, `k_roof_x_min_mm`, `k_roof_x_max_mm`, `k_far_shore_x_mm`, `k_tunnel_wall_x_min_mm`, `k_room_entry_x_mm` and `k_arena_entry_x_mm` no longer exist anywhere in `src/`.
- A director run in which the ego crosses x = −40 000 **airborne and never grounded over the house** completes `k_building`; a run that crosses x = 56 000 airborne completes `k_gap`. Neither needs `grounded`.
- `maps/tutorial.fpsmap` bakes with 10 structures; `world/tutorial_map_test` pins `shore_bank`'s centre/half extents/kind and that at y = 0, for every x in [56 000, 184 000], the world is solid from z = −41 000 (the valley floor's height) up to the plate's top at 14 000 — i.e. the only walkable surface there is the plate, and the valley is a closed pit ending at x = 54 000.
- `physics/tutorial_course_test` invariants: (a) restated as "a ski-only run off the kicker never reaches x ≥ 56 000" and passing; (b), (c), (d) unchanged and passing.
- `Phase::k_keys` exists between `k_view_first` and `k_done`; `k_phase_count == 21`; `weaponsForPhase(k_keys)` equals `weaponsForPhase(k_view_first)` and satisfies `validateLoadout` for `SuitType::k_light`; `sectionSpawnXmm(k_keys) == 106000`; `zoneStartPhase(Phase::k_keys) == Phase::k_boss` (the arena zone now runs `k_boss`..`k_done` and `k_keys` is inside it).
- The director advances `k_view_first` → `k_keys` without completing, and completes only when `TutorialAppState::keys_configured` is true; `view().awaiting_keys` is true exactly while the phase is `k_keys`; `view().completed` and all-true gates arrive with `k_done` as before.
- `captureBinding` honours its `\detail` for every event class; `feedConfigMenuEvent`'s existing tests pass unchanged.
- `keyPickerEssentials()` has 12 rows and `keyPickerExtras()` 13; every `config_key` in both names a `BindingField` in `ConfigSection::k_input` in `fieldDescriptors()`; the 25 keys are distinct; `bind_open_menu` is in neither.
- The union of the 25 `config_key`s plus `bind_open_menu` equals exactly the set of input-domain `BindingField`s that are non-empty in a default-constructed `GameConfig` (a test, so a future default binding cannot silently fall out of the walkthrough).
- `keyPickerAssign` leaves the assigned key on exactly one binding across the whole input domain, and reports the action it was taken from.
- `keyPickerAnswerOffer(state, config, false)` makes every input-domain field equal to a default-constructed `GameConfig`'s and reaches `k_done` without touching any other domain.
- `configNameFromPlayerName` output always satisfies `isValidConfigName`; `installPlayerConfig` writes six files and an `active.cfg` selecting the name for all six domains, and a following `loadGameConfigFromDomains` returns a config equal to the one written (uid included, no re-mint).
- `configSchemaJson()` marks `player_uid` `"hidden":true` and no other field; `serializeGameConfigDomain(ConfigSection::k_player, c)` still emits `player_uid = <c.player_uid>`; `config/default_config_files_test` still passes.
- A tutorial run reaching `k_keys`, answering the walkthrough and finishing leaves `configs/<slug>.{player,input,graphics,server,loadouts,hud}.cfg` on disk, `configs/active.cfg` selecting `<slug>` for all six, `<slug>.player.cfg` carrying a 16-hex-digit `player_uid` and `tutorial_completed = 1`, and `configs/default.player.cfg` untouched by the tutorial (playtest).
- `scripts/dependency-graph.sh --check` passes; the new edges are `app:key_picker -> config`, `app:key_picker -> app:binding_capture`, `app:player_config -> config`, `app:config_menu -> app:binding_capture`, `app:shell_panels -> app:key_picker` — all inside `app`, which may depend on everything.
- `docs/KEYS.md`'s Tutorial section names the key-setup step and says which keys it asks for and that Escape/Backspace mean keep/back there.

## Test contract

Do not test: prompt or panel wording, ImGui pixels, the exact `stolen_from` phrasing, the uid's bytes, the tuning numbers in `phaseAdvanceXMm` as literals beyond the boundary cases named below, the browser page's HTML.

- **`phaseAdvanceXMm`** — one case per phase (21 phases, 7 classes: the six with a value, and `nullopt` for the rest). Boundary: `phaseComplete` for `k_gap` at x = 55 999 (not complete) and 56 000 (complete).
- **`TutorialDirector`** (a `GameServer` on `maps/tutorial.fpsmap`, `data = //maps:tutorial_fpsmap`, ego teleported with `resetAgent` between ticks — the director must not care how the ego got there):
  - `k_building` completes from an ego placed at x = −40 000, z = 40 000 m, `grounded == false` (the draft's bug: this used to fail).
  - `k_gap` completes from an ego at x = 56 000 with `grounded == false`; does not complete at x = 55 000.
  - `k_view_first` completing advances to `k_keys`, `view().awaiting_keys == true`, `view().completed == false`, and the phase stays there for 100 ticks of `keys_configured == false`.
  - `keys_configured == true` completes `k_keys` on the next `afterTick`: phase `k_done`, `completed`, gates all true, `awaiting_keys` false.
  - `view().tasks` for the arena zone lists `k_boss`..`k_keys` in order once `k_keys` is active.
- **`captureBinding`** — key-down with a named scancode (assign, name matches `SDL_GetScancodeName`), Escape (cancel), Backspace (clear), a scancode SDL has no name for (none); each of the five mouse buttons (assign) and button index 9 (none); wheel y > 0, y < 0, y == 0, and y > 0 with `SDL_MOUSEWHEEL_FLIPPED` (assigns "Mouse Wheel Down"); an unrelated event type (none). `mouseButtonBindingName` for indices 1..5 and 0/6.
- **`key_picker`** — table shape (the two acceptance items above, including the "union equals the default-bound set" test); `keyPickerBegin` from `k_idle`; `keyPickerAnswerOffer` both answers (bindings after `false`, stage after both, and that a non-input field such as `player_name` is untouched); walking all 12 essentials with `keyPickerAssign` reaching `k_offer_rest`; `keyPickerAnswerOfferRest(false)` → `k_done`, `(true)` → `k_rest` index 0; walking all 13 extras reaching `k_done`; `keyPickerBack` at index 0 of each capturing stage and at index 3; `keyPickerKeep` leaves the binding byte-identical; duplicate handling (bind "K" to `bind_move_left`, then to `bind_fire`: `bind_move_left` ends unbound, `stolen_from` names the move-left step, and no other field holds "K"); `keyPickerCurrentStep`/`keyPickerCapturing`/`keyPickerOpen` for every stage. Precondition violations: `keyPickerAssign` with an empty `key_name`, or while `stage == k_offer`, changes nothing; `feedKeyPickerEvent` while not capturing returns false and changes nothing.
- **`player_config`** — `configNameFromPlayerName`: "Benjamin" → "benjamin"; "Tumi's Unbound!" → a valid name with no apostrophe or space and no repeated '-'; "  " → "player"; "日本語" → "player"; a 60-char name → 32 bytes and valid; "---x" → starts with 'x'; every case additionally asserted through `isValidConfigName`. `uniqueConfigName` in a temp dir: free base → base; base taken → `base-2`; base and `base-2` taken → `base-3`; a 32-byte base that is taken → still valid and different. `installPlayerConfig`: six files written, `readActiveSelection` names it for all six domains, a `loadGameConfigFromDomains` round-trip equals the written config (assert `player_uid`, `player_name`, one binding, one graphics field, one loadout field, one hud field); an invalid name returns false and leaves `active.cfg` untouched.
- **`generatePlayerUid`** — 16 characters, all `[0-9a-f]`, two calls differ.
- **Hidden fields** — `configSchemaJson()` contains `"key":"player_uid"` together with `"hidden":true`, and exactly one field carries that flag; `serializeGameConfigDomain(k_player, c)` contains `player_uid = <value>`; `parseGameConfigDomain` reads it back; `fieldDescriptors()` has `hidden == false` for every other row.
- **`simInputLive`** — the existing cases plus `key_picker_open == true` forcing false regardless of the others.
- **Smoke** — a `TutorialDirector` + `GameServer` on the baked map, driven from `k_view_first` through `k_keys` to `k_done` while a `KeyPickerState`/`GameConfig` pair is walked through `keyPickerAnswerOffer(true)`, twelve `feedKeyPickerEvent` key-downs, `keyPickerAnswerOfferRest(false)`, then `installPlayerConfig` into a temp dir and `loadGameConfigFromDomains` back: the reloaded config carries the twelve new primaries, the uid and the player name, and the director reports `completed`. This is the one test that proves the whole hand-off works end to end.

## Playtest steps

Setup: `bazel build //... && bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`; move `configs/active.cfg` and any personal `*.cfg` aside so `default.player.cfg` (`tutorial_completed = 0`) is what loads; `./play`.

1. **The roof checkpoint cannot be missed.** At the "Jet onto the building" step, jump and jet so you sail *over* the house without landing on the roof. The task must tick green as you cross the house's middle. Wrong: it stays open until you come back and land. Then re-run (`./play --tutorial`) and land on the roof normally — it must tick then too.
2. **The gap checkpoint.** Ski, kick, jet across: the task ticks about 2 m after your feet touch the shore plate, not while you are still over the valley. Then deliberately fail the jump: you now smack the shore's wall face and drop into the valley — a closed pit. Walk east along the valley floor as far as you can: you must be stopped by that wall, and the gap task must stay open. `K` still puts you back on the house roof.
3. **Key setup appears.** After the three view steps (X, Z, Z) the CONTROLS panel opens over the first-person view, the mouse cursor is released, and the checklist shows "Set up your keys". Nothing you press moves the player. Wrong: the panel does not appear, or the character walks while you answer.
4. **Keep the recommended keys.** Click "Keep the recommended keys". The panel closes, the terminal prints `[tutorial] keys saved -- config '<yourname>' is now active`, the checklist reads "Part 1 complete". Check `configs/`: six `<yourname>.*.cfg` files, `active.cfg` naming `<yourname>` six times, `<yourname>.player.cfg` carrying `player_uid`, `player_name` and `tutorial_completed = 1`; `default.player.cfg` unchanged (no uid, `tutorial_completed = 0`).
5. **Choose my own keys.** Re-run with `./play --tutorial` (the course restarts; answer the name prompt with something with a space and a capital, e.g. `Tumi Test`). At CONTROLS click "Choose my own keys" and press one key per prompt: the panel names the action, its one-line explanation, the key it currently uses, and "3 / 12"-style progress. Press a key already used by an earlier answer — the panel must say it was taken from that action, and that action must show as unbound when you Backspace back to it. Escape keeps the current key and moves on. Backspace goes back one.
6. **The rest.** After twelve prompts the panel asks about the remaining thirteen. Answer "Set them" once and walk through; on another run answer "Keep the defaults". Both must end the walkthrough and write the config. The written config name must be `tumi-test` (lowercased, space → `-`), and a second run with the same name must produce `tumi-test-2`, not overwrite.
7. **New keys are live immediately.** Right after the panel closes (still in the tutorial, now free play), your new keys must move, jet and fire — no restart. The HUD `keys` element's caps must show the new key names.
8. **Second launch.** `./play` with no args starts free play on the configured map, on *your* config: your name over your capsule, your bindings, no tutorial. `./play --configure` shows `<yourname>` selected in every domain's dropdown.
9. **The uid is hidden but present.** In `./play --configure`, the Player tab must have **no** `player_uid` row; edit any other player field and save; reopen the file in an editor — `player_uid` is still there with the same value. Same in the in-game settings menu (Escape → player section): no uid row, and a Save must not lose it.

## Sequencing

Buildable steps in order; each leaves a green tree.

1. `config`: `FieldDescriptor::hidden` (+ the `player_uid` row), `fieldSchemaJson`, `generatePlayerUid` exported. Tests. Nothing else depends on it yet.
2. Editors skip hidden: `app/config_menu.cpp` field loop, `serve/config_server.cpp`'s two JS render loops. Tests.
3. `app/binding_capture` + test; `feedConfigMenuEvent` rewritten on top of it (its tests unchanged).
4. `app/player_config` + test.
5. `maps/tutorial_source/gen_tutorial.py` `shore_bank`; `maps/BUILD.bazel` unchanged; `world/tutorial_map_test.cc` updated; `physics/tutorial_course_test.cc` invariant (a) restated. This step is independent of 1–4 and may run in parallel.
6. `physics/tutorial_course.hpp`: `phaseAdvanceXMm`, `Phase::k_keys`, the deletions; `tutorial_course_test` extended. Needs 5 (the restated invariant references the new advance x).
7. `app/tutorial_channels.hpp` `keys_configured`, `ui/tutorial_view.hpp` `awaiting_keys`, `app/tutorial_director.cpp` (`phaseComplete`, `advancePhase`, `rebuildView`, the phase table row) + `tutorial_director_test`. Needs 6.
8. `app/key_picker` + test. Needs 3.
9. `app/shell_panels` `drawKeyPickerPanel`; `app/sim_input_gate.hpp` fifth parameter + test. Needs 8.
10. `main.cpp` wiring (all eight points above); the smoke test. Needs 4, 7, 9.
11. `scripts/dependency-graph.sh --check`; the orchestrator lands STATUS / ISSUES / PLAYTEST / KEYS / MAP.

Steps 1–4 and 5 touch disjoint files from each other and from `app/tutorial_*`; 8–9 are disjoint from 6–7. This plan and [PLAN-tutorial-3d-parcours.md](PLAN-tutorial-3d-parcours.md) **cannot** run in parallel: part 2 builds on `phaseAdvanceXMm`, on `Phase::k_keys`'s position in the enum and on the reshaped map generator.

## Out of scope / follow-ups

- **Tutorial boss shotgun** (developer 2026-09-09, moved out of this plan): "boss still does not shoot his shotgun. The behavior changes (he throws the grenades), even takes out the shotgun, but never fires?" — the orchestrator files it as an ISSUES entry, *investigate shotgun tracer visibility in the 2D view*. Facts for whoever picks it up: `k_boss_volley_slots = {4, 3, 2, 1}` fires the shotgun as the **last** of four shots, ≈ 4 s after the boss lands and after a 3 s jet climb each cycle; the shotgun row is 6 `k_chaingun_round` pellets at 833 m/s with a 900 ms cooldown, which in the slice view is a handful of near-invisible dots; `ISSUES.md` already records that a real-`stepWorld` test proves the behind-target branch fires. Suspect presentation, not the script.
- `bind_open_menu` is never asked; if Escape ever needs rebinding from the tutorial, the walkthrough needs a different "keep" answer first.
- The uid is still *also* minted by `loadGameConfigFromDomains` for a launch that never runs the tutorial. Unifying that with the tutorial's mint (and stopping the game writing `default.*.cfg` at all) is the remaining half of ISSUES "No first-launch setup flow".
- Nothing here validates that two actions in the *settings menu* share a key; only the walkthrough enforces uniqueness.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (see the Numbers table; the two developer decisions are named inline).
- [x] No new dependency edge violates MAP.md: every new target lives in `app`, which "depends on everything"; `app:binding_capture` is SDL-only, `app:key_picker`/`app:player_config` add `config` only; no `render`, `ui`, `physics` or `world` edge is added or reversed.
- [x] Simulation invariants hold: `stepWorld` is untouched; the director still runs only between ticks through `GameServer`'s existing API; `phaseAdvanceXMm` is a pure constexpr table; the picker and the config write live entirely on the render/shell thread and reach the sim only through the existing `TutorialAppState` snapshot buffer.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
- Not checked by the planner: nothing was built or run in this session (planner is read-only); the shore-bank change's effect on invariant (a)'s *numeric* outcome is reasoned from the generator's geometry, not measured — step 5 of Sequencing is where the coder confirms it, and the retune allowance of PLAN-tutorial-map (the named knobs at the top of `gen_tutorial.py`) still applies if it does not hold.
