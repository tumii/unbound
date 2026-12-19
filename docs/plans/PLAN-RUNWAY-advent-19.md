# PLAN-RUNWAY-advent-19: advent video 19 "scoring", tooling first

Status: runway (not implementable; no coder reads this as a task)
Branch: `main` (every plan of this series merges into `main`; no feature branch)
Worktree: the main checkout `/ai/unbound`; each coder gets its own isolated worktree from `main` as usual
Concept rows: none. Scoring numbers are the developer's tables in code (`rules/role_points.hpp`, `rules/grab_timing.hpp`, `world/score_rules.hpp`, `unbound/game/rule_settings.hpp` presets); no `guidance/` CSV row or deviation file covers role or grab-timing points.
Source: `docs/backlog/advent-19-scoring.md` (human-owned)
Owner: planner + developer. The orchestrator may tick the "Pieces" table's state column; everything else is the planner's.

The handover between planner sessions for video 19. A planner reads it before writing the next plan of the series; a piece becomes its own `PLAN-<slug>.md`; this file is deleted when video 19 is accepted.

## Goal of the series

A learning video in the advent look (`tools/capture/advent/LESSON.md`) that teaches how Unbound scores: per mode (ftdm, rabbit, ctf), per CTF role, with the capper's grab speed and grab-clock multiplier as the showcase.
The draft's design note goes on screen: scoring rewards good behaviour, not only the last hit or the last touch, and every value is an initial guess, to be tuned from feedback.
Nothing in the game's rules or numbers changes for the video; the series adds tooling only (scene staging, trace lines, a capture key, lesson overlays). Kernel hash and snapshot format stay.

## Decisions that bind (developer, planning session 2026-12-19)

- **Capture path:** every game scene is a `tools/scene_replay` scripted server replay rendered offline (`./play --replay FILE --capture DIR` with a `.track.ubd` camera track). The live `--ui-capture` path of video 18 is not used.
- **The "+X" pop-up is a video overlay**, drawn by `lesson.py` from `lesson.json` (large text centred above the crosshair, timed). Every number on it is checked against a new scene_replay trace line that prints the points the server credited, so the overlay never shows a number the game did not give.
- **Faux scoreboards are staged:** scene_replay seeds each player's scoreboard row (kills, deaths, damage; the banked tally in rabbit) plus the existing `--team-score`/`--clock-left`; the short bot fire then moves them a little.
- **The black card before the multiplier scenes is a `lesson.py` blackout window:** the video area stays black while the capture's own audio (the capper bot's recorded VR4 voice line) plays, then fades up into the scene.
- **Narration is the default for lessons from now on** (developer, 2026-12-19), reading the main text (the body, as the narration rule already says). `PLAN-lesson-callouts` flips `lesson.py`'s default and pins `"narration": false` into 06–10 so their re-renders stay silent. Video 19 is narrated.
- **Card texts:** the planner drafts a first version (below, "Storyboard, first version"); a second round of plans improves the details after the developer sees the first render, as usual.

## Facts the video rests on (read from code, 2026-12-19)

- **Mode scores** (`world/score_rules.hpp` `scoreWeightsFor`, `server/game_server.hpp` `scoreboardScore`):
  - ctf (`k_captures`): 1000 per capture, 100 per return, 10 per kill; plus role, base and spot points (`extra_points_milli / 1000`).
  - every other mode, ftdm included: 100 per kill, 1 per 100 damage dealt, plus spot points in team modes.
  - rabbit (teamless `k_kills`): the scoreboard SCORE is the banked tally `match().agent_kills`.
- **Presets** (`unbound/game/rule_settings.hpp` `k_mode_presets`): ftdm = tdm, score limit 50, a kill banks 2 for the team while the killer holds the flag, 1 otherwise. Rabbit = ffa, score limit 300, a kill banks 10 while holding the flag, 0 otherwise, plus 1 per second held.
- **CTF role table** (`rules/role_points.hpp`, thousandths in code, points here):
  - CAPPER: stand grab 300 × grab speed multiplier × grab timing; capture assist 100.
  - OFFENSE: kill near the enemy flag 20, damage near the enemy flag 0.01 per hitpoint, kill within 5 s of an own grab 50, kill of an enemy defense 10.
  - DEFENSE: kill within 5 s of an enemy grab 50, kill of an enemy capper 100, assist on an enemy capper 50, kill of an enemy offense 10.
  - ON FLAG: kill near the own flag 20, damage near the own flag 0.01 per hitpoint.
  - Shares: the owner gets 100 %, its partner 60 % (capper and offense, defense and on flag), flex 30 %, other roles 0.
  - Shared by every role, flex too (`k_base_actions`): capture assist 100, carrier kill 100, carrier assist 50, spot of a capper 10, any other spot 1.
