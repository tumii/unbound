# PLAN-spectating-hud-layout: the shipped spectator HUD and the followed player's HUD additions

Status: ready
Branch: feature/spectating
Pair: high
Backlog source: docs/backlog/improve-spectating.md (untracked, deleted since; quoted here):
- "spectating in pov shall NOT lose all spectator hud information: in addition to default, it shall have: the own team overlay left of the right speed bar; shortened timeline, transport and speed between right speed bar and weapon box"
- "margins all around; minimap, score, queue, event log etc. exactly like default"
- "O and D timers PER TEAM below their team overlays"
- "health and weapon box in half size (smaller font), stacked below the O/D timer; this overlay switches sides dependent on which team the current followed player is part of"
- "the chat window moves to the opposite side (so if we spectate a team 1 player, their stats are below the team 1 box, and the 1 timers), the chat box is in the mirrored position on the team 2 side"
- "the speed bar is next to the stacked status box between it and the timeline"
Concept sources: guidance/unbound - core features.csv row "...being a spectator \"e-sport\": implies good observer/replay support"; runway `PLAN-RUNWAY-spectating.md` decisions D9, D10.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

This plan ships the spectator HUD of the draft. The code it needs is in place after H1, H1b, H1c and H2a, so this is almost only layout data:

- a new spectator layout;
- four extra lines in the player layout for a followed player (POV: the first- and third-person follow).

## Scope

- In:
  - the shipped spectator lines;
  - the player lines 26 to 29;
  - the player layout's own timer boxes showing the followed player's team;
  - a scene-viewer batch for the art critic.
- Out:
  - New drawing or grammar.
  - `fitHudLines`: no rule names a new element.
  - Users' own hud files: nothing rewrites them, so they keep their old layout.
  - The capture layouts (`video.hud.cfg`, `tools/capture/advent/config.sh`), which the runway's "Branch end" re-checks.
  - The list's look (`docs/issues/low-26-09-30-06-spectator-hud-fixes.md`).

## Current state (read at 1735a13c6 on `feature/spectating`)

- The shipped lines live in three places that must agree (`//configs:shipped_hud_test`):
  - `configs/default.hud.cfg`;
  - `GameConfig`'s `hud_element_*` and `spectator_element_*` defaults (`src/unbound/config/game_config.hpp:641-820`);
  - for the player layout, `render::defaultHudLines()` (`src/unbound/render/hud_layout.cpp`, built from `HudElement`s and `serializeHudElement`).
- The player layout uses lines 1 to 25, the spectator layout 1 to 16.
- `src/unbound/shell/hud_state_test.cc:857` `DefaultSpectatorLayoutTest.NoTwoElementsOverlapAndAllAreOnScreenAt720pAnd1080p` checks every pair of spectator elements, with no exemption for a shared `group`.
- `src/unbound/render/hud_layout_test.cc:2638-2705` pins the player layout: the fit's fixed point at 1280x720, no overlap at four sizes with a six-row weapons backdrop, and at least 8 px to the border.
- The logical HUD size is at least 1280x720. A 1920x1080 window has 1536x864 (`render/ui_scale.hpp`, scale 1.25).
- `drawTimelineElement` (`hud.cpp:2525`) draws the position and duration clocks outside the element: 8 px beyond its left and right ends, at `font=`.
- `playerListCapacity`: `floor(height / (1.6 * font)) - 1` rows.
- `voiceMenuElement(layout)` falls back to the shipped bottom-left voice menu when a layout has none, as the spectator layout does. The poll panel draws in the same place.
- `docs/PLAYTEST.md` P-HUD-02 refers to `spectator_element_13` as the crosshair line, and ISSUE 26-12-06-18 is linked at `spectator_element_14` (the queue). Both keep their line numbers here.
- After H1c, `app/main.cpp` fills `HudState::offense_timers` and `defense_timers` with every team's timers.

## Design

### Spectator layout

Authored for a followed team-1 player. `mirror=follow` swaps the sides for team 2. Rectangles are at 1280x720.

| Area | Elements | x | y |
|---|---|---|---|
| top, as in the player layout | minimap, fps, ping, queue, score, event log, banner, match strip | | 8 to 260 |
| team lists | `team1`; `team2` | 8..388; 892..1272 | 268..448 |
| timers | O and D under each list | 8..194, 202..388; 892..1078, 1086..1272 | 456..496 |
| followed player's stack | status box above weapons box | 8..143 | 504..574, 582..712 |
| speed bar | beside the stack | 151..179 | 516..700 (captions 504.75..711.25) |
| chat | opposite side | 952..1272 | 504..712 |
| voice menu | centre | 436..844 | 495..619 |
| transport, speed dial | centre | 406..646, 654..874 | 627..663, 632..676 |
| timeline | centre, clocks outside | 396..884 | 684..712 |

