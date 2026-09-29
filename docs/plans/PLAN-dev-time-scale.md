# PLAN-dev-time-scale: slow down, speed up and stop the local simulation's wall-clock pace

Status: ready
High pair: no
Backlog source: docs/backlog/fix-arms-part-deux.md, the "Enabler" bullet:
> add command to scale the time of a tick. Shall be settable via menu (but is only a development option -> maybe at new rider to the menu for that), We will use this to slow down the game to have a good look at the animations and timing issues. It shall also allow to stop the time. Bind by default on numpad+, numpad- to speed up, slow down a tick. numpad times resets to default, numpad divide stops time. Increments are always 5% of the normal time (so pressing 20x numpad+ means double the speed)

Concept sources: none in `csvs/`. This is a development tool, not a game feature.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

The rest of the draft (arm and backpack proportions, weapon models, stow and equip animations, reload animations, flag reach) becomes four later plans; see "Out of scope / follow-ups". This plan lands first because those plans are judged in slow motion.

## Goal

A developer or playtester can run a local session at 5 % to 400 % of normal speed, or freeze it, from the numpad or the settings menu. The main use is watching arm, weapon, switch and throw animations slowly (developer 2026-09-29: "looking at animations slowly is one of the main points"). A weapon switch takes 150 ms, so at 5 % it spans 3 s, and it must move smoothly across those 3 s instead of stepping 15 times. So this plan also makes every drawn pose advance between sim ticks: the renderer extrapolates each agent's animation timers by the fraction of the current tick that has elapsed. Only presentation and the wall-clock pacing of the local physics loop change. `stepWorld`, the tick length (`k_physics_tick_ns`, 10 ms of sim time) and everything the sim computes stay unchanged, so determinism, replays and the wire format are unaffected (GUIDELINES "Simulation invariants"). The smooth poses also help at normal speed on displays faster than 100 Hz.

## Scope

- In:
  1. A pure leaf `src/unbound/app/time_scale.hpp` (`//src/unbound/app:time_scale`): the `TimeScale` value, its four commands, the menu setter, the wall period of one tick, and the on-screen label.
  2. Four rebindable input bindings, defaults Keypad + / Keypad - / Keypad * / Keypad /, live-applied like every `input` binding.
  3. The local session thread (`runPhysicsThread`) paces each tick by the scale and runs no tick while paused.
  4. Render-side sub-tick interpolation (agents and projectile heads) uses the scaled wall period, so slow motion glides between ticks instead of stepping.
  5. A "development" section at the end of the settings menu: the percentage slider, a paused checkbox and a reset button. It is disabled outside local sessions.
  6. An on-screen label while the scale is not the default, in both backends.
  7. Smooth animation between ticks: a pure `subTickPoseState` advances each drawn agent's animation timers by the elapsed part of the current tick, and every pose and entity-effect call draws at the matching sub-tick time `FrameScene::pose_ns`. So switches, throws, melee swings, reload folds, barrel spins and the arm keyframes glide at any scale.
- Out (non-goals, do not add):
  - Host and joining-client sessions (developer 2026-09-29: local only). In `NetMode::k_host` and `k_client` the keys do nothing and the menu section is disabled. The dedicated server is untouched.
  - Persistence (developer 2026-09-29: session-only). The scale is not a `GameConfig` field. Every launch starts at 100 %, not paused. Only the four bindings are config.
  - Interpolating state that is not an animation timer (health, energy bars, flags' own poses, deployables, projectiles beyond today's head blend). Only the five timers listed under "Smooth poses" and the pose time move between ticks.
  - Scaling sound timing, the render-side fades (chat, announcements, FOV transitions) or the tutorial's shell timers.
  - A single-step key (advance exactly one tick while paused). This is a follow-up.
  - `scene_viewer` and `scene_trace`: unchanged. They do not run `runPhysicsThread`, and `FrameScene`'s new field defaults to today's behaviour.

## Current state

