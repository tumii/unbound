# PLAN-female-body-feed: the shell and the scene viewer set each body's gender

Status: ready
Pair: normal (the shell work is plumbing; the scene batch goes to the art critic after the reviewer, but the coder shapes no look here)
Backlog source: none. The source is the developer's request of 26-12-17, quoted in `docs/plans/PLAN-RUNWAY-female.md` (FB-3d).
Concept sources: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.
Base: branch `feature/female`, with FB-3a, FB-3b and `PLAN-female-body-draw` (FB-3c) merged.

## Goal

Every client draws each player with the body of that player's `player_gender`, and draws bots alternately by agent id.
The scene viewer gets a gender for each scripted agent, so the art critic can judge the female bodies.
This is the step that makes the female body visible in the game.

## Scope

- In:
  - `FrameSceneInput::ego_gender`.
  - `buildFrameScene` fills `RenderAgent::gender` and `FrameScene::ego_gender`.
  - `assembleFrame` sets the ego's gender from `player_gender`, and gives the debug-spectate roster tag a gender.
  - The scene viewer's `--gender` and `--agent gender=` keys.
  - A new scene script, `tools/scene_viewer/scenes/female_a_bodies.sh`.
  - The playtest step `P-REN-149`.
- Out:
  - A gender pick in the first-start wizard and the tutorial name dialog (FB-9).
  - Armour (FB-5 … FB-7).
  - The 2D renderer.

## Current state (branch `feature/female`)

- `src/unbound/shell/frame_scene.hpp`:
  - `FrameSceneInput` holds `ego_has_body`, `ego`, `ego_player`, `ego_effect`, `ego_name`, `bots` and `roster`.
  - `buildFrameScene(input, palette)` resolves each bot against `roster` with `findRosterTag`. A tag gives the name and colours; without a tag the bot gets `botDisplayName` and the bot colours (`frame_scene.cpp` lines 105–122).
- `src/unbound/shell/frame_assembly.cpp` `assembleFrame`:
  - It sets `scene.ego_name = config.player_name` (line 423).
  - In debug spectate with the ego in the world, it appends the ego to `scene.bots` and puts a roster tag for it first in `scene.roster`, holding the agent id, `config.player_name` and the colours (the doc is in `frame_assembly.hpp` around line 326).
- `unbound/state/agent_identity.hpp`:
  - `agentGender(roster, agent_id)` returns the entry's `gender`, or `botGender(agent_id)` when the roster has no entry.
  - `botGender`: an odd id is female.
