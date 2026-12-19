# PLAN-up-jet-composite: jet + up composite key and level wall rides under composites

Status: ready
Pair: low
Backlog source: docs/backlog/add-input-wizard.md (first of three plans; see "Out of scope / follow-ups")
Concept sources: guidance/unbound - movement.csv rows "up, aka. jump","if jetting: jet upwards, if not: jump"; "down, aka. ski","if jetting: jet downwards, if not: ski"; "only jet","apply force that cancels gravity (used to hover)". No deviation file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The first-start key wizard (PLAN-key-wizard, next) asks "shall your jet button always lift you up?". A yes needs one key that jets and thrusts up without ever jumping, so this plan adds the composite binding `bind_up_jet`.
The draft also asks that a wall ride (ski lock) stays level when the up or down comes from a composite key. Explicit Up/Down keys keep steering it vertically.
Together with the existing `bind_ski_down`, jet+up on one key and ski+down on another gives back the hover ("only jet" row) by pressing both.

## Scope

- In:
  - New `InputAction::k_up_jet` and config binding `bind_up_jet` (input domain, default unbound), resolved like every other binding.
  - Key mapper: `k_up_jet` gives `jet_held` and up thrust, never a jump.
  - Key mapper level rule: while the ego is attached, the up of `k_up_jet` and the down of `k_ski_down` do not reach `thrust_z`.
  - Every list that enumerates the movement composites takes `k_up_jet`/`bind_up_jet`: HUD key levels and labels, tutorial gates, spectator fly keys, `main.cpp` binding resolution, `configs/default.input.cfg`, `docs/KEYS.md`.
- Out:
  - The wizard (PLAN-key-wizard).
  - The slope-jump gate of `k_up_jump_jet` (PLAN-composite-slope-jump).
  - Any physics change: hover and lock behaviour stay as `physics/agent_drive.hpp` defines them.
  - Changing the shipped default layout: `bind_up_jet` ships unbound.

## Current state

- `src/unbound/input/keymap.hpp`: `InputAction` enum (composites `k_ski_down`, `k_up_jump`, `k_up_jump_jet`); `KeyMapper::map` doc (lines 136-209) defines the expansion.
- `src/unbound/input/keymap.cpp:45-65`: `can_jump = ego.has_body && (ego.grounded || ego.attached)`; `up = k_up || k_up_jump || (k_up_jump_jet && !can_jump)`; `down = k_down || k_ski_down`; `jet = k_jet || (k_up_jump_jet && !can_jump)`; `thrust_z = (up ? 1 : 0) - (down && jet_down_enabled ? 1 : 0)`. The dash is a double rise of `jet` (`jet_rising`, line 100).
- `src/unbound/input/bindings.hpp`/`input_sampler.cpp:25-27`: each action's level is read from its own two key slots, so one key bound to two actions drives both.
- `src/unbound/physics/agent_drive.hpp:107-130`: a burning jet with no walk direction and `thrust_z == 0` hovers (`jetHovers`, `hoverJetAccel`: gravity cancelled, velocity braked to zero). Otherwise the jet accelerates along unit `(walk, thrust_z)`.
- `src/unbound/config/game_config.hpp:440-454`: elemental and composite `Binding` fields with a comment that lists the composites; `bind_up_jump_jet{"", ""}`.
- `src/unbound/config/game_config_fields.cpp:663-666`: `BindingField` descriptors, order `bind_jet`, `bind_ski_down`, `bind_up_jump`, `bind_up_jump_jet`. The descriptor table drives parse, serialize, `GET /schema`, the browser input page and the in-game config menu (STATUS "Config").
- `configs/default.input.cfg:15-18`: one line per input field; `src/unbound/config/default_input_keys_test.cc` checks the shipped file against `GameConfig{}` per binding.
- `src/unbound/app/main.cpp:620-633`: `apply_bindings` lambda, one `resolveAction(config.bind_x, action_binding(InputAction::k_x))` per binding.
- `src/unbound/shell/hud_state.hpp:46-48`/`.cpp:70-77`: `hudKeyLevelsFromActionLevels`, lit by effect (`up`, `jump`, `jet` include `k_up_jump_jet`).
- `src/unbound/shell/hud_weapon_keys.hpp:34-43`/`.cpp:46-50`: `hudKeyLabels`, first bound binding per cap, "an elemental before a two-action composite before `bind_up_jump_jet`".
- `src/unbound/shell/tutorial_input.hpp:14-39`: `applyTutorialGates`, `k_up_jump_jet` passes only when `gates.jump && gates.jet`.
- `src/unbound/shell/fly_keys.hpp:16-18`: `k_fly_up_actions` (4 entries, includes `k_up_jump_jet`).
- `docs/KEYS.md:20-35`: the rebindable table with the composites.
- No issue file covers this (`ls docs/issues | grep -i -E 'key|input|jet'` checked).