- **Stack size.** The boxes are 5/8 of the player layout's (`font=10`), not 1/2. At 1/2, a weapon row has 16 px for a 10 px name, its gap and a 6 px bar, which does not fit, and text at half size would be 6.5 px. At 5/8 the stack fills the height under the timers exactly: 70 + 8 + 130 = 208 px, with room for the heavy's six rows.
- **Key caps** are off in the small weapons box (`keys=0`): they would show the watcher's own bindings.
- **Timeline width.** 488 px leaves room for the clocks on both sides, whichever side the chat is on: 396 - 8 - 48 = 340, clear of a mirrored chat that ends at 328.
- Without a followed player (free fly, top view), the stack and speed bar do not draw, and the chat stays on the right.

The lines, exactly (`spectator_element_28` to `64` stay empty):

```text
spectator_element_1 = type=score name=score anchor=top offset=0,8 size=440,56 bg=#00000070 border=1 team_border=1 team_bg=1
spectator_element_2 = type=player_list name=team1 anchor=top-left offset=8,268 size=380,180 team=1 bg=#00000070 border=1 team_border=1 team_bg=1 font=12
spectator_element_3 = type=player_list name=team2 anchor=top-right offset=-8,268 size=380,180 team=2 bg=#00000070 border=1 team_border=1 team_bg=1 font=12
spectator_element_4 = type=eventlog name=eventlog anchor=top-right offset=-8,8 size=396,252 font=13
spectator_element_5 = type=chat name=chat mirror=follow anchor=bottom-right offset=-8,-8 size=320,208
spectator_element_6 = type=minimap name=minimap anchor=top-left offset=8,8 size=180,180 bg=#00000080 border=1 team_border=1 team_bg=1 range=2000 terrain=1 shots=1 heading_up=0
spectator_element_7 = type=panel name=status_box group=status when=follow mirror=follow anchor=bottom-left offset=8,-146 size=135,70 bg=#00000070 border=1 team_border=1 team_bg=1
spectator_element_8 = type=bar name=shield group=status when=follow mirror=follow anchor=bottom-left offset=13,-191 size=125,7.5 font=10 stat=shield
spectator_element_9 = type=bar name=health group=status when=follow mirror=follow anchor=bottom-left offset=13,-171 size=125,7.5 font=10 stat=health
spectator_element_10 = type=speed_dial name=speed anchor=bottom offset=124,-44 size=220,44
spectator_element_11 = type=transport name=transport anchor=bottom offset=-114,-57 size=240,36
spectator_element_12 = type=timeline name=timeline anchor=bottom offset=0,-8 size=488,28 font=14
spectator_element_13 = type=crosshair name=crosshair anchor=center offset=0,0 file=default
spectator_element_14 = type=queue name=queue anchor=top pivot=top-right offset=-228,36 size=208,28 bg=#00000070 font=13
spectator_element_15 = type=banner name=banner anchor=top offset=0,260 font=26
spectator_element_16 = type=match_strip name=match_strip anchor=top offset=0,72
spectator_element_17 = type=bar name=energy group=status when=follow mirror=follow anchor=bottom-left offset=13,-151 size=125,7.5 font=10 stat=energy
spectator_element_18 = type=bar name=speed_bar when=follow mirror=follow anchor=bottom-left offset=151,-20 size=28,184 font=10 orientation=v stat=speed
spectator_element_19 = type=panel name=weapons_box group=weapons when=follow mirror=follow anchor=bottom-left offset=8,-8 size=135,130 bg=#00000070 border=1 team_border=1 team_bg=1
spectator_element_20 = type=weapons name=weapons group=weapons when=follow mirror=follow anchor=bottom-left offset=13,-13 size=125,120 font=10 keys=0
spectator_element_21 = type=voice_timers name=team1_o anchor=top-left offset=8,456 size=186,40 timers=offense team=1 bg=#00000070 border=1 team_border=1 team_bg=1 font=13
spectator_element_22 = type=voice_timers name=team1_d anchor=top-left offset=202,456 size=186,40 timers=defense team=1 bg=#00000070 border=1 team_border=1 team_bg=1 font=13
spectator_element_23 = type=voice_timers name=team2_o anchor=top-right offset=-202,456 size=186,40 timers=offense team=2 bg=#00000070 border=1 team_border=1 team_bg=1 font=13
spectator_element_24 = type=voice_timers name=team2_d anchor=top-right offset=-8,456 size=186,40 timers=defense team=2 bg=#00000070 border=1 team_border=1 team_bg=1 font=13
spectator_element_25 = type=voice_menu name=voice_menu anchor=bottom offset=0,-101 size=408,124 bg=#00000070 border=1 team_border=1 team_bg=1
spectator_element_26 = type=ping name=ping anchor=top-left offset=284,8
spectator_element_27 = type=fps name=fps anchor=top-left offset=204,8
```

