# PLAN-advent-19-reshoot: spawn-hold call, VR8 grabs, new offense and defense kills, re-capture

Status: ready
Pair: normal
Backlog source: docs/backlog/advent-19-improve.md:
- slide three: "have the agent spawn and while in the spawn hold, it calls VR8 (capping in 40s), then fade to black … fade to inbound scene";
- slide four: "lose the second clock prompt, but add a first clock for Vex's grab", "use Disc launcher M to kill the Bastion";
- slide five: "use Impaler M for the kill on offense and switch to pistol to kill grabber".

Runway `docs/plans/PLAN-RUNWAY-advent-19.md`, piece 10.
Concept sources: none
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The footage of video 19's second version:
- a capper calling VR8 inside his spawn hold;
- the timed grabs against that 40 s call;
- an offense kill with a Disc Launcher M under the capper's own grab clock;
- a defense sequence with an Impaler M kill, then a pistol kill.

Everything is re-captured after `PLAN-voice-grab-call-words` merges, so the calls speak their time.
The one code change is a scene agent key `hold=<ms>`, which starts an agent inside a spawn hold.

## Scope

- In:
  - `tools/scene_viewer/scene_script.hpp/.cpp`: the `hold=` key;
  - `tools/scene_viewer/scene_runner.cpp` / `.hpp` doc: apply it in `buildSceneSetup`;
  - `tools/capture/advent/19/capper.sh`: VR4 scenes replaced by VR8 scenes, and the spawn call scene;
  - `tools/capture/advent/19/roles.sh`: new `r_offense` and `r_defense`;
  - `tools/capture/advent/19/README.md`;
  - running both scripts.
- Out:
  - `boards.sh` and `r_onflag`: unchanged. They are re-run with the scripts as usual, which does no harm.
  - `lesson.json`: piece 11. Between this merge and piece 11 the old lesson names `c_vr4_*` captures that no longer exist; nobody renders it in between.

## Current state

- `buildSceneSetup` (`tools/scene_viewer/scene_runner.cpp:236`) builds every scripted agent with `makeSpawnState(setup.map, spec.x_mm, spec.y_mm, loadout, spawnHoldFromDelay(0.0))`, so no hold.
  - `spawnHoldFromDelay(s)` (`src/unbound/shell/spawn_hold.hpp`) is `llround(s × 1e9)` ns.
  - The spec's `armor=` and `energy=` are applied there too (`:237`).
- `runSceneReplay` (`tools/scene_replay/scene_replay_run.cpp:211-235`) runs the pre-roll until the match is live. It then stores each setup agent through `host.placeAgent(id, state)`, which is `GameServer::resetAgent`, storing the whole state. So a hold set in `buildSceneSetup` starts counting at recording time 0.
- A spawn-held body is drawn with the spawn shell, in first person too (`render/renderer3d_impl.cpp:1645`, `addSpawnHoldShell`). The body is held in place (`AgentSpawn` doc, `unbound/state/agent.hpp`).
- `--agent` keys are parsed in `scene_script.cpp:428-530`. For example `armor`: 1..100, else `"--agent: invalid armor '<v>'"`.
- `capper.sh`: `vr4_scene NAME AT UNTIL` = `capper_scene` with `--voice 1=VR4@0 --place "1=-273932,-481499,38000,-123.53,0,250@$AT" --do "1:look:-123.53,-4.94@$AT"`.
  - `c_vr4_x3/x2/x15` at 17970/15970/13970, until 19700/17700/15700.
  - Checks `scene19_expect_step c_vr4_x3 1 2700 18900 19100`, and so on.
  - `c_vr4_call` is `vex_ridge` with `--voice 1=VR4@500`, until 3000, checked at 200..1000.
  - Captures at lines 105–111; stills at 112–116.
