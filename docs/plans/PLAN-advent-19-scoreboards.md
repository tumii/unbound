# PLAN-advent-19-scoreboards: faux ftdm and rabbit scoreboards for video 19

Status: ready
Pair: normal
Backlog source: docs/backlog/advent-19-scoring.md (runway `docs/plans/PLAN-RUNWAY-advent-19.md`, piece 5)
Concept sources: none (scoring numbers live in code, see the runway's "Facts"; no `guidance/` row or deviation covers them)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Video 19 opens on two scoreboards that look like real matches: an ftdm 5v5 on `ubd_drop`, two thirds through and close, and a rabbit chase on `ubd_rabbit_hole` with the camera on the flag carrier.
Both are `scene_replay` recordings with staged rows, captured offline with the Tab scoreboard held open by the camera track (runway decisions "Capture path" and "Faux scoreboards are staged").
To make the board read true, `--stats` also stages the TAKEN and TOP columns (developer, 2026-12-19). Without them, TAKEN would read 0 next to six deaths.

Draft: "faux ftdm status on drop ... 5v5 bots ... close match, played for 2/3 of its score limit"; "3 bots on rabbit_hole ... following the one carrying the flag".

## Scope

- In:
  - `--stats` accepts 5 or 6 fields, `<k>:<d>:<dmg>:<taken>:<top_mm_s>[:<banked>]`, beside today's 3 or 4. The run stages damage taken and top speed.
  - New `tools/capture/advent/19/`:
    - `scene_lib.sh` (helpers piece 6 reuses);
    - `boards.sh` (two scenes, checks, two captures, stills);
    - `b_ftdm.track.ubd` and `b_rabbit.track.ubd`;
    - `README.md`.
- Out:
  - `lesson.json` (piece 7).
  - The role scenes (piece 6).
  - Making the bots' fire land: probes 5-1 and 5-2 show the fire does not land at these ranges (see Current state). The board is fully staged and does not depend on hits.
  - Any change to the board's columns or draw.

## Current state

- `tools/scene_replay/scene_replay_args.hpp`:
  - `SceneStatsArg{kills, deaths, damage_dealt, optional banked}`.
  - `parseSceneReplayArgs` step 16 parses `--stats <i>=<k>:<d>:<dmg>[:<banked>]`.
  - The parse is in `scene_replay_args.cpp` (the `stats_texts` loop, about line 365). It refuses with `"invalid --stats '<v>'"` when there are fewer than 3 or more than 4 fields, or a field is negative or not decimal.
  - Teamless `k_kills` modes need the 4th field (`"--stats: <mode> needs a banked score"`); other modes refuse it (`"... has no banked score"`). The banked range is checked against `0..score_limit - 1`.
- `tools/scene_replay/scene_replay_run.cpp` (about line 272) builds `PlayerStats{kills, deaths, damage_dealt}`, leaves the other fields 0, and calls `GameHost::stageAgentStats`. The run header's `\detail` says so: "(`PlayerStats{kills, deaths, damage_dealt}`, every other field 0, and `banked`)".
- `PlayerStats` (`unbound/state/stats.hpp`) has `damage_taken` (int64) and `top_speed_mm_s` (int32). `GameServer::stageAgentStats` refuses any negative field and replaces the row whole.
- How the live game treats those two fields afterwards:
  - Later ticks add damage taken on top of the staged value.
  - Top speed is folded as `max(row, |velocity|)` (`rules/stats.cpp:61`), so a staged top survives unless the agent goes faster.
  - Both travel in every stats record (`server/record_feed.cpp:22`).
- The board's columns (`ui/scoreboard_layout.hpp` `visibleScoreboardColumns`):
  - tdm and ffa show K, D, DMG, TAKEN, TOP, SCORE.
  - TOP is drawn as `top_speed_mm_s / 1000` with one decimal, i.e. m/s (`render/hud_common.cpp` `scoreboardStatText`).
  - The board shows no team score or clock; those come from the HUD's `score` and `match_strip` elements. The `video` HUD set has both in the player and spectator layouts (`configs/video.hud.cfg`; `advent_config` copies it).
- Mode rules:
  - ftdm = tdm (`k_lives`, 2 teams) with score limit 50 (`unbound/game/rule_settings.hpp` `k_mode_presets`) and time limit 600 s (`game_mode.hpp` `rulesFor`). A team score is lives left, counting down; a death by an enemy costs the killer's flag multiplier.
  - rabbit = ffa (`k_kills`, teamless), limit 300, time limit 600 s. SCORE is the banked tally; the carrier banks 1 per second.
- The camera track's `scoreboard @<ms> on|off` holds the board open (`shell/camera_track.hpp`). The scoreboard draw is not gated by the capture's clean-picture rule.
- Scene agent index i is agent id i in the replay and in track keys (`scene_replay_run.cpp`, `spawn.agent_id` indexes `script.agents`).
- Capture pattern: `tools/capture/advent/07/scene_lib.sh`.
  - The `scene07_*` helpers: setup, run, expect_trace, capture.
  - Recording ms = scene ms − 10 (`07/SCENES.md` "Time rule").
  - `./play --replay ... --capture DIR --capture-hud H --capture-size WxH --capture-track T --capture-from A --capture-to B`, then `python3 tools/capture/mux.py DIR OUT.mp4`.
  - A capture needs a display.
- Probes, BASE `c525c586e` (5-1) and `569f7cf3b` (5-2), outputs in `probes/advent-19-5-{1,2}/output.txt`, staging as below without the new fields:
  - Sanity passed in both rounds: every tick-0 `score` line equals `scoreWeightsFor` over the staged row (ftdm: 100 per kill + damage/100) or the banked tally (rabbit).
  - ftdm on the crest ring r ≈ 150 m (lines y = ±22 m, x 135–165 m): all ten bots stay on the surface (z 3.1–6.6 m) and none dies in 4 s. No round lands: the discs burst near their firers, the two mortars fly long. No `score` line after tick 0.
  - rabbit: the carrier at (−30, 8) m on the hill (tick-0 z 22.0 m) banks +1 per second (`score 0 165` at block 99 … `168` at 399).
    - Hound at (−42, 12) m stays on the hill (z 14.7–16.5 m) and hits the carrier twice.
    - Fox at (−42, 4) m was placed in the main tunnel (z −2.2 m; the tunnel band is |y| ≤ 5 m). Round 1 put both chasers at x ≈ −50 m, the cross tunnel's column, at z ≈ −2 m. So Fox moves to (−44, 16) m (this plan). That position was not probed; the script's z check below guards it.

## Design

### `--stats` with damage taken and top speed (tools/scene_replay)

- `SceneStatsArg` gains `damage_taken` (int64, default 0) and `top_speed_mm_s` (int64, default 0).
- Parse, per `--stats <v>`:
  - The value splits into fields on ':' as today. With 3 or 4 fields, the meaning is as today and the new members are 0.
  - With 5 or 6 fields:
    - fields 1–3 are kills, deaths and damage dealt;
    - field 4 is damage taken;
    - field 5 is top speed in mm/s;
    - field 6, when present, is the banked score.
  - Any other count is `"invalid --stats '<v>'"`. So is a top speed above 2147483647 (INT32_MAX, the width of `PlayerStats::top_speed_mm_s`).
  - "Has banked" means 4 or 6 fields. The banked rules and messages are unchanged.
- Run: `PlayerStats{kills, deaths, damage_dealt, damage_taken, top_speed_mm_s}`, every other field 0.
- Unit: TOP is mm/s because that is the stored field and the board's resolution (0.1 m/s). `--speed` stays km/h; the two flags stage different things.

### Video 19 scene directory (tools/capture/advent/19)

`scene_lib.sh`: sourced, defines and runs nothing, header comment in the 07 style. Its functions:

- `scene19_setup SCRIPT`:
  - cds to the repo root and sources `tools/capture/advent/config.sh`;
  - sets `scene19_script=SCRIPT`, `scene19_here=tools/capture/advent/19` and `scene19_out=generated/advent/19`;
  - runs `bazel build //tools/scene_replay:scene_replay //src/unbound/app:main` and `advent_config "$scene19_out/config"`.
- `scene19_run NAME ARGS...`: `bazel-bin/tools/scene_replay/scene_replay --out "$scene19_out/NAME.replay.ubd" --digest "$scene19_out/NAME.digest" --trace "$scene19_out/NAME.trace" ARGS...`. The map is in ARGS, since pieces 5 and 6 use three maps.
- `scene19_expect_trace NAME LINE`: as `scene07_expect_trace`. Message: `"SCRIPT: scene NAME: expected 'LINE'"`.
- `scene19_expect_start_z NAME AGENT MIN_MM`: exits 1 unless the z (6th field) of the first `agent AGENT ` line of `NAME.trace` is greater than MIN_MM. Message: `"SCRIPT: scene NAME: agent AGENT starts at z <z>, not above MIN_MM"`.
- `scene19_capture NAME SCENE TRACK FROM TO HUD`: as `scene07_capture` with size fixed at `1536x1080` and config dir `$scene19_out/config`. It writes `$scene19_out/NAME.mp4`.
- `scene19_still NAME MS`: `ffmpeg -y -loglevel error -ss <MS/1000 as s.mmm> -i "$scene19_out/NAME.mp4" -frames:v 1 "$scene19_out/stills/NAME_MS.png"`, after `mkdir -p` of the directory.

`boards.sh`:
- Runs `scene19_setup boards`, the two scenes, all checks, then the captures and stills.
- `BOARDS_CHECKS_ONLY=1` stops after the checks (as 07's `VALLEY_CHECKS_ONLY`).
- `set -euo pipefail`, header comment listing what it writes.

**Scene `b_ftdm`** (map `ubd_drop`, mode `ftdm`, no `--viewer`):

```
--map ubd_drop --mode ftdm --until 4000
--spawn-xy 135000,-22000 --suit light --ego-team 1 --name Ash
--agent "suit=medium,team=1,x=142000,y=-22000,name=Brick"
--agent "suit=heavy,team=1,x=150000,y=-22000,name=Cinder"
--agent "suit=medium,team=1,x=158000,y=-22000,name=Dune"
--agent "suit=light,team=1,x=165000,y=-22000,name=Ember"
--agent "suit=light,team=2,x=135000,y=22000,name=Fjord"
--agent "suit=medium,team=2,x=142000,y=22000,name=Gale"
--agent "suit=heavy,team=2,x=150000,y=22000,name=Haze"
--agent "suit=medium,team=2,x=158000,y=22000,name=Isle"
--agent "suit=light,team=2,x=165000,y=22000,name=Jade"
--team-score 1=18 --team-score 2=16 --clock-left 240
--stats 0=10:5:31200:14800:61300 --stats 1=8:6:26400:19900:44700 --stats 2=7:7:24800:31200:33900
--stats 3=5:7:17300:22600:41200 --stats 4=3:7:11900:15700:57800
--stats 5=9:6:28700:17900:63600 --stats 6=8:6:25100:18800:46100 --stats 7=6:7:21900:30500:31800
--stats 8=5:7:16200:23400:42900 --stats 9=4:7:13800:16100:55400
```

The scene's `--do` actions:
- For i in 0..4, with j = i + 5: `i:aim_lead:j@0`, `i:fire_hold:4000@0`, and agent j the mirror, `j:aim_lead:i@0`, `j:fire_hold:4000@0`.
- Moves: each agent alternates `move:l:1500@0` and `move:r:1500@1500`. Even agents start with `l`, odd ones with `r`. These are exactly probe 5-2's actions.

Why these numbers:
- Lives: team 1 has lost 32 lives (score 18 of 50) and team 2 has lost 34 (16 of 50), about 2/3 of 50, a two-life gap.
- Kills and deaths: team 1's kills sum to 33 and team 2's deaths to 33; team 2's kills to 32 and team 1's deaths to 32. One flag-holder kill costs 2 lives, which explains 33 kills for 34 lives.
- Damage: dealt is roughly 2.8–3.5 k hitpoints per kill and taken roughly 3 k per death for lights, 3.3 k for mediums and 4.4 k for heavies (armor plus shield: 500+500, 1500+500, 3500+500; `guidance/unbound - numbers - armors.csv` "armor [hitpoints]" and "shield [hitpoints]").
- TOP: lights about 55–64 m/s, mediums 41–47, heavies 32–34. These are a look only, not a contract.
- Clock: 4:00 of 10:00 left.

**Scene `b_rabbit`** (map `ubd_rabbit_hole`, mode `rabbit`, `--viewer 0`):

```
--map ubd_rabbit_hole --mode rabbit --until 4000 --clock-left 300 --viewer 0
--spawn-xy -30000,8000 --suit light --ego-team 0 --name Rabbit
--agent "suit=medium,team=0,x=-44000,y=16000,name=Fox"
--agent "suit=light,team=0,x=-42000,y=12000,name=Hound"
--merc-flag 0
--stats 0=7:2:11200:3900:67400:164 --stats 1=5:4:8400:9100:48200:92 --stats 2=3:5:6100:6800:59100:57
--do 0:look:0,0@0 --do 0:move:f:4000@0 --do 0:jet:600@800 --do 0:jet:600@2400
--do 1:aim_lead:0@0 --do 1:fire_hold:4000@0 --do 1:move:f:4000@0
--do 2:aim_lead:0@0 --do 2:fire_hold:4000@0 --do 2:move:f:4000@0
```

**Checks** (before any capture):
- `b_ftdm`: the ten lines `score 0 1312`, `score 1 1064`, `score 2 948`, `score 3 673`, `score 4 419`, `score 5 1187`, `score 6 1051`, `score 7 819`, `score 8 662`, `score 9 538`. Probes 5-1 and 5-2 measured them; the new fields do not enter the score (`scoreFor` reads kills, damage dealt, captures and returns).
- `b_rabbit`: `score 0 164`, `score 1 92`, `score 2 57`, and `scene19_expect_start_z b_rabbit <i> 8000` for i = 0, 1, 2. The hill top is 30 m and the tunnel floors are below 0.
- If Fox's z check fails, move Fox +2000 mm in y (y = 18000, then 20000, at most 24000) until it passes. Write the final y into `boards.sh` and the README. If y 24000 still fails, stop and report.

**Tracks:**
- `b_ftdm.track.ubd`, a fixed eye east of the gap between the lines, looking west (team 2 to the right of frame, team 1 to the left):
  ```
  pose @0 eye 192000,0,14000 at 140000,0,4000 fov 70
  scoreboard @0 on
  ```
- `b_rabbit.track.ubd`, the advent 07 follow camera on the carrier:
  ```
  follow @0 0 eye 0,-7000,3000 at 0,5000,0 fov 70
  scoreboard @0 on
  ```
- Each file starts with a `#` comment naming the scene and the shot.

**Captures** (HUD set `video`, recording ms):
- `b_ftdm`: 500 to 3500.
- `b_rabbit`: 200 to 2700. In probe 5-2 the carrier ran on the hill top through scene 2000 (z 26.5 m at block 199) and was down to z 3.0 m by 4000, so the window ends at 2700.
- Stills: `b_ftdm` at 1500 ms and `b_rabbit` at 1000 ms (video ms of the muxed file).

**README.md** (07 `SCENES.md` style):
- how to run;
- the scene table (map, mode, agents, staging);
- the check lines;
- the tracks;
- the captures with measured raw lengths (ffprobe);
- the stills.

Piece 6 adds its own sections.

### Public API sketch

```cpp
/// \brief One `--stats <i>=<kills>:<deaths>:<damage>[:<banked>]` or
///   `--stats <i>=<kills>:<deaths>:<damage>:<taken>:<top_mm_s>[:<banked>]`.
struct SceneStatsArg {
    std::int64_t kills = 0;
    std::int64_t deaths = 0;
    std::int64_t damage_dealt = 0;
    std::int64_t damage_taken = 0;    ///< the 4th of 5 or 6 fields; 0 with 3 or 4 fields
    std::int64_t top_speed_mm_s = 0;  ///< the 5th of 5 or 6 fields, <= INT32_MAX; 0 with 3 or 4
    std::optional<std::int64_t> banked;  ///< the last field with 4 or 6 fields
    friend bool operator==(SceneStatsArg const&, SceneStatsArg const&) = default;
};
```

`parseSceneReplayArgs`'s `\detail` step 16 becomes:

```
///   16. Each `--stats <v>` in argv order: not `<int>=` followed by 3 to 6 colon-separated
///      decimal integers, each >= 0, the 5th (top speed, mm/s) of 5 or 6 at most 2147483647:
///      `"invalid --stats '<v>'"`. 3 or 4 fields are kills, deaths, damage dealt[, banked]; 5 or 6
///      are kills, deaths, damage dealt, damage taken, top speed[, banked]. The index outside
///      [0, agents.size()): `"--stats: no agent <i>"`; in a teamless k_kills mode
///      (`team_count == 0`, scoring `k_kills`; ffa, rabbit) with 3 or 5 fields: `"--stats:
///      <mode> needs a banked score"`; with 4 or 6 in any other mode: `"--stats: <mode> has no
///      banked score"`; the banked value outside 0..score_limit - 1: `"--stats <v> is outside
///      0..<hi> for <mode>"`.
```

`runSceneReplay`'s staging line in `scene_replay_run.hpp` becomes `(`PlayerStats{kills, deaths, damage_dealt, damage_taken, top_speed_mm_s}`, every other field 0, and `banked`)`.
In "The file", the staged-stats sentence becomes: "a k_stats record at recording time 0 whose row of each staged agent has the staged kills, deaths, damage dealt and damage taken plus whatever tick 0 added, a top speed at least the staged one, and the score `scoreboardScore` gives after tick 0."

The `scene_replay.cpp` usage text, if it lists `--stats`, names both forms.

### Blast radius

- `//tools/scene_replay:scene_replay_args`: 10 dependents. `:scene_replay_run`: 8. No shared header.
- New shell, track and markdown files under `tools/capture/advent/19/` build nothing.
- Size: 4 C++ files (`scene_replay_args.hpp/.cpp`, `scene_replay_run.hpp/.cpp`, possibly `scene_replay.cpp` usage) and 5 new files, 2 modules, about 60–90 coder turns including two captures.

### Derived data

None. There is no wire, record or kernel change: the stats record already carries both fields.
The trace's `score` lines do not change, because damage taken and top speed are not in `scoreFor`.

## Acceptance criteria

- `parseSceneReplayArgs` accepts 3, 4, 5 and 6 `--stats` fields with the meanings above and refuses 2 and 7 with `"invalid --stats '<v>'"` (`scene_replay_args_test.cc`).
- A 5-field `--stats` in tdm and a 6-field one in rabbit stage `damage_taken` and `top_speed_mm_s` into the k_stats record at recording time 0 (`scene_replay_run_test.cc`).
- `tools/capture/advent/19/boards.sh` with `BOARDS_CHECKS_ONLY=1` passes every check listed in Design. The README records the run and the final Fox y.
- `generated/advent/19/b_ftdm.mp4` and `b_rabbit.mp4` exist, 1536×1080. Their raw lengths are in the README.
- The art critic judges the stills `stills/b_ftdm_1500.png` and `stills/b_rabbit_1000.png`. In both, the Tab board is open and readable.
  - `b_ftdm`: a CORE block and a DEEP block of 5 rows with K, D, DMG, TAKEN, TOP and SCORE. No TAKEN cell reads 0. The HUD shows 18 : 16 and about 4:0x on the clock. Bodies of both teams appear behind the board.
  - `b_rabbit`: one teamless block of 3 rows, Rabbit on top with SCORE 165 or 166, and the carrier with the MERC flag in frame.

## Test contract

`parseSceneReplayArgs` `--stats`, per class:
- 3 fields in tdm, 4 in ffa: as today; `damage_taken` and `top_speed_mm_s` are 0.
- 5 fields in tdm (`--mode ftdm` included): all five members set, banked nullopt.
- 6 fields in ffa and in rabbit: all five set and banked set.
- 5 fields in a teamless k_kills mode → `"--stats: <mode> needs a banked score"`. 6 in tdm → `"--stats: <mode> has no banked score"`.
- 2 or 7 fields, an empty field, a negative field → `"invalid --stats '<v>'"`.
- Top speed boundary: 2147483647 is accepted; 2147483648 → `"invalid --stats '<v>'"`. The 4th field (damage taken) has no upper bound beyond int64 parsing.
- The banked range check holds for the 6-field form as for the 4-field form: limit − 1 is accepted, limit is refused.

The run (`runSceneReplay` through the public entry):
- Staged `damage_taken` appears in the agent's k_stats row at recording time 0, plus whatever tick 0 added (≥ the staged value).
- Staged `top_speed_mm_s` appears in the row as at least the staged value in every k_stats record of a short run in which the agent stands still.
- The trace's tick-0 `score` lines equal those of the same run with the 3-field form (the new fields do not move SCORE).

Smoke: `scene_replay_smoke_test.cc` gains a 5-field `--stats` case on a tdm scene that runs to exit 0.

Do not test:
- the staged values of `boards.sh`;
- TOP's m/s drawing;
- the capture files (they need a display; the art critic judges them).

## Playtest steps

None. The checks and the art critic's stills cover this plan; the developer judges the boards in piece 7's render.

## Sequencing

1. **Bridge:** `SceneStatsArg` members, the parse, the run's `PlayerStats` fields, and the header `\detail` (steps 16, staging, "The file"). Builds alone. Commit "scene_replay: --stats stages damage taken and top speed".
2. **Scene directory:** `tools/capture/advent/19/scene_lib.sh`, `boards.sh`, the two tracks.
   - Run `BOARDS_CHECKS_ONLY=1 tools/capture/advent/19/boards.sh`, applying the Fox rule if needed.
   - Commit "Advent 19: board scenes and checks".
3. **Captures:** the captures and stills (needs a display; run `boards.sh` outside the sandbox), then `README.md` with the measured lengths. Commit "Advent 19: board captures".

Step 1 can run in parallel with any plan outside `tools/scene_replay`. Piece 6 depends on this plan (it reuses `scene_lib.sh`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers. The check scores were measured (probes 5-1 and 5-2) and recomputed by hand: 100 × kills + damage/100.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Placement carries probe results (5-1, 5-2) with passed sanity lines. Fox's moved position is unprobed and guarded by a script check with a stated fallback.
- [x] Playtest: none.
- [x] No scene shot time off 10 ms; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; no shared header.
- [x] No sim change.
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.