### Player layout additions (POV)

The space is between the right speed bar and the weapons box, left of the speed bar's column. The heavy's six-row weapons box starts at y 504.

| Element | x | y at 1280x720 |
|---|---|---|
| `pov_team`, the followed player's team | 936..1236 | 268..441 |
| `pov_timeline` (clocks outside: 876..1236) | 918..1194 | 446..464 |
| `pov_transport` | 876..1016 | 468..496 |
| `pov_speed` | 1024..1236 | 468..496 |

```text
hud_element_26 = type=player_list name=pov_team when=follow anchor=right offset=-44,-5.5 size=300,173 team=follow bg=#00000070 border=1 team_border=1 team_bg=1 font=12
hud_element_27 = type=timeline name=pov_timeline when=follow anchor=bottom-right offset=-86,-256 size=276,18 font=11
hud_element_28 = type=transport name=pov_transport when=follow anchor=bottom-right offset=-264,-224 size=140,28
hud_element_29 = type=speed_dial name=pov_speed when=follow anchor=bottom-right offset=-44,-224 size=212,28
```

Both lists show 8 rows: `floor(180 / 19.2) - 1 = 8` and `floor(173 / 19.2) - 1 = 8`. Larger teams show "+N" as today.

### The player layout's own timer boxes in POV

`timers_o` and `timers_d` (lines 21 and 22) have no `team=`, so for a spectator they would mix both teams' calls.
In `app/main.cpp`, the two `voiceTimerRows` calls that fill `offense_timers` and `defense_timers` pass `shell.assembly.followed_team` as the `team` argument: the followed player's team while one is followed, every team otherwise (as for a playing ego today).
The Doxygen of both `HudState` members is not touched (305 dependents); the comment at the call says it.

### Rules for the art critic's round

The coder may move or resize elements after the critic's findings, as long as the test contract's relations hold and the draft's arrangement (quoted above) stays. A changed line changes in all its places.
The canonical token order of `serializeHudElement` decides a line's spelling if one above differs from it.

### Public API sketch

No new or changed function. The comments above `hud_element_1` and `spectator_element_1` in `game_config.hpp`, and `defaultHudLines()`'s builder comments, describe the new lines.

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` at 1735a13c6: `config/game_config.hpp` (`//src/unbound/config:config`) has 146. Only default strings change.

Files: `configs/default.hud.cfg`, `game_config.hpp`, `hud_layout.cpp`, `app/main.cpp`, a new `tools/scene_viewer/scenes/hud_d_spectator.sh`, and the test file `hud_state_test.cc`.
That is 6 files, about 60 to 90 coder turns including the critic's rounds.

### Derived data

- The three copies of the shipped lines change together.
- `fitHudLines`' fixed point at 1280x720 stays: the new player lines carry names no rule uses.
- No sim, wire or snapshot change.

## Acceptance criteria

1. `configs/default.hud.cfg`, `GameConfig{}` and `defaultHudLines()` hold the lines above, or their critic-adjusted versions, and `//configs:shipped_hud_test` passes.
2. Every shipped line is canonical: parse then serialize returns it.
3. Spectator layout, resolved with `resolveFollowElement` for no followed team, team 1 and team 2, at 1280x720 and 1536x864: no two enabled elements that share no `group` overlap, and every sized element keeps at least 8 px to the screen border.
4. Player layout, resolved for no followed team, team 1 and team 2, at the same sizes: the same two statements, with a six-row weapons backdrop. Unfitted and fitted.
5. The spectator layout's `score`, `minimap`, `eventlog`, `queue`, `banner`, `match_strip`, `fps` and `ping` lines equal the player layout's lines of the same name.
6. `hud_d_spectator.sh` writes the batch described below.
7. `bazel test //...` is green.

**The scene batch** (`hud_d_spectator.sh`, shaped like `hud_b_layout.sh`, output directory as first argument). For each of 1280x720 and 1920x1080, with `--match`, `--playback 60/300`, `--spectator-rows 8` and one timer row for each of `offense1`, `defense1`, `offense2` and `defense2`:
- `--spectator-hud`, `--ego-team 1` and `2`, with the light and the heavy suit, `--camera third`;
- `--hud default --pov-hud`, `--ego-team 1` and `2`, with the heavy suit, `--camera first`.

