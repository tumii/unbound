# PLAN-advent-learn-keys-hud: the key overlay shows the followed agent's keys in a replay

Status: ready
Pair: low
Backlog source: `docs/plans/PLAN-RUNWAY-advent-learn.md` piece L-keys (second half); the developer's brief of 2026-12-10 ("make sure the keys pressed overlay is on and shows the keys").
Concept sources: `guidance/unbound - hud.csv` is not touched; the `keymap` element exists (`render/keycaps.hpp`).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Waits for: `PLAN-advent-learn-keys-data.md` merged (it adds `SessionView::replay_inputs`).

## Goal

In a replay, the `keymap` HUD element (the key caps UP, JUMP, DOWN, SKI, FWD, LEFT, BACK, RIGHT, JET, FIRE, RELOAD, MARK) lights the keys the **followed** agent pressed, in first person, third person and under a capture track. The learning videos need it to show which keys produce each jet manoeuvre. An advent HUD set `keys` carries the element into captures.

## Scope

- In:
  - `HudState::keymap_followed` and the `keymap` gate that reads it;
  - `app::followedReplayKeys`;
  - `hudStateInputFrom` choosing the recorded keys when they exist;
  - the `keys` HUD set in `tools/capture/advent/config.sh`.
- Out:
  - The key caps' look, layout or labels (labels stay the capture config's bindings).
  - A DASH cap.
  - Live spectating, which carries no inputs.
  - Choosing the simplified key scheme for a capture: the scene plans do that in their own config dir.

## Current state

- **Element gate:** `hudElementSceneGateOk` gates `k_keymap` with `aim_hud` (`src/unbound/render/hud.cpp:2588–2592`; doc in `render/hud.hpp:217`). `aim_hud` needs the ego's own body (`render/view_state.hpp:327–331`), so the element never draws in a replay. `gameplay_hud` is `playing && (ego_has_body || follow_active)` (`render/renderer3d_impl.cpp:715–716`); a replay follow sets it.
- **Where the levels come from:** `HudState::keys` comes from the local `ActionLevels` (`shell/frame_assembly.cpp:320`, `hud.keys = hudKeyLevelsFromActionLevels(context.levels)`). `hudStateInputFrom(view, shell)` copies `shell.keys` (`shell/hud_state.cpp:172`), and `buildHudState` copies `input.keys` (`hud_state.cpp:124`).
- **Existing mapping:** `app::hudKeyLevelsFromInput(PlayerInputState)` already maps an input to caps for the scene viewer (`shell/hud_state.hpp:54–62`). Its `fire` is `controls.fire_held` alone.
- **Under a capture track:** the track replaces only the camera after `assembleFrame` (`shell/shell.cpp:820–835`: `camera_override`, `fly_active`, `follow_first_person = false`). The followed agent, `follow_active` and the player HUD layout stay, so `gameplay_hud` holds under `pose`, `follow` and `orbit` keys alike.
- **Followed agent:** `ShellHudInputs::followed` is the spectate follow target (`frame_assembly.cpp:281–299`); in a replay with `--viewer` it is the viewer.
- **Advent HUD sets:** `advent_config` (`tools/capture/advent/config.sh`) writes `killfeed`, `ego` and `spot`. `ego` blanks the player layout's `ping|fps|debug_vectors|keymap|score|announce|voice_menu|chat` and every spectator element but the event log. In `configs/pov.hud.cfg` the keymap is `hud_element_15 = type=keymap name=keys anchor=bottom offset=0,-60 size=414,92 set=auto`.

## Design

- **Modules:** `render` (one field, the gate and its doc), `shell` (`hud_state`), `tools/capture/advent`. No new dependency edge: `hud_state` already takes `SessionView`.
- **Rule:**
  - The element draws when `aim_hud || (gameplay_hud && keymap_followed)`.
  - `keymap_followed` is true exactly while `keys` holds the followed agent's recorded input.
  - So:
    - local play is unchanged (`replay_playback.active` is false);
    - live spectating is unchanged (no `replay_playback`);
    - a replay without inputs, e.g. a k_low playtest file, is unchanged (no entry, so no overlay).