- Probe `probes/advent-19-10-1/` (BASE 50a713fc4; sanity: today's `r_offense` reproduced grab 1620, kill 2360 +80) measured the following.
  - **Offense (`p_o2`):** Vex calls `VR1` at 0, stands until 3400, is re-placed at his old walking start with 30 km/h and walks. Maul (`weapons=sword;disc_launcher_m,slot=1`) holds fire from 5100.
    - `5020 event flag grabbed 1 1 2`, Vex +900 (300 × 1 × 3: on his clock's zero at 5000);
    - `5150 event death 9 0`, Maul +81;
    - Maul holds `disc_launcher_m`; Vex has no death.
  - **Defense (`p_d2`):** Warden (`weapons=sword;pistol;impaler_m,slot=2`) fires the Impaler M at Maul, then `switch:1` at 1300 and the pistol at Vex.
    - spot `190` +10; `690 event death 2 9` +32; grab `1620` +50; `1820 event death 2 1` +272; `3530 event flag returned 2 1 1` +100;
    - Warden holds `impaler_m` at 700 and `pistol` from 1300.
  - **Spawn (`p_s1`):** Vex at (188640, 216545), 8 m behind F2 along u, yaw −123.53. `500 voice 1 VR8`. z 32000, still from 0 to 3500 (no hold key yet).
  - The `look` action's grammar is `look:<yaw>,<pitch>`.

## Design

### `hold=<ms>` agent key

- `SceneAgentSpec::hold_ms` (`std::optional<int>`), from `--agent hold=<ms>`: an integer 1..10000, else `"--agent: invalid hold '<v>'"`.
- `buildSceneSetup` passes `spawnHoldFromDelay(spec.hold_ms.value_or(0) / 1000.0)` to `makeSpawnState`, for scripted agents only. The ego has no such flag.
- The body then starts held, draws the spawn shell and counts down in the sim like any spawn hold. `runSceneReplay` needs no change, since `placeAgent` stores the state.

```cpp
    /// `hold=<ms>`: 1..10000, the agent starts inside a spawn hold of that length (its body is
    ///   held and drawn with the spawn shell until the hold runs out), else `"--agent: invalid
    ///   hold '<v>'"`. nullopt: no hold. buildSceneSetup applies it through makeSpawnState's
    ///   spawn_hold (spawnHoldFromDelay(ms / 1000)); scene_replay places it after the pre-roll,
    ///   so the hold runs from recording time 0.
    std::optional<int> hold_ms;
```

`buildSceneSetup`'s doc names the `hold=` rule beside `armor=` / `energy=`.

### `capper.sh`

1. The spawn call. It replaces `c_vr4_call`:

   ```bash
   vex_spawn="suit=light,team=2,x=188640,y=216545,yaw=-123.53,pitch=0,hold=6000,name=Vex"
   capper_scene c_vr8_call "$vex_spawn" 6500 --voice 1=VR8@3000
   ```

   - Check: `voice 1 VR8` in the trace at 2800..3200 ms. Reuse the existing `c_vr4_call` voice-time check with the new name and window.
   - Why the call is at 3000: the lesson narrates this segment's main text from 400 ms, which takes about 2 s, before the in-game call is heard.
   - Capture `c_vr8_call 0 6000`. Still `c_vr8_call_4000`, during the call with the shell drawn.
2. The timed grabs. `vr4_scene` becomes `vr8_scene` with `--voice 1=VR8@0`; place and look are unchanged.
   - `c_vr8_x3` place at 37970, until 39700; `c_vr8_x2` 35970 / 37700; `c_vr8_x15` 33970 / 35700.
   - Checks: `scene19_expect_step c_vr8_x3 1 2700 38900 39100`, `c_vr8_x2 1 1800 36900 37100`, `c_vr8_x15 1 1350 34900 35100`. The rule is `grab_timing.hpp`: the zero at 40000 ms, and the grabs 1, 3 and 5 s before it.
   - `scene19_expect_trace c_vr8_x3 "voice 1 VR8"`.
   - Captures: `c_vr8_x3 37970 39620`, `c_vr8_x2 35970 37620`, `c_vr8_x15 33970 35620`. Still `c_vr8_x3_700`.
3. The start-z loop's scene list gets the new names. `c_vr8_call` keeps the z check: Vex stands on the ground at z 32000.

### `roles.sh`

**`r_offense`:**
```bash
VEXSTILL="suit=light,team=2,x=-304006,y=-526883,yaw=-123.53,pitch=0,armor=10,shield=0,name=Vex"
roles_scene r_offense 7000 "$VEXSTILL" "$WARDEN_OFF" \
    "suit=medium,team=2,x=-309821,y=-530227,weapons=sword;disc_launcher_m,slot=1,name=Maul" \
    --armor 5 --shield 0 --voice 1=VR1@0 \
    --place 1=-304006,-526883,32000,-123.53,0,30@3400 --do 1:look:-123.53,0@3400 \
    --do 1:move:f:4000@3400 --do 9:aim_at:0@0 --do 9:fire_hold:1000@5100
```
- Checks:
  - `scene19_expect_trace r_offense "voice 1 VR1"`;
  - `scene19_expect_event_step r_offense 1 "event flag grabbed 1 1 2" grab 900 4920 5120`;
  - `scene19_expect_event_step r_offense 9 "event death 9 0" kill 81 5050 5250`.
- Capture `r_offense r_pov9 4300 6100`. In video ms: the grab at 720 and the kill at 850. Maul's timer box shows "Vex grab 1s" counting to 0 before the grab.
- Stills `r_offense_600` (the clock row, before the grab) and `r_offense_1000` (after the kill).
- Wisp's `VREQ8` goes.

**`r_defense`:**
```bash
WARDEN_DEF="suit=medium,team=1,x=-321723,y=-539136,weapons=sword;pistol;impaler_m,slot=2,name=Warden"
DEF=(--speed 1=30 --do 1:move:f:4000@0 --do 2:aim_at:1@0 --do 2:laser:300@100
    --do 2:aim_at:9@500 --do 2:fire_hold:600@600 --do 2:aim_at:1@1300 --do 2:switch:1@1300
    --do 2:fire_hold:600@1750 --do 2:move:f:2500@2500)
EGO_XY=-307290,-542701 roles_scene r_defense 5000 "$VEX15" "$WARDEN_DEF" \
    "suit=medium,team=2,x=-313979,y=-531071,armor=5,shield=0,name=Maul" "${DEF[@]}"
```
- Checks:
  - `scene19_expect_step r_defense 2 10 90 290`;
  - clear: `"event death 2 9"` +32 at 590..790;
  - grab +50 at 1520..1720;
  - capper: `"event death 2 1"` +272 at 1720..1920;
  - return: `"event flag returned 2 1 1"` +100 at 3430..3630.
- Capture unchanged: `r_defense r_pov2 0 3150`. Stills `r_defense_300`, `r_defense_700` (after the Impaler kill), `r_defense_2000` (after the pistol kill).

`WARDEN_GUN` stays for `r_onflag`, whose scene and checks are unchanged.

### README

- Scenes, checks, captures and stills tables follow the above, and the cast table notes the weapons.
- The header comments of `capper.sh` and `roles.sh` describe the new beats. Remove the Wisp `VREQ8` sentence.

### Blast radius

`bazel query 'rdeps(//..., T)' | wc -l`, from the runway, 2026-12-19:
- `//tools/scene_viewer:scene_script`: 55;
- `//tools/scene_viewer:scene_runner`: 41.

Files: `scene_script.hpp/.cpp`, `scene_runner.cpp/.hpp`, `capper.sh`, `roles.sh`, `README.md`. About 40–60 coder turns, plus the capture runs: two scripts, about 15 captures, needing a display.

### Derived data

- `generated/advent/19/` gains `c_vr8_*`; `c_vr4_*` are no longer made.
- `r_offense` and `r_defense` (replay, trace, steps, mp4) are replaced.
- No kernel, wire or replay format change: the hold is ordinary agent state.

## Acceptance criteria

- `scene_script` parses `hold=` with the range above (`scene_script_test.cc`).
- `buildSceneSetup` gives an agent with `hold=6000` a `spawn_hold_remaining_ns` of 6 s, and one without it 0 (`scene_runner_test.cc` or the existing setup test file).
- `capper.sh` and `roles.sh` run to the end with every check passing. The README records the step files' values:
  - `c_vr8_x3/x2/x15`: 2700/1800/1350;
  - `r_offense`: grab 900, kill 81;
  - `r_defense`: 10/32/50/272/100.
- `ffprobe` lengths of every new or re-made capture are in the README. `c_vr8_call` is at least 6000 ms; `r_offense` at least 1800.
- Art critic, from the stills:
  - `c_vr8_call_4000` shows the first-person spawn shell;
  - `r_offense_600` shows "Vex grab" in Maul's timer box;
  - `r_defense_2000` shows the pistol in Warden's hands.

## Test contract

- `hold=` parse: 1 and 10000 accepted; 0, 10001, -5 and "x" refused with the exact message; repeated `hold=` in one agent: the last wins, as for the other keys. Check what `armor=` does and assert the same behaviour.
- `buildSceneSetup`: hold set, giving `spawnHoldFromDelay(ms / 1000)`; hold absent, giving 0; the ego is never held.
- Do not test the probe's kill times or points; the scripts' checks pin them.

## Playtest steps

None. The checks pin the beats and the art critic judges the stills.

## Sequencing

1. `hold=` key: `scene_script.hpp/.cpp`, `scene_runner.cpp` and its doc. Commit "Scene: hold=<ms> starts an agent inside a spawn hold".
2. `capper.sh`: VR8 scenes and the spawn call. `roles.sh`: new offense and defense, plus README tables. Run both with `ROLES_CHECKS_ONLY=1` for roles and the capper checks, then fix a failing check by reporting it, not by moving times: a failure means the probe's premise broke, so stop and say so in the hand-off. Commit "Advent 19: VR8 spawn call, VR8 grabs, disc offense, impaler and pistol defense".
3. With `PLAN-voice-grab-call-words` merged, run both scripts fully (display) and record the lengths and stills in the README. Commit "Advent 19: second-round captures".

## Open questions

None.

## Out of scope / follow-ups

- An ego `--hold` flag (the ego is never the spawn-call speaker here).
- The defense return is still outside `r_defense`'s window; piece 11 takes the return from `r_onflag`, as piece 7 did.
