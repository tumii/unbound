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
| 5 | live capture (`PLAN-live-capture`, not written) | normal | to plan | 4 |
| 6 | card narration (`PLAN-lesson-narration`, not written) | normal | to plan | none |
| 7 | video 18 scenes and assembly (`PLAN-advent-18`, not written) | normal | to plan | 1–6 |
| – | `PLAN-spectator-delay.md` | – | draft, out of the series | none |

1, 2 and 3 have disjoint file sets and can run as two parallel coders. 3 and 4 both edit `src/unbound/app/main.cpp` and `src/unbound/app/BUILD.bazel`: never at the same time.

## Notes for the next planner

**5, live capture.** Local play, the match clock, countdowns and the sound epochs all run on the wall clock (`std::chrono::steady_clock` in `src/unbound/session/local_session.cpp:381` and `src/unbound/app/main.cpp:1390`), so a UI-script run cannot be stepped offline the way `--capture` steps a replay (`app/capture_run.hpp`). The capture has to record a live run:
- frames: a readback of every presented frame (the F12 path, `Renderer::requestScreenshot`/`takeScreenshot`, `src/unbound/render/renderer_api.hpp:635`), encoded off the main thread, each with its steady timestamp;
- audio: a tap of the mixer's output with the steady time of its first sample;
- a Python step under `tools/capture/` turns the timestamped frames into constant 60 fps, cut against the audio.
Still to settle: where the audio tap sits in `//src/unbound/audio` (read the mixer's output path first); whether PNG encoding keeps up at 1920 × 1080 × 60 (probe it); and the `--ui-script` log's `mark` lines as cut points.

**6, card narration.** "card texts (including the 'today we learn') shall be read by kokoro (interview advent videos' voice)". The voice is Kokoro `af_heart` through `tools/voice/speak.py` (`tools/capture/advent/INTERVIEW.md` lines 82–95; venv and models in `generated/kokoro/`). It applies to the title card (kicker plus title) and the summary card in `tools/capture/advent/lesson.py`. Decide in that plan: whether point panels are read too, and how a card's hold stretches when its narration is longer than the card.

**7, the video.** The draft's three scenes, adjusted by the decisions above:
1. Load into drop (ftdm), 7 bots fill the two teams; hover the teams (each lights its zones), AUTO, loadout "Clear", click a spawn point too close to a teammate's (refused), then one beside it, drag toward the enemy spawn; first person, switch to third person (left shoulder) to see the capsule, back to first, click 1 s after the release countdown; V-W ready; game countdown and start.
2. In the capsule: M, click EDIT LOADOUTS, hover the loadouts, take Protector, rename it "Test", medium suit, weapons speed lance, pistol, light disc launcher, medium imploder; arm first railgun, then an impact shock grenade; save, select, Escape; the body respawns in the new loadout and the countdown restarts.
3. CTF on `arx_novena_ta` (the draft's "arx_ta"): pick CORE among the first joiners, ON FLAG (role counts visible), loadout "HoF", spawn near the flag; in the capsule V-R-R announces the role.

Scene 3's role counts need other players with roles. Bots are always flex (`docs/status/modes.md`), so the counts there read (0/x) unless humans join; the video plan decides how to stage it (a networked join of scripted clients through `--connect` with `--ui-script` is one way).
