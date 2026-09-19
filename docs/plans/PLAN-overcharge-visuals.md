# PLAN-overcharge-visuals: an overcharged suit blinks yellow; the ego's energy bar and arm slot blink with it

Status: ready
High pair: no
Sequence: 10 of 12 from `polishing-and-overcharge.md` (after PLAN-overcharge-state, which defines `isOvercharged` and the 1 s duration).
Backlog source: docs/backlog/polishing-and-overcharge.md ("visualization external: blinking yellow like imminent shield regen, but other color; visualization hud: energy bar and arm slot blining yellow overlay")
Concept sources: csvs/unbound - weapons - public summary.csv "shock~ ... overcharges enemy (prohibits armor's generator to work for short time ...)"; csvs/unbound - hud.csv energy bar / arm slot rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Overcharge must be visible to both sides: the attacker sees the victim's suit blink yellow (the shock landed, push now), and the victim sees why the energy bar is stuck and the arm dead. It reuses the landed shield-regen blink mechanics (same clock, same border) in yellow instead of the shield's blue. Closes ISSUES "Shock-payload leftovers" (a).

## Scope

- In: one pure gate + blink phase + colour in `render`; the suit border/shell blink in both backends; a yellow blinking overlay on the HUD `bar stat=energy` and on the arm row of the `weapons` element; removal of the " OC" text suffix.
- Out: a sound, particles/arcs, a first-person screen effect, deployables (they cannot be overcharged), colour-override support (PLAN backlog `add-advanced-customizable-color-handling`).

## Current state

- Shield-regen blink: `render/shield_regen.hpp` `shieldRegenerating(state)`; phase `(timestamp / k_shield_blink_half_period_ns) % 2 == 0` with `k_shield_blink_half_period_ns = 150 ms` (`render/visuals.hpp` L346); drawn as the capsule border in 2D (`render/renderer.cpp` L1343-1347 `drawPlayer`) and the shell in 3D (`render/suit_render.hpp/.cpp`, L65-67 doc); HUD `drawShieldRegenPulse` (`render/hud.cpp` L286-300, colour `IM_COL32(160, 230, 255, 220)`, 2 px rect outset 2 px).
- HUD: `render/hud_bar_values.cpp` L122 " OC" suffix (+ doc in the `.hpp` L32); arm row drawn in `render/hud.cpp` L~509-600.
- `physics/state.hpp` `isOvercharged` (previous plan); remote agents carry `overcharge_remaining_ns` in snapshots, so remote suits can blink with no wire change.

## Design

Module: `render` only (`:visuals`, `:hud`, `:backend_2d`, `:common` `suit_render`). No new edge.

- New leaf `render/overcharge_visual.hpp` (pure, deps `physics:types`): `overchargeBlinkOn(state)` = `isOvercharged(state) && (toNanos(state.timestamp) / k_shield_blink_half_period_ns) % 2 == 1` — the OPPOSITE half-period of the shield blink, so a suit that is both regenerating shield and overcharged alternates blue/yellow instead of fighting for the same frames. `k_overcharge_color` = RGB (255, 210, 40) (engineering: a yellow clear of the grenade orange and the team hues; art critic judges).
- Suit: where the shield border/shell is drawn, an additional pass draws the same border/shell geometry in `k_overcharge_color` when `overchargeBlinkOn(state)`; it draws regardless of shield amount (a suit with 0 shield still blinks yellow). 3D alpha = the shield shell's alpha.
- HUD: `drawOverchargePulse(draw_list, snap, origin, size)` beside `drawShieldRegenPulse`: when `overchargeBlinkOn(snap)`, a filled rect over the element in `k_overcharge_color` at alpha 90/255 plus the 2 px outline at 220/255. Called for the energy bar and for the arm row's rect inside the `weapons` element (and the standalone `bar stat=arm` if present in the layout). The " OC" suffix and its doc are removed.

### Public API sketch

```cpp
// render/overcharge_visual.hpp
/// \brief The overcharge indicator colour (suit blink and HUD overlay), RGB 0-255.
inline constexpr std::array<std::uint8_t, 3> k_overcharge_color{255, 210, 40};

/// \brief Whether the overcharge indicator is lit for `state` right now: `isOvercharged(state)`
///   and `state.timestamp` falls in an ODD half-period of `k_shield_blink_half_period_ns` (the
///   shield-regen blink lights the even ones). Deterministic from the sim clock; false whenever
///   the agent is not overcharged.
[[nodiscard]] bool overchargeBlinkOn(unbound::PlayerState const& state);
```

## Acceptance criteria

- An overcharged agent (ego or remote) shows the yellow border (2D) / shell (3D) in alternating 150 ms windows for exactly the overcharged ticks; nothing yellow otherwise.
- Ego overcharged: energy bar and arm row show the overlay in the same windows; the energy text has no " OC".
- Shield regenerating and overcharged together: blue and yellow never light on the same tick.
- `bazel test //...` green.

## Test contract

- `overchargeBlinkOn`: not overcharged × any timestamp -> false; overcharged × timestamp in even / odd half-period, exactly on the boundary (`n * half_period`), timestamp 0; complementarity: for an agent that is both, `overchargeBlinkOn` and the shield phase are never both true over 100 consecutive ticks.
- `hud_bar_values`: energy label has no " OC" in either state (update the existing test).
- Smoke: scene viewer script — agent 1 dashes (or is shock-grenaded) at t=500 ms; frames at 550/700/850 ms from third person and the ego HUD; art critic confirms the blink and that it reads at 20 m.
- Do not test: RGB values, alpha, pixel outset.

## Playtest steps

1. Dash in third person: the suit's outline flashes yellow for a second; energy bar and arm row flash yellow in step. Wrong: no cue, or only text. Over-corrected: the overlay hides the bar's fill level.
2. Two clients: shock-grenade the other player; from 30 m the yellow blink is unmistakable and distinct from the blue shield blink.

## Sequencing

1. `overcharge_visual.hpp` + test.
2. HUD overlay + suffix removal + test update.
3. 2D border pass; 3D shell pass.
4. Scene + re-shoot.

## Open questions

(none)

## Ready checklist (planner)

- [x] API sketch has `\brief`; no real preconditions.
- [x] Numbers sourced (blink period = landed shield constant; colour/alpha engineering, stated).
- [x] No new dependency edge (`render -> physics:types` exists).
- [x] Simulation untouched; blink keyed on sim time, not wall clock.
- [x] Criteria and tests cover the "In" lines.
- [x] Open questions empty.
- Not checked: how the 3D shell pass is parameterised in `suit_render.cpp` (whether a second coloured pass is one call or needs a colour argument threaded through).