## Design

Modules: `config` (field + descriptor), `input` (enum + mapper), `shell` (HUD, tutorial, fly lists), `app` (`main.cpp` resolution). No new dependency edge. No sim, wire or threading change: `PlayerInputState` keeps its fields, and the server never sees `InputAction`.

Mapper rule (replaces keymap.cpp:46-52), with `attached = ego.has_body && ego.attached`:

```
up_explicit   = k_up || k_up_jump
up_composite  = k_up_jet || (k_up_jump_jet && !can_jump)
down_explicit = k_down
down_composite= k_ski_down
up   = up_explicit   || (!attached && up_composite)
down = down_explicit || (!attached && down_composite)
jet  = k_jet || k_up_jet || (k_up_jump_jet && !can_jump)
jump, ski: unchanged
```

`k_up_jump_jet && !can_jump` is never true while attached (attached implies `can_jump`), so its part of the rule changes nothing; it is listed so the rule reads as one sentence.
Consequences, all by the existing physics:
- `k_up_jet` + `k_ski_down` (or + `k_down`) held airborne with no move key: `jet_held`, `thrust_z` 0, which is a hover.
- `k_up_jet` held while attached with no move key: also `thrust_z` 0, which is a hover on the wall. With forward held (as `attach_with_ski` requires) it is a level jet along the travel.
- The dash double-tap works on a `k_up_jet` key, because the key feeds `jet`.

Binding order everywhere (descriptor table, `default.input.cfg`, `main.cpp`, KEYS.md, label lists): `bind_up_jet` sits between `bind_up_jump` and `bind_up_jump_jet`.

Tutorial gate: `k_up_jet` passes only when `gates.jump && gates.jet`, like `k_up_jump_jet`; jump opens before jet (`ui/tutorial_view.hpp` `TutorialGates`), so it opens with the jet.

### Public API sketch

```cpp
// src/unbound/input/keymap.hpp, InputAction, between k_up_jump and k_up_jump_jet:
    k_up_jet,

// KeyMapper class doc: the "Elemental expansion" paragraph gains, after the up_jump_jet sentence:
/// `up_jet` is a jet with up: `jet_held` and an up for `thrust_z`, grounded, attached, airborne
///   and without a body alike; it never sets `jump_pressed`.
///   Level attach: while `ego.has_body && ego.attached`, the up of `up_jet` and the down of
///   `ski_down` are dropped: the up counts only `k_up` and `k_up_jump`, the down only `k_down`;
///   `jet_held` and `ski_held` are not affected. Not attached, every source counts as before.
///   `thrust_z` is `+1` for up-only, `-1` for down-only (down only when `jet_down_enabled`), `0`
///   for neither or both.

// src/unbound/config/game_config.hpp, after bind_up_jump (the composite comment lists it:
// "bind_up_jet = jet + up, never a jump"):
    Binding bind_up_jet{"", ""};

// src/unbound/shell/hud_state.hpp, hudKeyLevelsFromActionLevels \detail becomes:
/// `up` = `k_up || k_up_jump || k_up_jet || k_up_jump_jet`; `jump` = `k_jump || k_up_jump ||
///   k_up_jump_jet`; `down` = `k_down || k_ski_down`; `ski` = `k_ski || k_ski_down`; `jet` =
///   `k_jet || k_up_jet || k_up_jump_jet`; (rest unchanged)

// src/unbound/shell/hud_weapon_keys.hpp, hudKeyLabels \detail lists become:
/// `up` = `bind_up`, `bind_up_jump`, `bind_up_jet`, `bind_up_jump_jet`; `jump` = `bind_jump`,
///   `bind_up_jump`, `bind_up_jump_jet`; `down` = `bind_down`, `bind_ski_down`; `ski` =
///   `bind_ski`, `bind_ski_down`; `jet` = `bind_jet`, `bind_up_jet`, `bind_up_jump_jet`;
///   (rest unchanged)