- **Grab speed** (`rules/speed_class.hpp`, `grabSpeedMultiplier`): ×1 up to 100 km/h, ×2 above 100, ×3 above 200, ×4 above 300. The draft's 30, >100 and >200 km/h give 300, 600 and 900.
- **Grab clock** (`rules/grab_timing.hpp`): a stand grab within 2 s of the capper's announced zero scores ×3, within 4 s ×2, within 6 s ×1.5. The announcement is the capper role line "Grabbing in Ns", voice menu VR then a digit (n × 5 s, so VR4 is 20 s; `game/voice_rules.hpp` `voiceGrabCallSeconds`). Offense grab-route calls ("West to East in 40") are offense timers too (`shell/voice_timers.hpp`), up to two rows per box.
- Bots can hold roles: `GameServer::setAgentRole` accepts any agent on a numbered team in ctf (`server/game_server.hpp`).
- `GameHost::routeVoiceCall(speaker, call)` takes a call from any program and records it once (`server/game_host.hpp`).
- Recorded scoreboard rows go out every `k_roster_rebroadcast_ticks` = 200 ticks (`server/game_host.cpp`), so staged rows must be forced out at once.
- The capture shows the Tab scoreboard only while `show_scoreboard` is set (`shell/frame_assembly.cpp`, Tab held); no camera-track key sets it today.

Dependent counts (`bazel query 'rdeps(//..., T)' | wc -l`, 2026-12-19): `//src/unbound/server:game_server` 147, `:game_host` 88, `//tools/scene_viewer:scene_script` 55, `:scene_runner` 41, `//tools/scene_replay:scene_replay_args` 10, `:scene_replay_run` 8.

## Pieces

| # | plan | pair | state | depends on |
|---|---|---|---|---|
| 1 | `PLAN-scene-replay-score-staging.md`: `--mode rabbit\|ftdm`, `--role`, `--speed`, `--stats`, `--merc-flag` | normal | merged | none |
| 2 | `PLAN-scene-replay-voice-points.md`: `--voice <i>=<menu path>@<ms>` through `routeVoiceCall` (now returning its verdict); trace `voice` and `score` lines; new edge `tools/scene_replay -> ui` | low | merged | 1 merged (same files in `tools/scene_replay`) |
| 3 | `PLAN-capture-scoreboard-key.md`: track line `scoreboard @<ms> on\|off` holds the Tab scoreboard open in track-driven replay playback and captures | low | merged | none (disjoint from 1, 2) |
| 4 | `PLAN-lesson-callouts.md`: `lesson.py` callouts (72 px text, baseline 80 px above the crosshair), `blackout` (black from the start, fade up), `table` segments (2–3 columns, up to 9 rows), narration on by default | normal | merged | none (Python only) |
| 5 | `PLAN-advent-19-scoreboards.md`: ftdm on `ubd_drop` (5v5, close at 2/3 of the limit) and rabbit on `ubd_rabbit_hole` (3 bots, follow the carrier), spectator camera, scoreboard open, 2 s each | normal | planned | 1, 3 merged (its probes use their flags) |
| 6 | `PLAN-advent-19-roles.md`: `katabatic_ta`, 7v7 bots (per team 2 cap, 2 clear, 2 defense, 1 on flag); capper speed grabs, the VR4 multiplier set, offense, defense and on-flag beats with probed choreography; first probe: the offense timer rows in a replay capture | normal | planned | 1, 2, 3 merged |
| 7 | `PLAN-advent-19.md`: `19/lesson.json` from the storyboard below (widths measured), narrated, render | normal | planned | 4, 5, 6 |

1, 3 and 4 have disjoint files and can run in parallel. 2 waits for 1 (both edit `tools/scene_replay/scene_replay_{args,run}.*`).

## Scenes from the draft, with what each needs

