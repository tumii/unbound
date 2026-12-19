# PLAN-RUNWAY-advent-18: advent video 18 "spawning", prerequisites first

Status: runway (not implementable; no coder reads this as a task)
Branch: `main` (every plan of this series merges into `main`; no feature branch)
Worktree: the main checkout `/ai/unbound`; each coder gets its own isolated worktree from `main` as usual
Backlog source: `docs/backlog/advent-18-spawning.md` (human-owned)
Owner: planner + developer. The orchestrator may tick the "Pieces" table's state column; everything else is the planner's.

The handover between planner sessions for video 18. A planner reads it before writing the next plan of the series; a piece becomes its own `PLAN-<slug>.md`; this file is deleted when video 18 is accepted.

## Decisions (developer, planning session 2026-12-18)

- **Capture path for the menu scenes:** a client UI script. `./play` (local play, host or connect) runs a timed script of eased mouse glides, clicks, drags, key presses and typed text as synthetic input, draws its own cursor, and later writes a live frame and audio capture. The scene viewer stays as it is (its menus remain fixtures).
- **Ready-up in the video:** humans only. The "bots ready up one after the other" beat is dropped; the POV readies with V-W, then the countdown runs. The ready rule (only ladder humans count) does not change.
- **Chat prefixes:** every chat command already takes `/`, `\` and `!` (`src/unbound/world/chat_command.hpp` `isChatCommand`; `GameHost` routes every line it accepts as a command, `src/unbound/server/game_host.cpp:502`). So `!ready` and `\ready` work today: no plan. The card says so, e.g. "type {!\/}ready or V-W".
- **Spectator delay:** not built for the video. Dropped from the cards; `PLAN-spectator-delay.md` holds the draft for later.
- **Own-team spawns:** once a team is picked, a player sees only their own side's spawn markers (server-filtered) and only the spawn zones their side can use. Hovering a team on the team step still shows that team's zones. Spectators see everything.

## What the draft's cards claim, checked against the game

| card claim | state |
|---|---|
| team: auto picks the smaller team | exists (`GameServer` auto-join, `src/unbound/server/game_server.hpp:639`) |
| spectator mode from day 0 | exists (SPECTATE on the team step); "configurable delay" dropped |
| loadout: define in a menu, pick with a hotkey in game | exists (loadout screen L, `bind_loadout_1..9`) |
| spawn point and direction, kept until re-assigned | exists (drag on the map, `SpawnRequestData::dir_*`, `src/unbound/net/messages.hpp:138`) |
| minimum distance configurable | exists: `spawn_reservation_distance_m` (`configs/default.server.cfg`, default 5) |
| spawn hold, indestructible, release after a configurable countdown | exists: `respawn_delay_s` (default 3), `hold_until_release`, `spawn_hold_remaining_ns` |
| ready: `!ready` or V-W | exists (see Decisions) |
| loadout menu: 9 slots, 3 suits, melee, per-suit slots, arm slot, stat differences highlighted | exists (`app/loadout_screen`, deltas in `app/loadout_panel_model.hpp`) |
| roles in CTF: cap, offense, defense, on flag, or flex; role-dependent score; V-R | exists (`game/player_role.hpp`, `rules/role_points.hpp`, voice menu "VR") |
| role buttons show "(n/x)", 0 red and bold, over half yellow | **missing**: `PLAN-role-counts` |
| spawn locations only of the own team | **missing**: `PLAN-own-team-spawn-markers`, `PLAN-own-team-spawn-zones` |
| menus and a smoothly moving mouse in a capture | **missing**: `PLAN-ui-script`, then the live capture plan |
| card texts read by Kokoro | **missing**: the narration plan |

## Pieces

| # | plan | pair | state | depends on |
|---|---|---|---|---|
| 1 | `PLAN-own-team-spawn-markers.md` | low | merged | none |
| 2 | `PLAN-own-team-spawn-zones.md` | low | merged | none (disjoint files from 1) |
| 3 | `PLAN-role-counts.md` | low | merged | none (disjoint files from 1 and 2) |
| 4 | `PLAN-ui-script.md` | normal | merged | none (touches `app/main.cpp`; run it after 3, which also edits `main.cpp`) |
| 5a | `PLAN-capture-taps.md` (non-blocking frame readback, audio tap; render + audio) | normal | merged | 4 |
| 5b | `PLAN-live-capture.md` (`--ui-capture DIR`, ffmpeg pipe, mux; app) | normal | merged | 5a merged |
| 6 | `PLAN-lesson-narration.md` (Kokoro reads title, points, design cards, summary) | normal | merged | none (Python only; parallel with 5a/5b) |
| 7 | `PLAN-advent-18.md` (scripted host + helper clients, two live captures, narrated lesson) | normal | merged | 1–6 |
| 8 | `PLAN-capture-audio-pacing.md` (the tap renders on wall time; per-chunk audio alignment) | normal | merged | none |
| 9 | `PLAN-advent-18-improve.md` (second cut from `docs/backlog/advent17-improve.md`: body-only narration, new card texts, click pauses, re-capture) | normal | merged | 8 merged |
| 10 | `PLAN-advent-18-final.md` (summary card says one line and holds `summary_ms`) | low | ready | 9 merged |
| – | `PLAN-spectator-delay.md` | – | draft, out of the series | none |

**Second cut decided (developer, 2026-12-19):** narration reads only a card's main text (body), as a `lesson.py` rule; "warmup" replaces "ready" as a point; the spawn summary row is "click a spot, drag a direction"; the roles summary stays. The early V-R voice line was the live capture's audio running early: mixer underruns under load, measured in probes `advent18-audio-1` (3.95 s drift by video 31 s) and `advent18-audio-2` (paced: −10 ms drift, onset 214 ms after the second R).

1, 2 and 3 have disjoint file sets and can run as two parallel coders. 3 and 4 both edit `src/unbound/app/main.cpp` and `src/unbound/app/BUILD.bazel`: never at the same time.

## Notes for the next planner

**Every visible change names a scene-viewer stage that can show it, or says that none exists** (in which case its playtest step carries the look). Piece 3 merged without pictures because the scene viewer cannot stage the role step.

**5 and 6 decided (2026-12-19):** encoding through an ffmpeg pipe (developer). Measured: x264 ultrafast crf 12 runs at 12.9× real time at 1920x1080 on this machine, about one core at 60 fps. Narration covers the title, point panels, design cards and summary; the ad card and the outro title stay silent. The spawn-zone dimming on the loadout step stays as it is (developer).

**7 uses:** `capture.json` from 5b maps each script `mark` to video ms for the lesson's `in_ms`/`out_ms`; `"narration": true` and `say` overrides from 6 for texts Kokoro would mispronounce (`V-W`, `{!\/}ready`).

**7, the video.** The draft's three scenes, adjusted by the decisions above:
1. Load into drop (ftdm), 7 bots fill the two teams; hover the teams (each lights its zones), AUTO, loadout "Clear", click a spawn point too close to a teammate's (refused), then one beside it, drag toward the enemy spawn; first person, switch to third person (left shoulder) to see the capsule, back to first, click 1 s after the release countdown; V-W ready; game countdown and start.
2. In the capsule: M, click EDIT LOADOUTS, hover the loadouts, take Protector, rename it "Test", medium suit, weapons speed lance, pistol, light disc launcher, medium imploder; arm first railgun, then an impact shock grenade; save, select, Escape; the body respawns in the new loadout and the countdown restarts.
3. CTF on `arx_novena_ta` (the draft's "arx_ta"): pick CORE among the first joiners, ON FLAG (role counts visible), loadout "HoF", spawn near the flag; in the capsule V-R-R announces the role.

Scene 3's role counts need other players with roles. Bots are always flex (`docs/status/modes.md`), so the counts there read (0/x) unless humans join; the video plan decides how to stage it (a networked join of scripted clients through `--connect` with `--ui-script` is one way).