- `src/unbound/app/session.cpp` has three thread mains: `runPhysicsThread` (local, `NetMode::k_local`), `runHostThread` and `runClientThread`. Each paces itself with `next_tick += std::chrono::nanoseconds(k_tick_ns); std::this_thread::sleep_until(next_tick);` at the end of its `while (!stop_token.stop_requested())` loop (`k_tick_ns = 10'000'000`, session.cpp:65). In `runPhysicsThread` the loop starts about line 1284 and ends at the sleep, about line 1608. The only `continue` inside it belongs to the inner snapshot-receive `for` loop, so every iteration reaches the sleep. The local session runs the in-process `GameServer` plus, with `k_simulated_ping_ms = 60`, a predicting `GameClient` over a `LoopbackLink`. That link's latency is counted in loop iterations (`link->advance()`), not wall time, so scaling the loop's period scales everything consistently.
- `main.cpp:780-810` launches the thread by `net.mode`. The buffers are `unbound::SnapshotBuffer<T>` (`src/unbound/sync/snapshot_buffer.hpp`: `publish(T)`, `T read() const`, starts at a default-constructed `T`).
- Callers of `runPhysicsThread`: `main.cpp` and three `std::jthread physics(runPhysicsThread, ...)` sites in `src/unbound/app/session_test.cc` (about lines 921, 959, 1041). `std::jthread` does not honour default arguments, so a new parameter must be passed at every site.
- Sub-tick interpolation: `main.cpp:3019` `scene_input.agent_frac = subTickFraction(now_ns, snapshot_arrival_ns, k_physics_tick_ns)` (`src/unbound/core/interp.hpp`). `renderer3d_impl.cpp:1455` computes the projectile head's `frac` from `s.now_ns - s.snapshot_arrival_ns` over `k_physics_tick_ns`, then `sim_now_ns = s.snapshot_ns + frac * k_physics_tick_ns`. `snapshot_arrival_ns` is stamped in `main.cpp:2424` when a new snapshot tick first appears. `FrameScene` (`src/unbound/render/renderer_api.hpp:179`) carries `now_ns`, `snapshot_ns`, `snapshot_arrival_ns`. `FrameSceneInput` (`src/unbound/app/frame_scene.hpp`) is copied into it by `buildFrameScene`.
- Bindings: `GameConfig::Binding` fields in `src/unbound/config/game_config.hpp` (e.g. `Binding bind_screenshot{"PrintScreen", ""};` at line 354). Descriptors are in `src/unbound/config/game_config_fields.cpp` (e.g. line 381). The shipped values are in `configs/default.input.cfg`, which `//src/unbound/config:default_config_files_test` pins complete. `main.cpp` resolves shell keys into `SDL_Scancode x_keys[2]` (`screenshot_keys`, main.cpp:383/453) and matches them in the SDL event loop with `matchesBinding` (main.cpp:1781). SDL's scancode names for the keypad keys are `Keypad +`, `Keypad -`, `Keypad *`, `Keypad /`. No default binding uses a keypad key today.
- The settings menu (`src/unbound/app/config_menu.hpp/.cpp`, `drawConfigMenu`) is one ImGui window with a `CollapsingHeader` per `ConfigSection`. "New rider" in the draft means a new section here.
- The key picker (`src/unbound/app/key_picker.cpp`, tutorial) asks a fixed list of bindings. The new ones are not added to it.
- HUD top centre: the `score` element at `top 0,8` and `announce` at `top 0,200` (configs/default.hud.cfg).
- No STATUS.md or ISSUES.md entry covers time scaling or pausing.
- Pose time today: both backends pass `tickFromNanos(s.snapshot_ns)` as `now` to every pose and entity-effect call (e.g. `renderer2d_impl.cpp` ~204-229, `renderer3d_impl.cpp` ~479 and the `add*` calls of `render/entity_effects.hpp`). Only positions blend (`FrameSceneInput::agent_frac`, `lerpPoint(prev_position, position, frac)` in `buildFrameScene`). The pose code reads these per-tick timers (grep over `src/unbound/pose` and `render/entity_effects.cpp`): `arm.charge_ns` (counts up while the throw is charged), `arm.cooldown_remaining`, `melee.cooldown_remaining`, `slots.cooldown_remaining[]`, `slots.magazine_reload_remaining[]`; and `now` directly (`slotSwitchProgress` via `slots.switched_at`, `chaingunSpinAngle`, `dashFlashActive`, the hover-mine spin). Each timer changes by exactly one tick per tick while it runs, so advancing it by the elapsed part of the tick matches the next tick's value.

## Design

### Module and dependency changes

- New target `//src/unbound/app:time_scale`: header-only `time_scale.hpp`, no deps, namespace `unbound::app`, plus `time_scale_test` (gtest). A pure leaf, like `:view_cycle`.
- `//src/unbound/app:session` gets a dep on `:time_scale` (the new `runPhysicsThread` parameter names `app::TimeScale`). `main` already depends on `:session`. Add a direct `:time_scale` dep to `main` because it calls the functions.
- `FrameScene` (render `:api`) and `FrameSceneInput` (app `:frame_scene`) get one `std::int64_t tick_wall_ns` field each. The type is plain, so no new edge.
- No change to `physics`, `sync`, `net`, `server`, `config` beyond the four `Binding` fields, and no wire, snapshot or map format change.

### Threads and ownership