- **ftdm scoreboard** (draft "faux ftdm status on drop ... 5v5 bots ... close match, played for 2/3 of its score limit"): ftdm's limit is 50, so team scores near 33, close; spectator pose, scoreboard open for 2 s while bots fire. Needs 1 (`--mode ftdm`, `--stats`), 3.
- **rabbit scoreboard** (draft "3 bots on rabbit_hole ... following the one carrying the flag"): rabbit's limit is 300; the carrier holds the MERC flag from frame 0 (`--merc-flag`), staged tallies. Needs 1, 3.
- **ctf shared points** (draft "a table of the shared points instead of a game capture on the main slide"): a table card, no capture. Needs 4.
- **capper** (draft "walks over the flag stand (30kph) ... flies with >100, then >200 and takes the flag"): three grabs at 300, 600, 900; then the black VR4 card and the same grabs at different clock readings with "+Z (X * Y)". Needs 1 (`--speed`, `--role`), 2 (VR4 call, score lines), 3, 4.
- **offense** (draft: a heavy HoF near the flag killed by a Clear, last 1 s; a second capper's "West to East in 40" clock): needs 2 (grab-route call), 3.
- **defense** (draft: an MD spots the capper, kills the Clear, kills the capper shortly after the grab, returns the flag): spotting needs the wrist laser (`laser` action) or a marker turret.
- **on flag** (draft: "maybe have the hof kill the outbound capper instead and have the MD do the return"): the HoF's kill near the own flag pays on-flag points and 60 % of the defense rows.
- The draft's weight: the capper's clock interaction is the showcase; every other role gets a short example.

## Notes for the next planner

- Piece 2 resolves a voice menu path to a call with `ui::stepVoiceMenu` from "V" (`src/unbound/ui/voice_menu.hpp`), under a voice availability with the speaker's role; the scene grammar already links `//src/unbound/ui:voice_menu` (`scene_script.hpp` `--voice-menu`).
- Piece 6's first probe: whether the offense timer rows draw in a replay capture at all. They fold from the chat ring (`shell.cpp:794`, `foldVoiceTimers`) and are timed by `frame.epoch_now_ns` (`app/main.cpp:2418`), which a capture takes from its virtual clock (`main.cpp:1790`). Unproven; if they do not draw, a fix plan comes before 6.
- Piece 6 needs probes for every beat (speed at the touch, grab-clock offsets, the kills and the return); the grab speed is the body's speed at the touch, not at placement.
- Pieces 5 and 6 are written only after 1–3 merge, because their probes run the new flags.
- The scoreboard draw is not gated by the capture's clean-picture rule (`render/renderer3d_impl.cpp:790`), so any capture HUD set shows it.

## Storyboard, first version (planner draft, 2026-12-19; piece 7 measures widths and may reword to fit)

Title: kicker "today we learn about", title "scoring". Points (6): "modes", "ctf", "capper", "offense", "defense", "on flag".

| seg | point | shot | body (narrated) | callouts |
|---|---|---|---|---|
| 1 | modes | ftdm scoreboard, drop, 5v5, ~33:31 of 50 | "ftdm: kills and damage" | – |
| 2 | modes | rabbit scoreboard, rabbit_hole, follow the carrier | + "rabbit: time holding the flag" | – |
| 3 | ctf | table: capture 1000, flag return 100, kill 10, capture assist 100, carrier kill 100, carrier assist 50, spot the capper 10, spot anyone else 1 | "everyone scores team play" | – |
| 4 | capper | walk over the stand at 30 km/h, fly >100, fly >200 and grab | "grab fast: up to x3" | "+300", "+600", "+900" |
| 5 | capper | blackout with VR4 ("Grabbing in 20s"), fade up; the same grabs at clock 1 s, 3 s, 5 s | "call your grab: VR4", note "on time: x3, x2, x1.5" | "+2700 (900 x 3)", "+1800 (900 x 2)", "+1350 (900 x 1.5)" |
| 6 | offense | Clear kills the HoF near the flag (last 1 s), second capper's "West to East in 40" timer beside the first | "clear their flag: +20 a kill" | trace-pinned |
| 7 | defense | MD spots the capper, kills the Clear, kills the capper after the grab, returns | "spot, stop, return" | per beat, trace-pinned |
| 8 | on flag | HoF kills the outbound capper, MD returns | "hold the stand: +20 a kill" | trace-pinned |
| coda | design | design note card | "flex earns 30 % of every role, partner roles 60 %"; "scoring rewards good play, not only the last hit or touch"; "all values are first guesses, tuned from your feedback" | – |

Summary rows (6): "modes": "ftdm kills and damage, rabbit flag time"; "ctf": "objectives and team play, for everyone"; "capper": "grab fast, grab on time"; "offense": "clear the way at their flag"; "defense": "spot, stop and return"; "flex": "a share of every role".

## Open decisions for the developer

- The storyboard above is a first version; reword freely. Piece 7 writes what stands when it is planned.
