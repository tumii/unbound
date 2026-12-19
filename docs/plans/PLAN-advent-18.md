# PLAN-advent-18: video 18 "spawning", scripted scenes and the narrated lesson

Status: ready
Pair: normal
Backlog source: docs/backlog/advent-18-spawning.md
Concept sources: none (video; the game features it shows are merged)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.
Series: `PLAN-RUNWAY-advent-18.md`, piece 7. Needs pieces 1–6 merged (all are).

## Goal

Advent video 18 teaches the spawn funnel. It is a learning video built by `lesson.py`, with six narrated points. Its two captures are live `--ui-capture` runs of scripted games on this machine:
- `s12`: scenes 1 and 2, TDM on `ubd_drop`;
- `s3`: scene 3, CTF on `arx_novena_ta`.

Each run has one listen host, the POV, which is captured. Scripted helper clients join through `--connect`: they place the teammate spawn marker the POV is refused next to, and they hold the roles whose counts the POV sees (developer's decision: scripted clients). Everything runs from one launcher, `tools/capture/advent/18/scenes.sh`.

## Scope

- In: `tools/capture/advent/18/`: `scenes.sh` (configs, launch, checks, copying the captures), five UI scripts, `lesson.json`, `README.md`; the rendered `generated/advent/final/18.mp4`.
- Out:
  - game code: no C++ change. A missing capability found while staging is reported in README "Deviations" and the beat is dropped, not built;
  - an outro or shenanigans;
  - the ad card's and the outro title's narration;
  - spectator delay (dropped from the cards);
  - a bots-ready beat (dropped: ready counts humans only).

## Current state

- UI script: `./play --ui-script FILE` works with local play, `--host` and `--connect` (`src/unbound/app/main.cpp:418-437`). The grammar is in `src/unbound/app/ui_script.hpp`'s header comment. `size W H` declares the script's coordinates and must equal the window size for the funnel's fixed-pixel layout (`tools/capture/ui_script/funnel_demo.uis` is written for 1920x1080). `mark TEXT` prints `[ui-script] mark <ms> TEXT`.
- Live capture: `--ui-capture DIR` (DIR absent or empty) writes `capture.mp4`, `capture.json` (`fps`, `width`, `height`, `frames`, `repeated`, `dropped`, `unread`, `video_ms`, `audio`, `marks[{text, script_ms, video_ms}]`) and exits 1 on a failed capture or a run that ends before its script (`src/unbound/app/live_capture.hpp`; P-SHELL-14/15 in `docs/PLAYTEST.md`). Pacing rounds to the nearest 60 fps slot. A queue drop counts as dropped and as the repeat that fills it.
- Configs: `./play --config-dir DIR` reads every domain from DIR (`app/cli_args.hpp:44-46`). Without an `active.cfg` the `default.*.cfg` files apply. `tools/capture/advent/config.sh` `advent_config DIR` copies the defaults and writes HUD sets. Server keys (`configs/default.server.cfg`): `map_path`, `game_mode`, `warmup_s` (5), `team_count`, `bots`, `bot_team`, `respawn_delay_s` (3), `spawn_reservation_distance_m` (5), `net_port` (7777), `upnp`, `record_replays`. Player name: `player_name` in `player.cfg`.
- Bots: config `bots` places every bot on `bot_team` (`session/session_world.cpp:16-21` `resolveBotTeam`). A bot on another team needs the host's chat command `/bot spawn <team> <count> [l|m|h]` (`docs/KEYS.md:173`). Joiners cannot use it, and the dedicated server has no console (`app/server_main.cpp`). Team 1 is CORE, team 2 is DEEP (`server/chat_commands.hpp:136`). Bots are always flex.
- Auto team: `GameServer::chooseAutoTeam` (`server/game_server.hpp:639-649`) picks the fewest `teamPopulation`; ties go by score, then by an alternating parity.
- Ready: a team passes when more than half of its ladder humans are ready; bots and spectators never count (`docs/status/modes.md`). `/ready`, `\ready` and `!ready` all work (`world/chat_command.hpp` `isChatCommand`). V then W readies in warmup (KEYS.md:57).
- Views: C cycles first person, `third_1` (behind), `third_2` (side −1.0 m, left shoulder), first (`configs/default.game.cfg:4-11`, KEYS.md:34).
- Voice menu: V R opens the role page; on flag, R is "will stay on flag" (`ui/voice_menu.hpp:44`). It does not open in a replay, while spectating, in the kill-cam or death zoom, with a panel or the chat field open; a held body is not excluded.
- Funnel features shown (merged): team hover lights that team's zones, AUTO, loadout step, spawn point and direction, refusal within `spawn_reservation_distance_m` of a teammate's reserved spot, own-team markers and zones only, role counts `(n/size)` (`ui/role_counts.hpp`), the M map screen with EDIT LOADOUTS, the loadout screen.
- Default loadouts (`configs/default.loadouts.cfg`): Clear row 8, Protector row 6, HoF row 3. Weapon names: "Speed Lance", "Pistol", "Disc Launcher S", "Imploder M", "Railgun", "Impact Grenade (Shock)" (`unbound/common/weapon/weapons.hpp`).
- Lesson: `tools/capture/advent/lesson.py 18` needs no `series.json` entry ("NN need not be in its videos", `lesson.py:1461`). Sections default to `generated/advent/18/` in the main checkout and output to `generated/advent/final/18.mp4`. A split capture of 1536x1080 fills the video area 1:1 (`LESSON.md:70`). A segment `file` has no `/`. Narration: `"narration": true`, `say` overrides, `title_say` (`LESSON.md`). A listed body or note line wider than 328 px is refused at load.
- Scene viewer: no stage shows live funnel runs; the captures themselves are the pictures.

## Design

### Launcher `tools/capture/advent/18/scenes.sh`

`scenes.sh [s12|s3|all]` (default `all`), run from the repo root, needs a display and the built client (`bazel build //...` first). For each scene:
1. Writes config dirs under `generated/advent/18/config/<scene>_<client>/` with `advent_config`, then sets keys with `sed` (table below).
2. Removes `generated/advent/18/cap_<scene>/` (its own output) and starts the POV: `./play --config-dir <pov dir> --host --ui-script tools/capture/advent/18/<scene>_pov.uis --ui-capture generated/advent/18/cap_<scene>`.
3. Starts each helper after its delay: `./play --config-dir <dir> --connect 127.0.0.1 --port <port> --ui-script tools/capture/advent/18/<scene>_<name>.uis`.
4. Waits for the POV. Helpers still running 10 s later are killed by their own PIDs. A POV exit other than 0 stops with `scenes: <scene>: capture failed (exit N)`.
5. Checks `cap_<scene>/capture.json`: `width` 1536, `height` 1080, `audio` true, and `repeated + dropped + unread` at most 1 % of `frames`. A failure prints `scenes: <scene>: <key> <value>` and exits 1.
6. Copies `cap_<scene>/capture.mp4` to `generated/advent/18/<scene>.mp4` and prints each mark's `video_ms`.

Client settings (all `window_mode = windowed`, `ui_scale_percent = 100`, `render_mode = 3d`, server `upnp = false`, `record_replays = false`):

| scene | client | name | window | other keys |
|---|---|---|---|---|
| s12 | pov (host) | tumi | 1536x1080 | server: `map_path = ubd_drop`, `game_mode = tdm`, `team_count = 2`, `warmup_s = 5`, `score_limit = 50`, `bots = 3`, `bot_team = 1`, `net_port = 7781`; HUD set `ego` |
| s12 | `a` (+2 s) | Ann | 1280x720 | `max_render_fps = 30`, `vsync = false`, `mesh_quality = low` |
| s3 | pov (host) | tumi | 1536x1080 | server: `map_path = arx_novena_ta`, `game_mode = ctf`, `team_count = 2`, `warmup_s = 600`, `bots = 0`, `net_port = 7782`; HUD set `ego` |
| s3 | `b` (+2 s) | Bob | 1280x720 | as `a` |
| s3 | `c` (+4 s) | Cid | 1280x720 | as `a` |

The fps budget rule: when a scene fails the 1 % check twice in a row, the helpers get `max_render_fps = 15`, and the README says so. The POV keeps its default rendering.

### Staging rules (the coder tunes times and coordinates; these relations are fixed)

**s12, team balance.** Config bots: 3 on CORE. The POV's first lines type `/bot spawn 2 5` (5 DEEP bots). Ann joins CORE explicitly, so the populations are 4 vs 5 and the POV's AUTO lands on CORE by the population rule alone (5 vs 5 after). This uses 8 bots, not the draft's 7, because 7 would tie and fall to the parity. The POV then waits until the command's chat lines have faded; the first lesson segment starts after them.

**s12, Ann.** She does everything before the POV's `auto` mark: CORE, default loadout, a spawn spot on the CORE side, then `/ready` typed in chat. Her spot is placed so that the POV's `refused` click lands 2–4 m from it (inside the 5 m reservation) and the POV's `spot` click lands 6–9 m from it.

**s12, POV beats** (marks in this order, each a lesson cut point):
1. `teams`: hover CORE, then DEEP; each lights its zones.
2. `auto`: click AUTO.
3. `loadout`: hover the loadouts, then pick Clear.
4. `refused`: click beside Ann's marker; the funnel refuses.
5. `spot`: click a valid spot beside it.
6. `drag`: drag toward DEEP's spawn.
7. `views`: C, C (left shoulder, the capsule in view), C back to first person.
8. `release`: click 1 s after the release countdown ends.
9. `ready`: V W; the ready countdown, then live; going live respawns everyone in the hold.
10. `menu`: M, click EDIT LOADOUTS, hover the loadouts, select Protector, rename it "Test" (select all, type), medium suit, weapons Speed Lance, Pistol, Disc Launcher S, Imploder M; arm item first Railgun, then Impact Grenade (Shock); save, select it, Escape.
11. `respawn`: the body respawns in "Test"; the countdown restarts.
12. `end`, then `quit`.

**s3, roles.** Bob and Cid each join CORE, pick a role (Bob CAPPER, Cid DEFENSE), take their default loadout, pick a spot and spawn, all before the POV's `teams` mark. CORE's size is then 2 + 1, so the POV's role step shows CAPPER (1/3), OFFENSE (0/3), DEFENSE (1/3) and ON FLAG (0/3).

**s3, POV beats:**
1. `teams`: hover the teams, click CORE.
2. `roles`: hover the roles (the counts in view), click ON FLAG.
3. `loadout`: pick HoF.
4. `spot`: click a spot near CORE's flag.
5. `voice`: V R R while held in the capsule; the role line appears in chat.
6. `end`, then `quit`.

Helper scripts end in `quit` later than the POV's own `quit`. Everything is in warmup; s3 never goes live (warmup 600 s).

### Lesson `tools/capture/advent/18/lesson.json`

`"logo_from": "merc.effect"` (the logo cycle after 17's `deep.player`), `"kicker": "today we learn about"`, `"title": "spawning"`, `"narration": true`. Points: `["team", "loadout", "spawn", "ready", "loadout menu", "roles"]`.

**Two kinds of viewer** (developer): a skimmer gets the gist from the body, which narration reads; an enthusiast pauses for the note, which is shown and not read. So every segment with a note carries a `say` that reads only the point keyword (where it starts a run) and the body.

All segments are splits; in/out come from the capture's marks:

| seg | file | from mark → to mark | point | body | note | say |
|---|---|---|---|---|---|---|
| 1 | s12.mp4 | teams → loadout | 1 | ["auto joins the smaller team"] | ["or spectate from the start"] | "team. auto joins the smaller team." |
| 2 | s12.mp4 | loadout → refused | 2 | ["define in the menu", "pick with a hotkey in game"] | – | (automatic) |
| 3 | s12.mp4 | refused → views | 3 | ["click a spot, drag a direction"] | ["teammates keep a distance", "kept until you pick again"] | "spawn. click a spot, drag a direction." |
| 4 | s12.mp4 | views → ready | 3 | ["click a spot, drag a direction", "released after the countdown"] | ["held and indestructible"] | "released after the countdown." |
| 5 | s12.mp4 | ready → menu | 4 | ["type {!\\/}ready or press V-W"] | – | "ready. type exclamation mark ready, or press V, then W." |
| 6 | s12.mp4 | menu → end | 5 | ["9 slots, 3 suits"] | ["melee, suit slots, arm slot", "stat differences highlighted"] | "loadout menu. nine slots, three suits." |
| 7 | s3.mp4 | teams → end | 6 | ["cap, offense, defense,", "on flag or flex", "score depends on your role"] | ["announce it with V-R"] | "roles. cap, offense, defense, on flag or flex. score depends on your role." |

- `in_ms` = the from-mark's `video_ms` − 200 and `out_ms` = the to-mark's `video_ms`, from the scene's `capture.json`; the README lists them.
- A segment longer than 20 s gets a `fast` speed mark (`x2`) over its waiting parts, which the README names.
- A body or note line that `lesson.py 18 --dry-run` refuses as too wide is split at its last comma.

`summary_ms`: 6000. Summary rows:

| key | body | say |
|---|---|---|
| "team" | "auto joins the smaller team" | – |
| "loadout" | "define in the menu, pick by hotkey" | – |
| "spawn" | "click, drag, released after the countdown" | – |
| "ready" | "{!\\/}ready or V-W" | "ready: exclamation mark ready, or V W." |
| "loadout menu" | "9 slots, 3 suits" | "loadout menu: nine slots, three suits." |
| "roles" | "pick one, score by it" | – |

### Blast radius

No C++ or BUILD change. New files only, all under `tools/capture/advent/18/`: `scenes.sh`, `s12_pov.uis`, `s12_a.uis`, `s3_pov.uis`, `s3_b.uis`, `s3_c.uis`, `lesson.json`, `README.md`. Eight files. The work is mostly live staging runs (each 1–2 min); about 120 coder turns.

### Derived data

None in the tree. `generated/advent/18/` and `generated/advent/final/18.mp4` are outputs.

## Acceptance criteria

- `tools/capture/advent/18/scenes.sh all` exits 0 on the coder's machine. It leaves `generated/advent/18/s12.mp4` and `s3.mp4`, each with a `capture.json` that passes the launcher's check (1536x1080, audio, at most 1 % repeated + dropped + unread). The README quotes both JSON summaries.
- Every UI script loads (a `./play --ui-script` run reaches `[ui-script] start`), and the POV logs print the marks of "Staging rules" in order.
- `python3 tools/capture/advent/lesson.py 18 --dry-run` exits 0, and `python3 tools/capture/advent/lesson.py 18` writes `generated/advent/final/18.mp4`. The README records its measured length next to `expected_length_ms`.
- The README has: how to run, the scene table with marks and video ms, the in/out of each segment, and "Deviations", which says what moved and why, or "none".
- Stills extracted at each mark's `video_ms` (`ffmpeg -ss`) are in `generated/advent/18/stills/` for the art critic: the refusal at `refused`, Ann's marker beside the POV's at `spot`, the left-shoulder view at `views`, the "Test" loadout at `respawn`, the role counts at `roles`, the chat line at `voice`.

## Test contract

Nothing for the tester: no public C++ or Python function changes. The reviewer reads `scenes.sh` against "Launcher" and the scripts' marks against "Staging rules".

## Playtest steps

- P-ADV-02 Video 18: play `generated/advent/final/18.mp4`.
  - Correct:
    - the title says "today we learn about spawning" in the interview voice;
    - in segment 1, teams light their zones on hover and AUTO lands on CORE;
    - the click beside Ann's marker is refused before the valid one;
    - the left-shoulder view shows the capsule;
    - the ready countdown leads into live play;
    - the loadout editor's picks read "Test", medium, Speed Lance, Pistol, Disc Launcher S, Imploder M, Railgun then Impact Grenade (Shock);
    - the respawn shows the new loadout;
    - the role step reads CAPPER (1/3), DEFENSE (1/3) and ON FLAG goes to (1/3) on the pick;
    - V R R's line appears;
    - every narrated sentence ends before its card's fade;
    - no chat line from the `/bot` command is in view.
  - Wrong: the bot command visible, the POV on DEEP, a beat missing, narration reading a note.
  - Over-corrected: segments padded with long idle stretches (more than about 2 s with nothing moving outside a `x2` mark).

Supersedes no step.

## Sequencing

1. `scenes.sh` with the config table and the s12 launch; `s12_a.uis`; `s12_pov.uis` up to `auto`. Stage until AUTO lands on CORE with Ann's marker in place.
2. `s12_pov.uis` beats 3–12, with Ann's spot tuned to the 2–4 m / 6–9 m relations. Full s12 run passing the capture check.
3. `s3_b.uis`, `s3_c.uis`, `s3_pov.uis`; s3 run passing the check.
4. `lesson.json` from the marks; `lesson.py 18 --dry-run`, then the render; stills; `README.md`.

Each step leaves the tree green; nothing is built by Bazel. The runs need a display and an otherwise idle machine; the coder reports when it cannot open windows rather than skipping the runs.

## Out of scope / follow-ups

- A server console, or a `bots_team_2` config key, would make the two-team bot fill a config line instead of a typed command (follow-up for the developer).
- `lesson.py`'s usage line lacks `--lesson` and `--kokoro` (orchestrator report on piece 6).
- If the left-shoulder port or the voice menu misbehaves in the capsule, that goes into an issue, not this plan.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch: none (no public function changes); the launcher's behaviour and messages are in Design.
- [x] Every number has a source: 1536x1080 (`LESSON.md:70`); 5 m reservation (`default.server.cfg`); 3+1 vs 5 population (`chooseAutoTeam`); 1 % budget (P-SHELL-14); merc.effect (logo cycle, `series.json`); 2–4 m / 6–9 m (inside and outside 5 m with margin).
- [x] "Current state" claims cited from code read for this plan.
- [x] Premises: staging relations are checked by each run's marks and stills; no geometry is derived without a run (the coder tunes spots against the stills).
- [x] Playtest steps hold only what a human must judge, in absolute terms.
- [x] IDs: P-ADV-02 follows P-ADV-01; ports 7781/7782 differ from the default 7777.
- [x] No dependency edge; no simulation change.
- [x] Size: 8 new files, one directory.
- [x] Open questions empty.