- The render (main) thread owns the one `app::TimeScale time_scale` value (initial `{}` = 100 %, not paused). It changes it on key presses and menu edits, and publishes it to a `SnapshotBuffer<app::TimeScale> time_scale_buffer` whenever it changes. The buffer is declared beside the other session buffers in main.cpp and is passed to `runPhysicsThread` only.
- `runPhysicsThread` reads the buffer once per loop iteration, at the top, before the respawn-request handling:
  - Paused: skip the whole iteration body (no respawn, command, chat or tutorial handling, no input consume, no tick, no publish). On the first paused iteration after running, publish an empty loop set to `loop_queue` once, so the jet and attach loops fall silent. Then `next_tick += nanoseconds(k_tick_ns)`, `sleep_until`, `continue`. The loop keeps polling every 10 ms of wall time.
  - Running: the iteration is unchanged, except that the final sleep uses `next_tick += nanoseconds(tickWallPeriodNs(scale, k_tick_ns))`.
  - Whenever the scale read differs from the previous iteration's (`percent` or `paused`), set `next_tick = std::chrono::steady_clock::now()` before this iteration's work. A change of scale never triggers a catch-up burst of queued ticks.
  - A `nullptr` buffer (the tests' call sites) means the default scale: exactly today's behaviour.
- Consequences that stay as they are (write them into the playtest, not code): input presses latched during a pause fire on the first tick after resume (`LatchedInputBuffer` keeps presses until consumed); respawn, map, chat and bot commands wait until resume.
- `runHostThread`, `runClientThread` and `runDedicatedServer` are not touched.

### Key handling (main.cpp)

- Four new resolved key arrays beside `screenshot_keys`, re-resolved in the same `apply_bindings` path: `time_faster_keys`, `time_slower_keys`, `time_reset_keys`, `time_pause_keys`.
- In the SDL event loop, on `SDL_EVENT_KEY_DOWN` with `!event.key.repeat` (one press is one step; holding the key does not repeat), when `net.mode == NetMode::k_local`, no chat input is open, the key picker is not open and the settings menu is not capturing a binding: `time_scale = applyTimeScaleCommand(time_scale, command)` for the matching binding. If the value changed, publish it. The keys work in 2D and 3D, in play, on the map screen and while the settings menu is open (it is not modal to the sim).
- Interpolation: `scene_input.tick_wall_ns = tickWallPeriodNs(time_scale, k_physics_tick_ns)` and `scene_input.agent_frac = subTickFraction(now_ns, snapshot_arrival_ns, scene_input.tick_wall_ns)`. Outside local sessions `time_scale` stays default, so `tick_wall_ns == k_physics_tick_ns`, which is today's value.
- `renderer3d_impl.cpp` projectile `frac`: divide by `s.tick_wall_ns` instead of `k_physics_tick_ns`. The sim-time extrapolation `sim_now_ns = s.snapshot_ns + frac * k_physics_tick_ns` keeps the sim tick length. The 2D backend has no sub-tick projectile blend and does not change.
- Label: while `timeScaleLabel(time_scale)` is non-empty, draw it with `ImGui::GetForegroundDrawList()->AddText`, horizontally centred on the main viewport, its top edge 64 px below the viewport top (below the `score` element at `top 0,8`, above `announce` at `top 0,200`), colour RGBA (255, 191, 64, 255). Draw it after the HUD in both backends. Outside local sessions the label never shows, because the scale cannot leave its default there.

### Settings menu

`drawConfigMenu` gains two parameters: `TimeScale* time_scale` and `bool time_scale_allowed`. After the last `ConfigSection` header it draws `ImGui::CollapsingHeader("development (this session only, not saved)")`, closed by default. Inside:
- The text line `local sessions only` when `!time_scale_allowed`, and every widget below wrapped in `ImGui::BeginDisabled(!time_scale_allowed)`.
- `SliderInt("time scale %", ...)` over [`k_time_scale_min_percent`, `k_time_scale_max_percent`]. Each edit goes through `withTimeScalePercent` (snaps to the 5 % grid), and the pause state is kept.
- `Checkbox("paused", ...)`, mapped to `applyTimeScaleCommand(..., k_toggle_pause)` on change.
- `Button("reset (100 %)")`, mapped to `k_reset`.

main.cpp passes `&time_scale` and `net.mode == NetMode::k_local`, and publishes to the buffer when the value differs from the one before the call.

### Smooth poses

- New pure header `src/unbound/pose/sub_tick.hpp` (target `//src/unbound/pose:sub_tick`, deps `//src/unbound/physics:types`, `//src/unbound/core`): `subTickPoseState(state, ahead)` returns `state` with its five animation timers advanced by `ahead` (see API). Nothing else changes: position, velocity, `switched_at`, health and every other field are copied as they are.
- `FrameSceneInput::pose_frac` (default 0) and `FrameScene::pose_ns`. `buildFrameScene` computes `ahead = llround(pose_frac * k_physics_tick_ns)` ns, sets `pose_ns = snapshot_ns + ahead`, and passes the ego, the follow target and every bot through `subTickPoseState(agent, ahead)` (inside `interpolate_agent`, after the position blend). main.cpp sets `pose_frac = agent_frac` (the scaled fraction); `scene_viewer` leaves it 0, so its pictures are unchanged.
- Both backends: every pose and entity-effect call that today passes `tickFromNanos(s.snapshot_ns)` as its `now` passes `tickFromNanos(s.pose_ns)` instead. Trails, projectile bookkeeping and everything keyed on the snapshot tick keep `snapshot_ns`.
- Why forward: the state is the current tick's, and the next tick's timers are exactly one tick further. Advancing by `frac * tick` therefore reaches the next tick's values as `frac → 1`, and the arrival of the next snapshot (frac back to 0) continues without a jump. Where a phase ends inside the tick (a countdown reaching 0), the clamp holds the end state until the next tick shows what follows. That is a hold of at most one tick, never a jump backward.
- The pose time runs up to one tick ahead of the blended body position (which runs from the previous tick to the current one). At 10 ms of sim time this offset is not visible, including in slow motion (it scales with the sim, not the wall clock).
- **New edge `app -> pose`** (`app:frame_scene -> pose:sub_tick`), added to `scripts/dependency_rules.txt` under a `# PLAN-dev-time-scale` comment. `pose` still never reaches `app` or `render`.

### Numbers

| Constant | Value | Source |
|---|---|---|
| `k_time_scale_step_percent` | 5 | draft: "Increments are always 5% of the normal time" |
| `k_time_scale_default_percent` | 100 | draft: "numpad times resets to default" |
| `k_time_scale_min_percent` | 5 | engineering: the slower key never reaches 0, because stopping is the pause key's job (draft: "numpad divide stops time"). A 0 % scale would be a second, indistinguishable pause. |
| `k_time_scale_max_percent` | 400 | engineering: at 400 % a tick gets 2.5 ms of wall time, about the cost of the local session's server tick plus client prediction on the larger maps. Above that the loop cannot keep up and "faster" would do nothing. |
| label offset / colour | 64 px, (255, 191, 64) | engineering: between the default `score` (top 8) and `announce` (top 200) elements; amber so it is not read as team colour |
| Default bindings | Keypad + / - / * / / | draft |

### Public API sketch

`src/unbound/app/time_scale.hpp`, namespace `unbound::app`:

```cpp
/// \brief The local session's pace: `percent` of normal speed (a multiple of
///   `k_time_scale_step_percent` in [`k_time_scale_min_percent`, `k_time_scale_max_percent`]) and
///   whether time is stopped. The default value is 100 %, not paused. `percent` is kept while
///   paused, so resuming returns to it.
struct TimeScale {
    int percent = 100;
    bool paused = false;
    constexpr bool operator==(TimeScale const&) const = default;
};

inline constexpr int k_time_scale_step_percent = 5;
inline constexpr int k_time_scale_default_percent = 100;
inline constexpr int k_time_scale_min_percent = 5;
inline constexpr int k_time_scale_max_percent = 400;

/// \brief The four key commands: faster, slower, reset to default, toggle pause.
enum class TimeScaleCommand : std::uint8_t { k_faster, k_slower, k_reset, k_toggle_pause };

/// \brief `scale` after `command`.
/// \detail `k_faster`: `percent + k_time_scale_step_percent`, clamped to
///   `k_time_scale_max_percent`. `k_slower`: `percent - k_time_scale_step_percent`, clamped to
///   `k_time_scale_min_percent`. Both keep `paused` as it was (the pace can be set while stopped).
///   `k_reset`: `TimeScale{}` (100 %, not paused), whatever `scale` was. `k_toggle_pause`: `paused`
///   flipped, `percent` unchanged. Pure, constexpr.
/// \pre `scale.percent` is a multiple of `k_time_scale_step_percent` in [`k_time_scale_min_percent`,
///   `k_time_scale_max_percent`] (every value this header produces).
[[nodiscard]] constexpr TimeScale applyTimeScaleCommand(TimeScale scale, TimeScaleCommand command);

/// \brief `scale` with its percentage set from the menu slider: `requested` rounded to the nearest
///   multiple of `k_time_scale_step_percent` (ties cannot occur for an int: 2 rounds down to 0,
///   3 up to 5, 37 down to 35, 38 up to 40, -3 down to -5), then clamped to [`k_time_scale_min_percent`,
///   `k_time_scale_max_percent`]; `paused` unchanged. Any int is accepted, negative included.
///   Pure, constexpr.
[[nodiscard]] constexpr TimeScale withTimeScalePercent(TimeScale scale, int requested);

/// \brief Wall-clock nanoseconds between two ticks at `scale`: `tick_ns * 100 / scale.percent`
///   (integer division, truncating), so `tick_ns` at 100 %, `2 * tick_ns` at 50 %, `tick_ns / 2` at
///   200 %. Ignores `scale.paused` (what a pause does is the caller's: `runPhysicsThread` then
///   runs no tick and polls every `tick_ns`; the renderer's blend simply stays at the last tick).
///   Strictly decreasing in `percent` over the grid for `tick_ns = 10'000'000`. Pure, constexpr.
/// \pre `tick_ns > 0`; `scale.percent` as `applyTimeScaleCommand`.
[[nodiscard]] constexpr std::int64_t tickWallPeriodNs(TimeScale scale, std::int64_t tick_ns);

/// \brief The on-screen label: empty for the default (`TimeScale{}`); `"TIME <p>%"` when running
///   at another percentage (e.g. `"TIME 35%"`); `"TIME PAUSED (<p>%)"` when paused at any
///   percentage, 100 included (e.g. `"TIME PAUSED (100%)"`). `<p>` is `percent` in decimal, no
///   padding. Pure.
[[nodiscard]] std::string timeScaleLabel(TimeScale scale);
```

`src/unbound/app/session.hpp`, the changed declaration (only the new trailing parameter and its Doxygen line are new; the existing Doxygen stays):

```cpp
/// ...existing text...
/// \detail ... `time_scale_buffer` (nullable: `nullptr` runs at the default scale): read once per
///   loop iteration. While `paused`, no tick runs and nothing is consumed or published (the jet
///   and attach loops are silenced once on entering the pause); otherwise one tick runs per
///   `tickWallPeriodNs(scale, 10 ms)` of wall time. A change of scale restarts the pacing from
///   now (no catch-up burst). The simulation itself (`stepWorld`, tick length) is unaffected.
void runPhysicsThread(/* ...every existing parameter unchanged... */,
                      app::TutorialChannels tutorial,
                      SnapshotBuffer<app::TimeScale> const* time_scale_buffer);
```

`src/unbound/render/renderer_api.hpp`, `FrameScene`, and `src/unbound/app/frame_scene.hpp`, `FrameSceneInput`:

```cpp
/// Wall-clock ns one sim tick takes to arrive at the current time scale
/// (`app::tickWallPeriodNs`); the sub-tick blends divide by it. Defaults to the sim tick, so a
/// caller without a time scale (scene_viewer) is unchanged.
std::int64_t tick_wall_ns = k_physics_tick_ns;
```

(`k_physics_tick_ns` is `src/unbound/physics/sim_constants.hpp`; include it directly in both headers if it is not already.)

`buildFrameScene` copies `FrameSceneInput::tick_wall_ns` into `FrameScene::tick_wall_ns` unchanged. `FrameSceneInput::agent_frac`'s comment names `tick_wall_ns` instead of `k_physics_tick_ns`.

`src/unbound/pose/sub_tick.hpp`:

```cpp
/// \brief `state` as it will be drawn `ahead` into the current tick: `arm.charge_ns` grows by
///   `ahead` while it is positive (a charge in progress; zero stays zero);
///   `arm.cooldown_remaining`, `melee.cooldown_remaining`, every `slots.cooldown_remaining[i]` and
///   every `slots.magazine_reload_remaining[i]` shrink by `ahead`, floored at 0 (a zero timer
///   stays zero). Every other field is copied unchanged. `ahead == 0` returns `state` exactly.
///   Presentation only: the simulation never calls it. Pure.
/// \pre `0 <= ahead <= k_physics_tick_ns`.
[[nodiscard]] PlayerState subTickPoseState(PlayerState state, NanosecondI64 ahead);
```

`FrameSceneInput` / `FrameScene` additions:

```cpp
/// How far into the current tick the drawn poses are, as a fraction in [0, 1] (main.cpp: the
/// same scaled fraction as `agent_frac`; 0 for a caller that draws exact ticks, e.g.
/// scene_viewer). `buildFrameScene` turns it into `pose_ns` and advances every agent's animation
/// timers with `subTickPoseState`.
double pose_frac = 0.0;

/// The time every pose and entity-effect call draws at: `snapshot_ns + llround(pose_frac *
/// k_physics_tick_ns)`. Equals `snapshot_ns` when `pose_frac` is 0.
std::int64_t pose_ns = 0;
```

`buildFrameScene` Doxygen addition: "`pose_ns` as documented; the ego, the follow target and every agent are also passed through `subTickPoseState(·, pose_ns - snapshot_ns)` after the position blend."

`src/unbound/config/game_config.hpp`, input domain, after `bind_screenshot`:

```cpp
Binding bind_time_faster{"Keypad +", ""};
Binding bind_time_slower{"Keypad -", ""};
Binding bind_time_reset{"Keypad *", ""};
Binding bind_time_pause{"Keypad /", ""};
```

Each binding gets a descriptor `{"bind_time_faster", ConfigSection::k_input, BindingField{&GameConfig::bind_time_faster}}` (and the same for the other three) in `game_config_fields.cpp`, and a line `bind_time_faster = Keypad +` (etc.) in `configs/default.input.cfg`.

`src/unbound/app/config_menu.hpp`, `drawConfigMenu`: existing parameters, then `TimeScale* time_scale, bool time_scale_allowed`. Doxygen addition: "Draws a closed-by-default `development` section after the config sections: the time-scale slider (through `withTimeScalePercent`), a paused checkbox (`k_toggle_pause`) and a reset button (`k_reset`), all disabled when `!time_scale_allowed`. Writes the edited value into `*time_scale`; the caller publishes a change." `\pre` gains `time_scale != nullptr`.

## Acceptance criteria

1. `//src/unbound/app:time_scale` exists, header-only, no deps; `time_scale_test` passes; `bazel test //...` is green; `scripts/dependency-graph.sh --check` passes; the only rules-file change is the named `app -> pose` edge.
2. `applyTimeScaleCommand`, `withTimeScalePercent`, `tickWallPeriodNs` and `timeScaleLabel` behave as their Doxygen says for every input class in the test contract.
3. From 100 %, 20 presses of `k_faster` give 200 %; from any value, `k_reset` gives `TimeScale{}`; `k_slower` never goes below 5 % and `k_faster` never above 400 %.
4. `stepWorld`, `step`, `k_physics_tick_ns`, the snapshot version and every file under `src/unbound/physics`, `sync`, `net`, `server` are unchanged in the diff.
5. In a local session with the scale paused, the published `SessionView::world_tick` does not advance; after resuming it advances again (the session smoke test).
6. `runPhysicsThread` with `time_scale_buffer == nullptr` behaves exactly as before: every existing `session_test` case passes with `nullptr` added at its call site and no other change.
7. The four bindings exist in the `input` domain with the defaults above, appear in the settings menu's input section and the browser panel's schema, are listed in `configs/default.input.cfg`, and re-resolve live on rebind (same path as `bind_screenshot`).
8. In a `--host` or `--connect` session the four keys change nothing and the development section's widgets are disabled with `local sessions only` shown.
9. `FrameScene::tick_wall_ns` and `FrameSceneInput::tick_wall_ns` default to `k_physics_tick_ns`; `buildFrameScene` copies it; `scene_viewer` output is unchanged.
10. The label appears exactly when the scale is not `TimeScale{}`, in the 2D and the 3D backend, at 1280x720 and 1920x1080, without overlapping the default `score` element.
11. Every launch starts at 100 %, not paused. No config file gains a time-scale value.
12. `subTickPoseState` behaves as documented; with `pose_frac = 0` (scene_viewer) every frame is identical to before the plan.
13. Every pose and entity-effect call in both backends draws at `tickFromNanos(s.pose_ns)`; none still passes `snapshot_ns` as a pose time (reviewer greps the two backends and `entity_effects` callers).
14. At 5 % a weapon switch, a grenade throw's windup and swing, and a melee swing move continuously (no visible 5-per-second stepping) on every suit, in 3D and in 2D.

## Test contract

Tests from the public headers only.

`applyTimeScaleCommand` (`time_scale_test`):
- Classes: each of the four commands from (a) the default, (b) an interior value (e.g. 35 %), (c) the minimum 5 %, (d) the maximum 400 %, each both paused and running.
- Boundaries: `k_slower` at 5 % stays 5 %; `k_faster` at 400 % stays 400 %; `k_faster` at 395 % gives 400 %; `k_slower` at 10 % gives 5 %.
- Relations to assert: faster and slower change `percent` by exactly `k_time_scale_step_percent` inside the range and keep `paused`; `k_reset` returns `TimeScale{}` from every class, paused included; `k_toggle_pause` twice is the identity; `k_toggle_pause` never changes `percent`. From the default, `k_faster` repeated `100 / k_time_scale_step_percent` times gives `2 * k_time_scale_default_percent` (the draft's "20x numpad+ means double").
- Precondition violations (`percent` off the grid or outside the range): undefined; not tested.

`withTimeScalePercent`:
- Classes: an on-grid value inside the range (returned as is), off-grid values (rounded to the nearest multiple of 5: 2 → min after clamping, 3 → 5, 37 → 35, 38 → 40), below the range (0, negative → `k_time_scale_min_percent`), above (401, 1000 → `k_time_scale_max_percent`).
- Relation: `paused` is always unchanged; the result's `percent` is always on the grid and in range.

`tickWallPeriodNs`:
- Classes: 100 % gives `tick_ns`; 50 % gives `2 * tick_ns`; 200 % gives `tick_ns / 2`; 5 % gives `20 * tick_ns`; 400 % gives `tick_ns / 4`; 35 % with `tick_ns = 10'000'000` truncates (assert `== 10'000'000 * 100 / 35`).
- Relations: independent of `paused`; strictly decreasing in `percent` across the grid for `tick_ns = 10'000'000`.
- Precondition violations (`tick_ns <= 0`): undefined; not tested.

`timeScaleLabel`:
- `TimeScale{}` gives the empty string; running at 35 % gives `"TIME 35%"`; running at 400 % gives `"TIME 400%"`; paused at 100 % gives `"TIME PAUSED (100%)"`; paused at 5 % gives `"TIME PAUSED (5%)"`. These strings are the documented contract.

Config (`//src/unbound/config` tests):
- A default `GameConfig` has `bind_time_faster.primary == "Keypad +"` (and the other three likewise, secondary empty). The four keys are in `fieldDescriptors()` with section `k_input`. They round-trip through parse and serialize. `default_config_files_test` stays green with the new lines.

`buildFrameScene` (`frame_scene_test`):
- `tick_wall_ns` is copied unchanged (a non-default value, e.g. `2 * k_physics_tick_ns`); a default-constructed `FrameSceneInput` yields `k_physics_tick_ns`.
- `pose_ns == snapshot_ns` for `pose_frac = 0` and every agent is exactly the position-blended input; for `pose_frac = 0.5`, `pose_ns == snapshot_ns + k_physics_tick_ns / 2` and every agent's timers are `subTickPoseState`'s with that `ahead` (ego, follow target and bots alike).

`subTickPoseState` (`sub_tick_test`, new):
- Classes per timer: running (positive) with `ahead` smaller than it (decreases by exactly `ahead`), running with `ahead` larger (floored at 0), zero (stays 0); `charge_ns` positive grows by `ahead`, zero stays zero. Boundaries `ahead = 0` (identity, whole state equal) and `ahead = k_physics_tick_ns`.
- Relation to the sim: for a state with a running switch, cooldown or charge, `slotSwitchProgress(subTickPoseState(s, a), now + a)` lies between the progress at `now` and at `now + tick`, and `armMotion` progress likewise (monotone in `a`).
- Every field other than the five timers is unchanged (compare a state with every field set to non-default values).
- Precondition violations (`ahead < 0` or above a tick): undefined; not tested.

Smoke scenario (`session_test`, through the entry point the app uses): start `runPhysicsThread` on the flat test map with a `SnapshotBuffer<app::TimeScale>`, default value. Wait 50 ms; publish `{100, true}`; wait 30 ms; read `session_view_buffer.read().world_tick` as A; wait 100 ms; read B; assert `B == A`. Publish `{100, false}`; wait 100 ms; read C; assert `C > B`. Use the file's existing wait-constant style. Assert only equality and ordering, never tick counts per wall time (scheduling jitter).

Do not test: the constant values themselves (5, 100, 400) other than through the relations above, the label's pixel position or colour, the ImGui widgets, key-repeat handling, or real-time tick rates at a given scale.

## Playtest steps

All steps: `./play`, local play (no `--host` or `--connect`), 3D, any map with bots (`bots = 2` in the server config), medium suit, default loadout.

1. **Slow motion.** Press Keypad - 18 times. Correct: the label reads `TIME 10%`; bots, projectiles and your own movement glide slowly and smoothly; a weapon switch (1 then 2) takes about ten times as long and its arms and gun move smoothly the whole way; the same for a grenade throw (hold F, release) and a melee swing (E). Wrong: positions or arm poses jump in 10 steps a second, a pose snaps back at a tick, or the label does not match the speed. Over-corrected: the HUD's own fades (chat, announcements) also slow down.
2. **Pause.** Press Keypad /. Correct: the label reads `TIME PAUSED (10%)`; everything in the world freezes, including thrusters, projectiles and explosions; jet sound stops; the mouse still moves the menu cursor and opens menus. Press Keypad / again: the game resumes at 10 %. Wrong: the world creeps forward, or resuming jumps ahead (catch-up burst).
3. **Presses during a pause.** Pause, press Fire once, resume. Correct: the shot leaves on resume (latched press). This is expected behaviour, not a defect.
4. **Reset and fast.** Press Keypad *: the label disappears and the speed is normal. Press Keypad + 20 times: `TIME 200%`, everything runs twice as fast. Press it 60 more times: it stops at `TIME 400%`. Wrong: the game stutters or catches up in bursts after pressing Keypad * from 400 %.
5. **Menu.** Esc, open "development (this session only, not saved)". Drag the slider to 37: it snaps to 35 and the label reads `TIME 35%`. Tick "paused", then press "reset (100 %)": normal speed, no label.
6. **Not in multiplayer.** `./play --host`: the keys do nothing, no label, and the development section is greyed out with `local sessions only`. The same applies to `--connect`.
7. **Not saved.** Set 50 %, quit, relaunch: normal speed, no label.
8. **Resolutions.** Repeat step 1 at 1280x720 and 1920x1080, in 3D and in the 2D slice view (X): the label is centred near the top and does not cover the score element.

## Sequencing

Each step builds and passes `bazel test //...` on its own.

1. `src/unbound/app/time_scale.hpp` + BUILD target `:time_scale` + `time_scale_test.cc`. Nothing uses it yet.
2. Config: the four `Binding` fields, their descriptors, and the four lines in `configs/default.input.cfg`, plus config test additions. Nothing reads them yet.
3. `FrameScene::tick_wall_ns` + `FrameSceneInput::tick_wall_ns` + the copy in `buildFrameScene` + `frame_scene_test` case; `renderer3d_impl.cpp` projectile `frac` divides by `s.tick_wall_ns`. Behaviour is unchanged because the default equals the old constant.
4. `runPhysicsThread` gains `SnapshotBuffer<app::TimeScale> const* time_scale_buffer` (pause, scaled pacing, restart on change, loop silence); `:session` deps on `:time_scale`; the three `session_test` call sites pass `nullptr`; `main.cpp` passes a buffer that stays at the default. Add the smoke test.
5. `main.cpp`: the `time_scale` value, key arrays and their resolution, the key handling, `tick_wall_ns`/`agent_frac` from the scale, publishing on change, the label; `drawConfigMenu`'s two new parameters and the development section.
6. Smooth poses: `pose/sub_tick.hpp` + `sub_tick_test`; `FrameSceneInput::pose_frac`, `FrameScene::pose_ns`, the timer advance in `buildFrameScene` + tests; the rules-file edge; both backends switch their pose and entity-effect `now` to `pose_ns`; main.cpp sets `pose_frac = agent_frac`. The step is green on its own: with `pose_frac` left 0 anywhere, output is unchanged.

The orchestrator adds the four bindings to `docs/KEYS.md` (rebindable table, after Screenshot) and the playtest steps to `docs/PLAYTEST.md` when the plan lands.

Parallel work: this plan touches `app/` (session, main, config_menu, frame_scene), `config/`, `render/renderer_api.hpp`, the `now` arguments of the pose and entity-effect calls in `renderer2d_impl.cpp`/`renderer3d_impl.cpp`, and adds `pose/sub_tick.hpp`. It lands before the five arm plans (they are judged in its slow motion). Do not run it in parallel with another plan that edits `main.cpp`, `session.cpp` or those renderer call sites.

## Out of scope / follow-ups

The rest of `fix-arms-part-deux.md` is planned in later sessions, in this order (developer 2026-09-29):

1. **PLAN-suit-pack-and-arms** (written): trapezoid thin pack, split nozzles, 200/200/400 arm, slimmer pairs, segments to joint centres.
2. **PLAN-weapon-models** (written): class envelopes fitting their rounds, trigger box, compact chainguns, held grenades and deployables as models.
3. **PLAN-weapon-stow-and-equip** (written): flat stows, hip swings, the heavy rail and mount, hanging idle with a tilting first segment, minimal pair lengths.
4. **PLAN-wrist-laser** (written): wrist box, the arm pointing whenever the laser is on, always on with the large weapon, replicated to every player.
5. **PLAN-reload-and-flag-reach** (written): pistol and shotgun placeholders, flag reach +1 m.

Ideas noticed while planning, not in any plan:
- A single-step key (one tick per press while paused).
- Scaling the explosion-sound look-ahead lead (`k_lookahead_ticks * k_tick_ns`) by the time scale. In slow motion, explosion sounds lead their visuals.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`app:time_scale` is a dep-free leaf; `app:session → app:time_scale` stays inside `app`; the one new package edge `app -> pose` is named and points down the graph).
- [x] Simulation invariants hold: `stepWorld` and the tick length are untouched; only the wall-clock pacing of one session thread changes.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