- **FIRE:** lit by `fire_held || intents.fire_pressed`. A scripted `fire@` sets `fire_held` for one tick only. `fire_pressed` comes with the data plan's 150 ms edge hold, so the cap stays visible.
- **The `keys` HUD set:** `keys.hud.cfg` is `ego.hud.cfg` with the player layout's `keymap` line kept: the same sed as `ego` with `keymap` taken out of its list. Big shots in the learning videos capture with `--capture-hud keys`.

### Public API sketch

`src/unbound/render/view_state.hpp`, in `HudState`:

```cpp
/// \brief True while `keys` holds the followed agent's recorded input in a replay
///   (`app::followedReplayKeys`); the `keymap` element then draws under `gameplay_hud` as well as
///   under `aim_hud`. False in every other frame.
bool keymap_followed = false;
```

`aim_hud`'s comment drops `keymap` from its list ("Gates the `line`/`circle`/`text` element types; `keymap` with `keymap_followed`").

`src/unbound/render/hud.hpp`, `hudElementSceneGateOk` doc: `text/line/circle: aim_hud. keymap: aim_hud || (gameplay_hud && keymap_followed).`

`src/unbound/shell/hud_state.hpp`:

```cpp
/// \brief The followed agent's recorded keys in a replay, for the `keymap` element.
/// \detail nullopt when `!view.replay_playback.active`, when `followed` is null, or when no entry
///   of `*view.replay_inputs` has `agent_id == followed->spawn.agent_id`. Otherwise, for the first
///   such entry `e`: `hudKeyLevelsFromInput(e.input)` with `fire` also true when
///   `e.input.intents.fire_pressed`. Pure.
[[nodiscard]] std::optional<HudKeyLevels> followedReplayKeys(SessionView const& view,
                                                             PlayerState const* followed);

// in HudStateInput:
/// True when `keys` came from `followedReplayKeys`; copied to `HudState::keymap_followed`.
bool keymap_followed = false;
```

`hudStateInputFrom` doc and code: with `recorded = followedReplayKeys(view, shell.followed)`, `keys = recorded.value_or(shell.keys)` and `keymap_followed = recorded.has_value()`. `buildHudState` copies `keymap_followed` through like `keys`.

`tools/capture/advent/config.sh` header lists a fourth set: "keys.hud.cfg: as ego, but the player layout keeps keymap (the followed agent's keys in a replay)".

### Blast radius

| header | target | dependents |
|---|---|---|
| `render/view_state.hpp` | `//src/unbound/render:api` | 249 |
| `render/hud.hpp` | in `//src/unbound/render:api`'s tree (doc-only change) | ≤ 249 |
| `shell/hud_state.hpp` | `//src/unbound/shell:hud_state` | 27 |

- `view_state.hpp` is near the root of the tree. Its edit is one defaulted bool plus a comment line, in step 1 alone; nothing existing changes.
- Size: 6 files (`view_state.hpp`, `hud.hpp`, `hud.cpp`, `hud_state.hpp`, `hud_state.cpp`, `config.sh`); three modules; about 35 coder turns.

### Derived data

None. No layout file changes in `configs/`: the default and pov layouts already hold the keymap element. No snapshot, kernel or replay format change.

## Acceptance criteria