- `unbound/common/gender.hpp`: `genderFromName(name)` returns `std::optional<Gender>`.
- `src/unbound/app/main.cpp:415` resolves the local identity's gender as `genderFromName(config.player_gender).value_or(Gender::k_male)`.
- Scene viewer:
  - `tools/scene_viewer/scene_script.hpp` declares `SceneAgentSpec`, which `--agent key=value` fills. `agents[0]` is the ego, set by top-level flags such as `--ego-flag` and `--armor`.
  - An unknown `--agent` key fails with `"--agent: unknown key '<k>'"`.
  - `scene_viewer.cpp` line 769 builds the `FrameScene` with `buildFrameScene(scene_input, palette)` and then sets `suit_model`, `mesh_armor` and the other display fields on it.
  - `sceneRoster` puts a tag only on agents that carry a `body=`, `effect=` or `name=` key. A scripted agent without one gets `botGender(id)` from the roster rule. Agent 1, which many scenes script, would turn female (for example `anatomy_a_undersuit.sh`'s light suit).
- The last REN playtest step is `P-REN-148`.

## Design

**Shell.**
- `FrameSceneInput` gains `Gender ego_gender = Gender::k_male;`.
- `buildFrameScene` sets:
  - `scene.ego_gender = input.ego_gender`;
  - each `RenderAgent::gender = agentGender(input.roster, other.spawn.agent_id)`. A tagged agent gets its tag's gender; an untagged one gets `botGender`.
- `assembleFrame` sets `scene.ego_gender = genderFromName(config.player_gender).value_or(k_male)`, the rule of `main.cpp:415`.
- Its debug-spectate tag gets `gender` set to that same value, so the ego keeps its body under F5.
- Replays, spectating and the kill-cam draw from `bots` and `roster`, which carry the recorded identities (FB-1), so they need no change.

**Scene viewer.**
- `SceneAgentSpec` gains `Gender gender = Gender::k_male;`. Every scripted agent is male unless its script says otherwise, whatever its id. This keeps all existing scenes as they are.
- Grammar:
  - `--agent gender=<male|female>` sets the agent's gender.
  - `--gender <male|female>` sets the ego's gender (`agents[0]`). The last occurrence wins.
  - The tokens are `genderFromName`'s. Any other value is the parse error `"--agent: unknown gender '<v>'"` or `"unknown --gender '<v>'"`.
- After `buildFrameScene`, `scene_viewer.cpp` sets `scene.ego_gender = script.agents[0].gender`.
- It then sets each `scene.agents[k].gender` to `script.agents[id].gender`, where `id = agents[k].state.spawn.agent_id`, when `id < script.agents.size()`. Otherwise the agent is male.
- The viewer overrides the gender after the build, not through the roster, so the roster's `botGender` fallback never reaches a scripted agent and the colours and names stay as they are.

**Scene script `female_a_bodies.sh`.**
- It follows `anatomy_a_undersuit.sh`: map `flat`; the medium ego at the centre with `--gender female`; light (`--agent "suit=light,gender=female,y=2500"`) and heavy (`"suit=heavy,gender=female,y=-2500"`); `--weapons sword,none,none,none,none,none`; `--distance 9000`; `--size 1280x720`; `--at 100`.
- It shoots three cameras (`front`, `side`, `back`, with the side shot moving the agents along x as the template does) and two models:
  - `--suit-model mesh --mesh-armor off`, the undersuit;
  - `--suit-model body`, the mannequin.
- Output: `<out>/<camera>_<undersuit|body>_1280x720/`. The default `out` is `/tmp/unbound_sv/female/female_a_bodies`.
- Its header comment states the correct and wrong looks (below), in the template's form.

### Public API sketch

```cpp
// src/unbound/shell/frame_scene.hpp (addition to FrameSceneInput)
/// The body the ego is drawn with (`FrameScene::ego_gender`); the caller resolves it from the
///   local `player_gender`.
Gender ego_gender = Gender::k_male;
// buildFrameScene \detail gains: "`ego_gender` is `input.ego_gender`; each `RenderAgent::gender`
//   is `agentGender(input.roster, agent_id)` (its roster tag's gender, `botGender` without one)."

// src/unbound/shell/frame_assembly.hpp, assembleFrame \detail gains:
//   "`scene.ego_gender` is `genderFromName(config.player_gender)`, `k_male` when that is
//   nullopt; the debug-spectate roster tag carries the same gender."

// tools/scene_viewer/scene_script.hpp (addition to SceneAgentSpec)
/// `gender=<male|female>` (`genderFromName`; else `"--agent: unknown gender '<v>'"`), and for
///   `agents[0]` `--gender <male|female>` (else `"unknown --gender '<v>'"`; the last occurrence
///   wins): the body the agent is drawn with. Default `k_male` for every agent whatever its id
///   (the scene viewer sets `RenderAgent::gender` and `FrameScene::ego_gender` from it after
///   `buildFrameScene`, never through the roster's `botGender`).
Gender gender = Gender::k_male;
```

### Blast radius

| changed header | target | dependents |
|---|---|---|
| `src/unbound/shell/frame_scene.hpp` | `//src/unbound/shell:frame_scene` | 23 (one field added) |
| `src/unbound/shell/frame_assembly.hpp` | `:frame_assembly` | 16 (doc only) |
| `tools/scene_viewer/scene_script.hpp` | `//tools/scene_viewer:scene_script` | 55 (tools only) |

The coder changes 9 files:
- `frame_scene.hpp`, `frame_scene.cpp`;
- `frame_assembly.hpp` (doc), `frame_assembly.cpp`;
- `src/unbound/shell/BUILD.bazel` (the deps `//unbound/common:gender` and `//unbound/state:agent_identity` where they are missing);
- `scene_script.hpp`, `scene_script.cpp`;
- `scene_viewer.cpp`;
- `scenes/female_a_bodies.sh` (new).

That is two modules, shell and tools, and about 40–60 coder turns.

### Derived data

- None for the simulation.
- The scene digests of existing scripts do not change, because every scripted agent is male by default.

## Acceptance criteria

- `buildFrameScene` and `assembleFrame` set the genders as stated.
- `--gender` and `--agent gender=` parse as stated.
- `tools/scene_viewer/scenes/female_a_bodies.sh` exists and runs. The orchestrator's scene batch from it goes to the art critic.
- With no gender key, each existing scene-viewer test passes unedited.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

`frame_scene_test.cc`:
- `ego_gender` equals `input.ego_gender` for both genders. The default input gives `k_male`.
- For each agent in `bots`:
  - a roster tag with `k_female` gives `k_female`;
  - a tag with `k_male` gives `k_male`, also on an odd id;
  - no tag gives `botGender(id)`: test one odd and one even id;
  - names and colours are unchanged by the gender (compare with the same input whose tags differ only in gender).

`frame_assembly_test.cc` (where existing tests drive `assembleFrame` with a config):
- `player_gender` `"female"` gives `scene.ego_gender == k_female`.
- `"male"` gives `k_male`.
- An invalid token (`"x"`) and the empty string give `k_male`.
- In debug spectate, the ego's roster tag carries that gender.

`scene_script_test.cc`:
- `--agent gender=female` and `gender=male` set the spec.
- The default is `k_male` for agents 0, 1 and 2.
- `--gender female` sets `agents[0]`, and the last of two `--gender` flags wins.
- The parse errors are `"--agent: unknown gender 'f'"` and `"unknown --gender 'f'"` (also for an empty value).

Smoke:
- `female_a_bodies.sh` is a manual and art-critic script and is not in a Bazel test.
- The end-to-end check is `scene_viewer_smoke_test`'s existing run, which must still pass, plus one new `scene_script_test` case that parses the script's full argument line for one camera and model.

Must not be tested:
- mesh contents (FB-3b/3c own them);
- screenshots.

## Playtest steps

`P-REN-149` Female bodies in play. Set up `./play --host` on map `flat`, mode tdm, `bots 4`, 3D, 1280x720 then 1920x1080; `suit_model = mesh`, then `body`; `mesh_quality = high`, then `ultra`.
- (1) Set `player_gender = female` in the player config. Pick each suit in turn, in third person, and orbit at 2 m and 5 m.
  - Correct: your suit shows breasts on the chest, a narrower waist, thinner arms and legs, and round glutes and broader hips under the pack. Its height and stance are unchanged.
  - Wrong: your body looks the same as with `player_gender = male`; or a female form floats apart from the body.
- (2) Look at the four bots in each faction (`/bot spawn <team> <count> [l|m|h]` for others).
  - Correct: about half of them are female (the odd agent ids).
- (3) A second client, `./play --connect 127.0.0.1` with `player_gender = male`, watches the host.
  - Correct: it sees the host female and itself male.
  - Then set the joiner to female and reconnect: the host now sees the joiner female.
- (4) Kill a female bot with debris on.
  - Correct: its falling pieces show the breasts and glutes.
- Known and accepted for now:
  - in `mesh` the male chest and pelvis armour sits over the female forms, and the forms show through or under it (MERC, DEEP), until FB-5 and FB-6;
  - CORE's grown skin hides the female forms until FB-7;
  - the left arm crosses the breasts when aiming (runway FB-8);
  - the rest exhaust flames pass through the glute edges.

It supersedes no existing step.

The scene script's header comment gives the art critic's look:
- Correct: on all three suits, breasts on the chest that read clearly from the front and the side; a narrower waist; round glutes, longer below than above, ending just inside the pack's rear face from the side; a slight hip flare from the front; arms and legs visibly slimmer than `anatomy_a_undersuit.sh`'s; the same height. In `body`, the same forms on the mannequin.
- Wrong: a form that floats off the body, a ledge where it joins, a breast that overlaps the arm at rest, or glutes past the pack from the side.

## Sequencing

1. `frame_scene.hpp/.cpp`: the `ego_gender` field and the gender fill; the BUILD deps.
2. `frame_assembly.hpp/.cpp`: the ego's gender and the debug-spectate tag.
3. `scene_script.hpp/.cpp`: the keys.
4. `scene_viewer.cpp`: set the genders after the build.
5. Add `scenes/female_a_bodies.sh`.

Each step builds on its own. This plan comes after FB-3c, and can run beside FB-2.

## Open questions

None.

## Ready checklist (planner)

- [x] Every changed declaration has its Doxygen in the sketch, and `\pre` is unchanged.
- [x] Every rule has a source: `agentGender`, `main.cpp:415`, the runway's binding decisions.
- [x] Current state cited from `frame_scene.hpp/.cpp`, `frame_assembly.hpp/.cpp`, `agent_identity.hpp`, `gender.hpp`, `scene_script.hpp/.cpp` and `scene_viewer.cpp` on `feature/female`.
- [x] Playtest steps are absolute, give exact settings, take the next free ID, and supersede nothing.
- [x] No new package edge: `shell -> state`, `shell -> common` and `tools -> render` already exist.
- [x] Blast radius filled in.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
