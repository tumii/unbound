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
- **The faux boards stage TAKEN and TOP too** (developer, 2026-12-19): `--stats` takes `<k>:<d>:<dmg>:<taken>:<top_mm_s>[:<banked>]` besides the old forms (piece 5). The board's fire need not land: the boards are fully staged (planner, after probes 5-1/5-2 showed no hits at those ranges).
- **Late grabs by re-placing** (developer, 2026-12-19): the VR4 set uses a new `scene_replay --place` (piece 5b); the capper says VR4 at scene 0 and is re-placed flying at the stand so it grabs at 19, 17 and 15 s (the timing window counts either side of the zero, `rules/grab_timing.hpp`); the capture cuts over the jump. A re-place keeps `grabCallZero` (erased only by a grab, resetWorld or going live).
- **Piece 6 is split** (developer, 2026-12-19): 6a capper (the showcase), 6b offense, defense, on flag.
- **Offense beat** (developer, 2026-12-19): Vex walks over the stand without a grab call ("no clock running"); within 5 s after the grab the Clear (Maul) kills the HoF (Bastion) on the stand: near-flag 20 + "kill within 5 s of own grab" 50 + kill 10. Shot from Maul's first-person view; its timer box shows Wisp's "West to East in 40" (`VREQ8`).
- **Defense and on flag are two scenes** (developer, 2026-12-19): r_defense: Warden (MD) spots the walking capper, kills the Clear, kills the capper just after his grab, returns the flag. r_onflag: same start, Bastion (HoF) kills the outbound capper and Warden returns. Each from its scorer's first-person view.
- **Kills land by staging** (developer, 2026-12-19): victims start at 5–10 % armor, shield 0, and are shot with the chaingun from about 10 m.
- **Card texts:** the planner drafts a first version (below, "Storyboard, first version"); a second round of plans improves the details after the developer sees the first render, as usual.

## Decisions of the second round (developer, 2026-12-20, `docs/backlog/advent-19-improve.md`)

- **Slides are points:** "non-ctf modes", "ctf (shared)", "ctf (capper)", "ctf (offense)", "ctf (defense)", "ctf (on stand)". The draft's "main text" is the body, which is narrated; its "sub text" is the note, which is not. Each main text is its own segment. "Touch at …", "grab n s before the call" and other texts the draft does not list are dropped.
- **Grab voice:** composed word clips (piece 8), not whole phrases. A pack without the words plays "Grabbing!" alone.
- **ftdm sub text:** "flag holder's kills count x2". The code doubles the lives a holder's kill takes (`flagKillMultiplier`), not the holder's SCORE column.
- **Timing beat:** Vex spawns, calls VR8 ("Grabbing in 40s") during the spawn hold, then a "a few moments later..." card in the unbound lettering, then the inbound grabs. So no realistic route is needed.
- **Offense:** no Wisp clock. Vex's own grab clock is in Maul's timer box. Maul kills Bastion with a Disc Launcher M.
- **Defense:** Warden kills the Clear (Maul) with an Impaler M, then switches to the pistol to kill the grabber.
- **Design note:** read only its bold (level-0) lines. "tuned from your feedback" becomes "will be tuned from your feedback".

## Facts the video rests on (read from code, 2026-12-19)

- **Mode scores** (`world/score_rules.hpp` `scoreWeightsFor`, `server/game_server.hpp` `scoreboardScore`):
  - ctf (`k_captures`): 1000 per capture, 100 per return, 10 per kill; plus role, base and spot points (`extra_points_milli / 1000`).
  - every other mode, ftdm included: 100 per kill, 1 per 100 damage dealt, plus spot points in team modes.
  - rabbit (teamless `k_kills`): the scoreboard SCORE is the banked tally `match().agent_kills`.