- `hudElementSceneGateOk` returns `aim_hud || (gameplay_hud && keymap_followed)` for `k_keymap` and is unchanged for every other type. `hud.hpp` and `view_state.hpp` say so.
- `followedReplayKeys` exists with the contract above. `hudStateInputFrom` uses it for `keys` and `keymap_followed`, and `buildHudState` carries `keymap_followed`.
- `frame_assembly.cpp` and the renderers are not edited: they already copy `HudState` whole into `hud_for_layout`.
- `advent_config DIR` writes `DIR/keys.hud.cfg`. Its `hud_element_15` line equals `pov.hud.cfg`'s keymap line, its other `hud_element_N` and `spectator_element_N` lines equal `ego.hud.cfg`'s, and all 64 + 64 keys are present.
- `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

`hudElementSceneGateOk` (unit, `render`), for `k_keymap`:
- true when `aim_hud` (any `keymap_followed`);
- true when `!aim_hud && gameplay_hud && keymap_followed`;
- false when `!aim_hud && gameplay_hud && !keymap_followed`;
- false when `!aim_hud && !gameplay_hud && keymap_followed`;
- `k_text` with `!aim_hud && gameplay_hud && keymap_followed`: false (the widening is keymap's alone).

`followedReplayKeys` (unit, `shell`):
- **nullopt** with an inactive `replay_playback`, even when an entry matches. Also nullopt with a null `followed`, and with no matching id.
- **A matching entry** gives exactly `hudKeyLevelsFromInput`'s levels for `jet_held`, `thrust_z` +1 / −1 / 0, each `move_*`, `ski_held`, `laser_held`, `jump_pressed` and `reload_pressed`.
- **FIRE** is true for `fire_held` alone, for `fire_pressed` alone and for both; false for neither.
- **Two entries with the same id:** the first wins.

`hudStateInputFrom` (unit, `shell`):
- with a matching replay entry: `keys` are the recorded ones (not `shell.keys`) and `keymap_followed` is true;
- without one: `keys == shell.keys` and `keymap_followed` is false.
- `buildHudState` carries `keymap_followed` to `HudState`.

Smoke (`//tools/scene_replay:` target, beside the data plan's smoke):
- the data plan's scene, published into a `SessionView`;
- `ShellHudInputs::followed` pointing at agent 1's state;
- `hudStateInputFrom` then `buildHudState`;
- check: at 300 ms `keys.jet`, `keys.up` and `keys.move_forward` are lit and `keymap_followed` is set; at 700 ms `keys.jet` is off.

Do not test cap colours, positions or label text.

## Playtest steps

P-REP-64 (keys of a replayed bot):
1. Run this from the repo root:
   ```sh
   bazel build //tools/scene_replay:scene_replay //src/unbound/app:main
   mkdir -p generated/keys_check
   bazel-bin/tools/scene_replay/scene_replay --out generated/keys_check/keys.replay.ubd --mode roam --map katabatic_t2 --ego-team 0 --viewer 0 --until 4000 --do 'jet:1000@500,thrust_z:u:1000@500,move:f:1000@500,move:l:500@1000,jump@2500,fire@3000'
   ./play --replay generated/keys_check/keys.replay.ubd
   ```
2. In first person, then after C in third person, watch the key caps at the bottom centre.
   - **Correct:**
     - JET, UP and FWD light from 0.5 s to 1.5 s, LEFT in addition from 1.0 s to 1.5 s;
     - JUMP flashes briefly at 2.5 s and FIRE at 3.0 s, each readable, about a sixth of a second;
     - nothing is lit otherwise.
   - **Wrong:** no caps at all; caps that follow your own keyboard; caps that stay lit after 1.5 s.
   - **Over-corrected:** caps lit in a live spectator follow, or on a k_low playtest replay where nothing was recorded.
3. Capture check, for the videos:
   ```sh
   source tools/capture/advent/config.sh && advent_config generated/keys_check/config
   ./play --config-dir generated/keys_check/config --replay generated/keys_check/keys.replay.ubd --capture generated/keys_check/cap --capture-hud keys --capture-view third --capture-size 1536x1080
   ```
   Frames around 1.2 s show the lit caps under the third-person view. The caps sit fully inside the 1536 px frame.

## Sequencing

1. `view_state.hpp`: `HudState::keymap_followed` and the `aim_hud` comment line. Builds alone (nothing reads the field yet).
2. `hud.cpp` gate and the `hud.hpp` doc.
3. `hud_state.hpp/.cpp`: `followedReplayKeys`, `HudStateInput::keymap_followed`, `hudStateInputFrom`, `buildHudState`.
4. `config.sh`: the `keys` set and the header comment.

Disjoint from `PLAN-advent-learn-compose.md`. Starts after `PLAN-advent-learn-keys-data.md` merges.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none here).
- [x] Every number has a source (keymap line from `configs/pov.hud.cfg:15`; the 150 ms hold from the data plan).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise; the track-keeps-follow behaviour is cited from `shell.cpp:820–835`.
- [x] P-REP-64 is the next free id (highest in PLAYTEST.md is P-REP-63); no issue ids; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the 249-dependent header is step 1 alone; 6 files.
- [x] Simulation untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
