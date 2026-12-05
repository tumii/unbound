# PLAN-spectator-flyto-speed: the spectator fly-to glide reaches 500 km/h

Status: ready
Pair: low
Backlog source: developer, while watching the 12-02 replays (not in a backlog file): "if the person you are tracking dies, the camera goes into a slerp to next target mode that has very limited max move speed and may spend quite some time to move to somebody (especially when watching with >100% speed) => speed of transition shall be limited in acceleration and deceleration, but top speed of the movement shall be much higher (500kph?)"
Concept sources: none (camera tuning is an engineering choice). Developer decisions: top speed 139 m/s (500 km/h), acceleration 60 m/s², time stays wall-clock (no scaling by playback speed).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

When the followed agent dies, the spectator camera flies to the top view and back to the agent when it respawns (`ui::SpectatorCamera::step`, awaiting rules). Each flight is a `ui::FlyTo` glide capped at 60 m/s with 30 m/s² acceleration, so a 1500 m flight takes about 27 s, and a light skiing faster than 60 m/s can never be caught.
Raising the defaults to 139 m/s and 60 m/s² cuts a 1500 m flight to about 13 s and a 500 m flight from about 10.3 s to about 5.9 s. The flight keeps its acceleration and braking ramps, so it does not jump.
The camera tracks `PLAN-advent-*` capture and the replay viewing that finds their scenes both benefit.

## Scope

- In: new defaults `flyto_max_speed_mps` = 139.0 and `flyto_accel_mps2` = 60.0 in `ui::CameraTuning`, `GameConfig`, and `configs/default.game.cfg`.
- Out:
  - the glide's formula (`FlyTo::step`);
  - the turn rate (`flyto_turn_dps` stays 120);
  - the free-fly speeds;
  - scaling the flight by playback speed (the developer chose wall clock);
  - the config field ranges (`spectator_flyto_max_speed_mps` is already 5..300 and `spectator_flyto_accel_mps2` 1..500 in `game_config_fields.cpp:510-513`, so both new values are inside);
  - the awaiting and top-view rules.

## Current state

- `src/unbound/ui/spectator_camera.hpp:64-70`: `struct CameraTuning { fly_speed_mps = 15.0; fly_boost = 4.0; flyto_max_speed_mps = 60.0; flyto_accel_mps2 = 30.0; flyto_turn_dps = 120.0; }`.
- `FlyTo::step` (`spectator_camera.cpp:115-150`):
  - speed = min(previous + accel × dt, `flyto_max_speed_mps`, max(0, v_t) + sqrt(2 × accel × d / 1000));
  - so the brake cap already limits deceleration to `flyto_accel_mps2`.
- `src/unbound/config/game_config.hpp:176-177`: `spectator_flyto_max_speed_mps = 60.0; spectator_flyto_accel_mps2 = 30.0;`.
- `configs/default.game.cfg:23-24`: the same two values.
- `shell/cameras.cpp:229-233` `cameraTuningFrom(config)` copies the config into a `CameraTuning` every frame.
- `src/unbound/config/default_config_files_test.cc` parses every shipped `configs/default.*.cfg` against `GameConfig{}`: every key once, and parse plus serialize is a fixed point. It does not compare the file's values with the header's, so keeping the two equal is this plan's job.
- `spectator_camera_test.cc` uses the tuning only relationally (`tuning.flyto_max_speed_mps / 2.0`, `* 1.5`, the brake formula). No test pins 60 or 30 (`grep -rn "flyto" --include=*_test.cc`).
- The developer's own `configs/tumi.game.cfg` and `configs/tester.game.cfg` are gitignored and hold the old values 60 and 30. A saved field overrides the default, so these files need a hand edit; that edit is in the playtest step, not the coder's.

## Design

Three literal edits; nothing else changes.

- `spectator_camera.hpp` `CameraTuning`: `double flyto_max_speed_mps = 139.0;` and `double flyto_accel_mps2 = 60.0;`.
  - Add a one-line comment above the two fields: "Fly-to glide: about 500 km/h top speed, reached after about 2.3 s (engineering)."