- **Presets** (`unbound/game/rule_settings.hpp` `k_mode_presets`): ftdm = tdm (`k_lives`: a team score is lives left out of 50, counting down), a death by an enemy costs 2 lives while the killer holds the flag, 1 otherwise. Rabbit = ffa, score limit 300, a kill banks 10 while holding the flag, 0 otherwise, plus 1 per second held.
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
| 5 | `PLAN-advent-19-scoreboards.md`: `--stats` with TAKEN and TOP; `tools/capture/advent/19/` (`scene_lib.sh`, `boards.sh`, tracks, README); ftdm on `ubd_drop` (18:16 lives of 50, 4:00 left) and rabbit on `ubd_rabbit_hole` (follow the carrier), board held open | normal | merged | 1, 3 merged (done) |
| 5b | `PLAN-scene-replay-place.md`: `--place <i>=<x>,<y>,<z>,<yaw>,<pitch>,<kmh>@<ms>` re-places a living agent mid-run (keeps its life and grab-call zero) | low | merged | 5 merged (same scene_replay files) |
| 6a | `PLAN-advent-19-capper.md`: `katabatic_ta` 7v7 cast with roles; capper pov grabs walking at 30 km/h, flying 150 and 250 km/h (+300/+600/+900); VR4 at 0 then `--place` grabs at 19/17/15 s (+2700/+1800/+1350); `scene19_expect_step` writes `<scene>.step` for piece 7's callouts; HUD set `cap` (ego + offense timer box). Scripts only | low | merged | 5, 5b merged (done) |
| 6b | `PLAN-advent-19-roles.md`: `roles.sh` with r_offense (+80, Wisp's VREQ8 row), r_defense (+10 spot, +32, +50, +272, +100 return), r_onflag (+220, +100); `scene19_expect_event_step` writes `<scene>.<tag>.step`. Scripts only, probes 6b-1/6b-2 | low | merged | 6a merged (done) |
| 6c | `PLAN-hud-followed-team-colors.md`: `buildHudState` takes `local_team` from the followed agent, so the replay HUD frames wear the followed agent's team colours instead of MERC white (developer request 2026-12-20) | low | merged | none |
| 7 | `PLAN-advent-19.md`: `19/lesson.json` (narrated, callouts from the step files), re-captures all first-person footage with team-coloured HUD, `r_offense`/`r_onflag` windows lengthened to 3100/4200, render | normal | merged | 6c merged |
| 8 | `PLAN-voice-grab-call-words.md`: capper grab calls (VR<d>, VR<to><d>, VR<to><from><d>) speak their directions and time, composed in the mixer from 17 word clips per stand-in pack | normal | merged | none |
| 9 | `PLAN-lesson-holds-and-cards.md`: overlays reaching a split's end stay through the hold (issue 26-12-20-03); `card` segment (lettering line on black, silent, faded); design cards read only their level-0 lines | normal | merged | none (Python only, disjoint from 8) |
| 10 | `PLAN-advent-19-reshoot.md`: scene `hold=<ms>` agent key; spawn-hold VR8 call scene; VR8 grab set (39/37/35 s); offense with Vex's own VR1 clock and Maul's Disc Launcher M; defense with Impaler M then pistol; re-capture everything with the composed voice. Probe 10-1 (`probes/advent-19-10-1/`, BASE 50a713fc4): offense grab 5020 (+900), disc kill 5150 (+81); defense spot 190 (+10), Impaler kill 690 (+32), grab 1620 (+50), pistol kill 1820 (+272), return 3530 (+100) | normal | merged | steps 1–2 none; step 3 (captures) needs 8 merged |
| 11 | `PLAN-advent-19-v2.md`: `19/lesson.json` second version from `docs/backlog/advent-19-improve.md` (widths: probe 11-1), render | low | merged | 9, 10 merged |
| 12 | `PLAN-advent-19-fix.md`: role name read before the first narration of points 3–6 (`say`); Vex's VR8 timer row missing from the three timed-grab clips (diagnose, fix, re-capture), render | normal | ready | 11 merged (done) |

Second round (developer draft `docs/backlog/advent-19-improve.md`, 2026-12-20): 8 and 9 run in parallel; 10 waits for 8; 11 waits for 9 and 10.

1, 3 and 4 have disjoint files and can run in parallel. 2 waits for 1 (both edit `tools/scene_replay/scene_replay_{args,run}.*`).

## Scenes from the draft, with what each needs

- **ftdm scoreboard** (draft "faux ftdm status on drop ... 5v5 bots ... close match, played for 2/3 of its score limit"): ftdm counts 50 lives down, so 2/3 played is 18:16 lives left, close; spectator pose, scoreboard open for 2 s while bots fire. Needs 1 (`--mode ftdm`, `--stats`), 3.
- **rabbit scoreboard** (draft "3 bots on rabbit_hole ... following the one carrying the flag"): rabbit's limit is 300; the carrier holds the MERC flag from frame 0 (`--merc-flag`), staged tallies. Needs 1, 3.
- **ctf shared points** (draft "a table of the shared points instead of a game capture on the main slide"): a table card, no capture. Needs 4.
- **capper** (draft "walks over the flag stand (30kph) ... flies with >100, then >200 and takes the flag"): three grabs at 300, 600, 900; then the black VR4 card and the same grabs at different clock readings with "+Z (X * Y)". Needs 1 (`--speed`, `--role`), 2 (VR4 call, score lines), 3, 4.
- **offense** (draft: a heavy HoF near the flag killed by a Clear, last 1 s; a second capper's "West to East in 40" clock): needs 2 (grab-route call), 3.
- **defense** (draft: an MD spots the capper, kills the Clear, kills the capper shortly after the grab, returns the flag): spotting needs the wrist laser (`laser` action) or a marker turret.
- **on flag** (draft: "maybe have the hof kill the outbound capper instead and have the MD do the return"): the HoF's kill near the own flag pays on-flag points and 60 % of the defense rows.
- The draft's weight: the capper's clock interaction is the showcase; every other role gets a short example.

## Notes for the next planner

- Board footage (piece 5): the board is about 285x310 px of the 1536x1080 capture with glyphs about 10 px tall; readable at capture size, but blurs at 720p playback, so piece 7 should punch in on it. In `b_rabbit.mp4` both chasers are in frame only to about 1.5 s; by 2.4 s they have fallen far behind, so trim the rabbit beat there. The rabbit board's TAKEN and Hound's DMG rise at 0.5-1.0 s (a hit lands); narration should not quote those numbers.

- Piece 2 resolves a voice menu path to a call with `ui::stepVoiceMenu` from "V" (`src/unbound/ui/voice_menu.hpp`), under a voice availability with the speaker's role; the scene grammar already links `//src/unbound/ui:voice_menu` (`scene_script.hpp` `--voice-menu`).
- Piece 6a: the VR4 capture runs about 20 s; the lesson's blackout covers the call (about 2 s of audio), then a second segment of the same capture starts just before each grab. The three timed grabs are three scenes (one grab each, since a grab uses up the zero). A `--place` onto the enemy home flag's position at ≥ 200 km/h touches on that tick or the next; with the role capper, the trace's `score` line jumps by 300 × 3 × timing (`rules/role_points.hpp`, `grabSpeedMultiplier`, `grabTimingPercent`), which is what the callouts show. Placed agents need a `look` at the place time (else the view returns to the spec's yaw).
- Offense timer rows draw in a replay pov capture (probe 6a-1, `probes/advent-19-6a-1/still_*.png`): with a HUD set that has a `voice_timers` element (none of the advent sets had one; 6a adds `cap`), the capper's VR4 row reads "<name>  grab 19s/17s/15s" at 1/3/5 s. The text is faint grey on the bright katabatic sky; piece 7 may punch in, a later round may restyle.
- Katabatic_ta (probe 6a-1): F1 (team 1) = (−312292, −539387, 32000) on a plateau flat ≥ 10 m around; F2 = (184221, 209876, 32000); u = F1→F2 = (0.5524, 0.8336), yaw toward F1 along −u −123.53°. A light capper launched 1.0 s back on the u line at h = 6000 above the stand grabs at 145 km/h (150 staged, +600) or 228 km/h (250 staged, +900); walking from 8 m back with `move:f` grabs at 30 km/h (+300). 6b's cast is 6a's (`capper.sh` table).
- Role beats (probes 6b-1, 6b-2): a wrist-laser spot fails silently when a teammate stands in the ray from the spotter's eye (the mark goes to the teammate); keep allies off the spotter's line. Kills land at about 10 m with `aim_at` + chaingun `fire_hold` on victims at 5–10 % armor, shield 0. A defender's kill up to 5 s before an enemy grab pays its +50 on the grab's tick. Damage near a flag adds lone +1 steps around kills; callouts take the event-tick steps only.
- Piece 6 needs probes for every beat (speed at the touch, grab-clock offsets, the kills and the return); the grab speed is the body's speed at the touch, not at placement.
- Pieces 5 and 6 are written only after 1–3 merge, because their probes run the new flags.
- Placement lessons (probes 5-1, 5-2, `probes/advent-19-5-*/output.txt`): on `ubd_rabbit_hole` a ground-placed agent at x ≈ ±50 m (cross tunnels) or |y| ≤ 5 m (main tunnel band) lands on a tunnel floor (z < 0); the hill is a cos² dome, 30 m high, semi-axes 100 × 37.5 m. On `ubd_drop` the ripple crests sit at r = 30, 70, 110, 150, 190 m; at r ≈ 150 m the surface is near flat (z 3–6.6 m). Bots with `aim_lead` + `fire_hold` at 44 m land no hits there (discs burst near the firer); piece 6's kills need probed ranges and weapons.
- Board scenes: the scene's ego is agent 0 (`--spawn-xy`, `--suit`, `--ego-team`, `--name`); agent index = agent id in track keys.
- The scoreboard draw is not gated by the capture's clean-picture rule (`render/renderer3d_impl.cpp:790`), so any capture HUD set shows it.
- Capper footage (piece 6a): the VR4 call card's audio comes from its own call-only scene (`c_vr4_call`, voice at 500 ms), not from `c_vr4_x3`. Its still `c_vr4_call_1000` falls on the faint half of the timer blink; pick a bright frame if the card shows one. The carried flag clips the capper's first-person view just after each grab (issue 26-12-17-03): cut or crop right after the grab. The timer row keeps counting after a grab, so place the "+Z (X × Y)" overlay clear of it. The game's own "(228 km/h) Vex grabbed [CORE FLAG]" line is legible and usable on screen.
- Role footage (piece 6b): the defense return is shown only in `r_onflag` (`r_defense` ends at 3150, before Warden walks through the dropped flag). In `r_defense` a tan tube crosses the frame from 333 to 2033 ms (issue 26-12-20-01), over the Clear kill and the grab. In `r_onflag` no tracer shows before the kill (issue 26-12-20-02), so let the kill feed carry that beat.
- First render (piece 7), critic and reviewer notes for the second round: callouts, spotlights and boxes vanish in the narration holds (issue 26-12-20-03, `lesson.py`); "+50 grab window" shows for only about 440 ms; the VR4 black card is about 0.5 s of a quiet stand-in call (`standin_core/grab_time.wav`, about 9 dB under the narration, no "20") then 2.3 s of silence; the defense and on-flag callouts cover the beat they name (baseline y 460); the role callouts (+80, +32, +272, +220) give no breakdown, and the offense body sums to 70 against "+80" (the shared ctf kill 10 is missing); long freezes (offense 5.6 s, coda clips 3 s played then about 13.7 s held); 3.6 s of silence after the summary; the coda clips touch the bottom frame edge. Render: `generated/advent/final/19.mp4`, 85.07 s.

## Storyboard, first version (planner draft, 2026-12-19; piece 7 measures widths and may reword to fit)

Title: kicker "today we learn about", title "scoring". Points (6): "modes", "ctf", "capper", "offense", "defense", "on flag".

| seg | point | shot | body (narrated) | callouts |
|---|---|---|---|---|
| 1 | modes | ftdm scoreboard, drop, 5v5, 18:16 lives left of 50 | "ftdm: kills and damage" | – |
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

Second round rendered: `generated/advent/final/19.mp4`, 63.0 s, 1920x1080 with audio; awaiting the developer's review.