Its header says what correct looks like: the stack under the followed team's list, the speed bar beside it, no text cut or overlapping, every weapon name readable at 1280x720.
The viewer does not draw the chat window, so the batch leaves its place empty.

## Test contract

- **Overlap and border** (criteria 3 and 4): `DefaultSpectatorLayoutTest.NoTwoElementsOverlap...` gains the same-group exemption and the three followed-team cases. A new case does the same for the player layout.
- **Mirroring:** for team 2, the stack, speed bar and chat rects are the team-1 rects mirrored about the screen's vertical centre line. The lists, timers, timeline, transport and speed dial do not move.
- **Arrangement**, as relations for team 1:
  - each team's timers lie below that team's list, within its x range;
  - the status box lies below team 1's timers and above the weapons box;
  - the speed bar lies between the stack and the timeline in x;
  - in the player layout, `pov_team` ends left of `speed_r`, and the three playback elements lie below `pov_team` and above the six-row weapons backdrop.
- **Without a followed team,** no `when=follow` element is enabled in either layout.
- **Capacity:** `playerListCapacity` of all three shipped lists is at least 8 at 1280x720.
- **Shared elements:** criterion 5, by name.
- **Smoke:** the shell fixture of `frame_assembly_test.cc`, with `GameConfig{}`'s lines, a third-person follow of a team-2 agent and an active playback. `drawn_layout` has `pov_team` enabled with team 2. A press on its first row gives `follow_agent`, and a press on the middle of `pov_transport` pauses.
- **Must not be tested:** exact offsets, sizes and fonts beyond these relations.

## Playtest steps

`P-SPEC-03`, the spectator HUD in motion.
- **Settings:** `./play --host` with a fresh `configs/` (the default hud file), `game_mode = ctf` on `dangerous_crossing_ta`, `spectator_rewind_buffer = true`, 1280x720 windowed and then 1920x1080. A second client `./play --connect 127.0.0.1` plays, first on team 1 and then on team 2. The host spectates (8 on the spawn screen).
- **Do:** follow the second client in free look, then first person, then free fly. Type a chat line in each. Let the second client call a grab route by voice, change weapons and ski.
- **Correct:**
  - Free look: health, weapons and speed sit under the followed player's own team list, and the chat window is on the other side, with its lines and input field readable.
  - The route call counts down only under the caller's team.
  - First person: the player HUD, plus the team list, a short timeline, buttons and speed dial at the right.
  - Clicking a name follows that player, and clicking the timeline jumps, in both views.
  - Weapon names and health values are readable at 1280x720 from a normal seating distance.
- **Wrong:** a panel covers another, the chat covers the stats, the call shows under the wrong team, or a click in first person does nothing.
- **Over-corrected:** the middle of the picture is crowded, so the followed fight is hard to watch.

It supersedes P-REP-06's first line and its "720p and 1080p nothing overlaps" line (the tests and the scene batch cover both). The rest of P-REP-06 stays.

## Sequencing

1. `defaultHudLines()`, `GameConfig`'s defaults and `configs/default.hud.cfg` together, plus the overlap test's group exemption. Test `//configs/...`, `//src/unbound/render:hud_layout_test` and `//src/unbound/shell:hud_state_test`.
2. `app/main.cpp`: the timers' team argument.
3. `hud_d_spectator.sh`. Run it and look at every picture before handing over.
4. `bazel test //...`.

It needs H1, H1b, H1c and H2a merged. It shares `main.cpp` with L1b and K2c, in different lines.

## Open questions

None.

## Ready checklist (planner)

- [x] No new function.
- [x] Numbers: derived from the default layout's margins (8 px), H2a's row sizes and the list geometry, recomputed for every rectangle above.
- [x] Every "Current state" claim is cited from code read at 1735a13c6; H1, H1b, H1c and H2a from their plans.
- [x] Geometric premise: `probes/spectating-1/` (BASE 54295134d) resolved this plan's own lines at 1280x720, 1536x864, 1280x1024 and 2560x1080 for no followed team, team 1 and team 2, timeline clocks included: 0 overlaps and 0 elements closer than 8 px to the border in both layouts. Its sanity lines passed (today's two layouts also give 0). Clock widths are an estimate of half an em per character. The probe places the lines as authored; `fitHudLines` was not run.
- [x] Playtest step `P-SPEC-03` is free on the branch; the superseded lines are named.
- [x] No new dependency edge.
- [x] Blast radius filled.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