- `game_config.hpp`: `spectator_flyto_max_speed_mps = 139.0;` and `spectator_flyto_accel_mps2 = 60.0;`.
- `configs/default.game.cfg`: `spectator_flyto_max_speed_mps = 139.0` and `spectator_flyto_accel_mps2 = 60.0`.

Flight times these numbers give, recomputed from the formula for a still target (a = 60 m/s², v = 139 m/s):
- reaching v takes v/a = 2.32 s over v²/(2a) = 161 m;
- 500 m: 2 × 161 m of ramps plus 178 m at 139 m/s = 4.63 + 1.28 = 5.9 s;
- 1500 m: 4.63 + 1178/139 = 4.63 + 8.47 = 13.1 s;
- today (a = 30, v = 60), 1500 m: 2 × 2.0 s + (1500 − 120)/60 = 4.0 + 23.0 = 27.0 s.

### Public API sketch

```cpp
// src/unbound/ui/spectator_camera.hpp
/// \brief The live-tunable camera numbers (graphics config `spectator_*`).
struct CameraTuning {
    double fly_speed_mps = 15.0;
    double fly_boost = 4.0;
    // Fly-to glide: about 500 km/h top speed, reached after about 2.3 s (engineering).
    double flyto_max_speed_mps = 139.0;
    double flyto_accel_mps2 = 60.0;
    double flyto_turn_dps = 120.0;
};
```

No function changes.

### Blast radius

- `src/unbound/ui/spectator_camera.hpp` (`//src/unbound/ui:spectator_camera`): rdeps 28.
- `src/unbound/config/game_config.hpp` (`//src/unbound/config:config`): rdeps 116.
  - Both edits change one default each and no layout. The cost is one rebuild of those targets.
- Files: 3 (two headers, one cfg); modules ui and config. About 10 coder turns.

### Derived data

None: no wire, replay, snapshot or kernel data. The gitignored per-player configs keep their saved values (playtest step).

## Acceptance criteria

- `CameraTuning{}` has `flyto_max_speed_mps == 139.0` and `flyto_accel_mps2 == 60.0`; `GameConfig{}` has the same two values in its `spectator_flyto_*` fields; `configs/default.game.cfg` lists the same two values (read in the diff).
- `//src/unbound/config:default_config_files_test` and `//src/unbound/ui:spectator_camera_test` pass unchanged.
- P-REP-31 passes (playtest).

## Test contract

- No new tests: the change is two tuning defaults, and tests must not pin tuning values (GUIDELINES; memory "tests enforce behaviour").
- The existing relational `FlyTo` tests are the contract:
  - speed never exceeds the max;
  - speed never exceeds the brake cap;
  - a target moving at half the max speed is reached;
  - one moving at 1.5× the max is not.
- They must pass with the new defaults.
- If a test fails only because a fixed step budget no longer fits the faster glide, the tester widens that budget and states why in the commit message.
- Do not test: 139, 60, the flight times above.

## Playtest steps

- P-REP-31 Spectator fly-to speed after a death.
  1. In `configs/tumi.game.cfg` set `spectator_flyto_max_speed_mps = 139` and `spectator_flyto_accel_mps2 = 60` (or delete both lines).
  2. Run `./play --replay replays/20261202-203218-ubd_rabbit_hole-client-low.ubreplay`.
  3. Follow a player in first person (F7) until it dies. Then play at 100 % and once at 400 %.

  - Correct: after the death the camera glides to the top view and, on respawn, to the player within a few seconds at 100 %. It speeds up and brakes smoothly with no jump or overshoot, and turns no faster than before.
  - Wrong: the glide still crawls (about 60 m/s), or it jumps or overshoots the target.
  - Over-corrected: the camera snaps, or arrives so fast that the start is a visible jerk.

## Sequencing

1. The three edits in one commit: the header defaults and the shipped cfg must agree, and only the diff checks that.

Disjoint from `PLAN-follow-first-person-viewmodel` and from the highlights plan; it can run in parallel with either.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none (the glide formula is unchanged; flight times computed from it).
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