// src/unbound/shell/tutorial_input.hpp, applyTutorialGates \detail: "k_up_jet and
//   k_up_jump_jet need BOTH jump and jet".

// src/unbound/shell/fly_keys.hpp:
inline constexpr std::array<InputAction, 5> k_fly_up_actions{
    InputAction::k_up, InputAction::k_jump, InputAction::k_up_jump, InputAction::k_up_jet,
    InputAction::k_up_jump_jet};
```

`game_config_fields.cpp`: `{"bind_up_jet", ConfigSection::k_input, BindingField{&GameConfig::bind_up_jet}},` between `bind_up_jump` and `bind_up_jump_jet`.
`configs/default.input.cfg`: a line `bind_up_jet = ` between `bind_up_jump` and `bind_up_jump_jet`.
`main.cpp`: `resolveAction(config.bind_up_jet, action_binding(unbound::InputAction::k_up_jet));` between the `bind_up_jump` and `bind_up_jump_jet` lines.
`docs/KEYS.md` table row after "Up + jump (composite)": `| Jet + up (composite; never jumps; while attached its up is dropped so the ride stays level) | bind_up_jet | unbound |`; the "Ski + jet down (composite)" row gains "; while attached its down is dropped".

### Blast radius

| Header | Target | rdeps (of 2048) |
|---|---|---|
| `config/game_config.hpp` | `//src/unbound/config:config` | 144 |
| `input/keymap.hpp` | `//src/unbound/input:keymap` | 71 |
| `shell/hud_state.hpp` | `//src/unbound/shell:hud_state` | 31 |
| `shell/hud_weapon_keys.hpp` | `//src/unbound/shell:hud_weapon_keys` | 21 |
| `shell/tutorial_input.hpp` | `//src/unbound/shell:tutorial_input` | 18 |
| `shell/fly_keys.hpp` | `//src/unbound/shell:fly_keys` | 16 |

`game_config.hpp` is the widest. Its one-field edit is step 1 on its own, together with the descriptor and the shipped file, so that step builds and tests green alone.
Size: 14 files in 4 modules, which is over the size guide. Every edit outside `keymap.cpp` is one to three lines that add an entry to an existing list, so the plan stays whole; splitting it would leave a binding that resolves to nothing between plans. Expect about 40 to 60 coder turns.

### Derived data

None. No sim change, so the kernel hash, snapshot version and STATUS version block stay. No map, layout or table depends on the binding list.

## Acceptance criteria

1. `InputAction::k_up_jet` exists between `k_up_jump` and `k_up_jump_jet`; `GameConfig::bind_up_jet` defaults to `{"", ""}` and has a `BindingField` descriptor in the input domain.
2. `configs/default.input.cfg` carries `bind_up_jet = ` and `//src/unbound/config:default_input_keys_test` passes with `bind_up_jet` in its table.
3. `KeyMapper::map` follows the Design rule. Per ego class (no body, grounded, airborne, attached), `k_up_jet` alone gives `jet_held == true` and `jump_pressed == false`. `thrust_z` is +1 except attached, where it is 0.
4. Attached: `k_ski_down` + `k_jet` gives `thrust_z` 0 with `ski_held`; `k_down` + `k_jet` gives -1; `k_up` + `k_up_jet` gives +1. Not attached, `k_ski_down` + `k_jet` gives -1 (unchanged).
5. Airborne, `k_up_jet` + `k_ski_down` with `jet_down_enabled` gives `jet_held`, `ski_held`, `thrust_z` 0. With `jet_down_enabled == false` it gives +1.
6. `main.cpp` resolves `bind_up_jet` to `k_up_jet` (reviewer reads the diff).
7. HUD levels, HUD labels, tutorial gates and fly-up list follow the API sketch.
8. `docs/KEYS.md` lists `bind_up_jet` and the level rule as in Design.
9. `tools/run_tests.sh` and `tools/merge_gate.sh --config=quiet` pass.

## Test contract

- `KeyMapper::map` (`//src/unbound/input:keymap_test`):
  - Classes for the ego: no body; body grounded; body airborne; body attached (`attached` true, `grounded` either).
  - `k_up_jet` alone in each class: `jet_held` true, `jump_pressed` false on the press frame and after it, `thrust_z` +1 except in the attached class (0).
  - Level rule, attached class: `k_ski_down`+`k_jet` gives 0, and `ski_held` true. `k_down`+`k_jet` gives -1. `k_up`+`k_up_jet` gives +1. `k_up_jump` gives `jump_pressed` and +1 (unchanged). `k_up_jet`+`k_ski_down` gives 0.
  - Same combinations not attached (grounded and airborne): `k_ski_down`+`k_jet` gives -1, `k_up_jet`+`k_ski_down` gives 0, `k_up_jet` gives +1.
  - `jet_down_enabled == false`: `k_up_jet`+`k_ski_down` airborne gives +1.
  - Dash: two rising edges of `k_up_jet` within `dash_double_tap_window` give `dash_pressed` on the second, the same as two of `k_jet`. Two edges outside the window give none.
  - Attachment flip: the same held levels (`k_up_jet`) on a frame attached and the next frame not attached give 0 then +1. No state carries over.
- `hudKeyLevelsFromActionLevels`: `k_up_jet` alone lights `up` and `jet`, not `jump`.
- `hudKeyLabels`: only `bind_up_jet` bound gives its label on the `up` and `jet` caps and nothing on `jump`. With `bind_up` also bound, `up` shows `bind_up`'s label. With `bind_jet` bound, `jet` shows `bind_jet`'s. With `bind_up_jump` bound, `up` shows `bind_up_jump`'s. With `bind_up_jump_jet` bound too, `up` and `jet` still show `bind_up_jet`'s.
- `applyTutorialGates`: `k_up_jet` passes with `jump && jet`, and is masked when either gate is false. `completed` passes it.
- `k_fly_up_actions` contains `k_up_jet`; `flyInputFromLevels` with `k_up_jet` held gives up +1.
- Config: `bind_up_jet` round-trips through `serializeGameConfigDomain`/`parseGameConfigDomain`; `GameConfig{}.bind_up_jet` is unbound; the shipped `default.input.cfg` agrees with the schema (`default_input_keys_test` table extended).
- Smoke (`//src/unbound/app:keymap_defaults_smoke_test` style, new case): a `GameConfig` from the shipped input file with `bind_up_jet` set to the shipped `bind_jet` value and `bind_jet` unbound. Through `hudKeyLabels`, `hudKeyLevelsFromActionLevels` and `keymapCaps`, the `jet` and `up` caps carry that key and light while `k_up_jet` is held.
- Do not test: the hover's physics (covered by `physics/hover_in_place_smoke_test`), tuning values, internal mapper state.

## Playtest steps

- P-MOV-42 Jet+up key and level wall ride (fresh dir `rm -rf "$TMPDIR/ub-upjet"; ./play --config-dir "$TMPDIR/ub-upjet"`, wizard to the end with the defaults, skip the tutorial). In the browser input tab set `bind_up_jet = Mouse Right`, clear `bind_jet`, set `bind_ski_down = Space`, clear `bind_ski` and `bind_down`. Then local skatepark, 3D first person.
  - Correct: right mouse alone lifts you off the ground and climbs, and never hops. Right mouse + Space with no move key hangs in place in the air. On a steep wall, Space + W locks you on; holding right mouse with W keeps you at the same height along the wall, and A/D still climb or descend.
  - Wrong: right mouse hops on the ground, or right mouse + Space sinks or climbs. Right mouse climbs you up the wall, or Space pulls you down it.
  - Over-corrected: Shift no longer jumps or climbs on the wall.

Supersedes no existing step.

## Sequencing

1. Config: `bind_up_jet` field and composite comment in `game_config.hpp`, descriptor in `game_config_fields.cpp`, line in `configs/default.input.cfg`. Builds and tests alone. The field is unused until step 3.
2. Input: `InputAction::k_up_jet`, the mapper rule and the `KeyMapper` doc. Builds alone: nothing binds the action yet.
3. Shell and app: `hud_state`, `hud_weapon_keys`, `tutorial_input`, `fly_keys` (array size 5), `main.cpp` `resolveAction` line.
4. `docs/KEYS.md`.

Runs in parallel with any plan that does not touch these files. PLAN-key-wizard needs this plan merged first. PLAN-composite-slope-jump also edits `keymap.hpp`/`keymap.cpp`, so it runs after this one.

## Out of scope / follow-ups

- PLAN-key-wizard (next): the first-start key questions that bind `bind_up_jet`.
- PLAN-composite-slope-jump: `k_up_jump_jet` resolves as the airborne case on an uphill slope.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here (mapper logic only).
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit (exception argued above).
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
