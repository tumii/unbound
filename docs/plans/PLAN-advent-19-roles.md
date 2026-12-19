# PLAN-advent-19-roles: offense, defense and on-flag beats for video 19

Status: ready
Pair: low
Backlog source: docs/backlog/advent-19-scoring.md (runway `docs/plans/PLAN-RUNWAY-advent-19.md`, piece 6b)
Concept sources: none (role points are code tables, see the runway's "Facts"; no `guidance/` row or deviation covers them)
Owner of the plan: planner + developer. Coder and reviewer read it; the orchestrator trims it as sections land.

## Goal

The three short role examples of video 19, on 6a's katabatic_ta 7v7 cast, each in its scorer's first-person view. Each scored beat is checked against the scene_replay trace and written to a step file for piece 7's "+X" callouts.
- **Offense:** Vex walks over the team-1 stand without a grab call. 740 ms later the Clear Maul kills the HoF Bastion on the stand (+80). Maul's timer box shows Wisp's "West to East in 40".
- **Defense:** the MD Warden does four beats:
  - he spots Vex with his laser (+10);
  - he kills the Clear Maul (+32);
  - Vex's grab then pays Warden for that kill (+50);
  - he kills Vex just after the grab (+272) and returns the flag (+100).
- **On flag:** Bastion kills the outbound Vex just after the grab (+220), and Warden returns the flag (+100).

Developer decisions of 2026-12-19 (runway):
- the offense kill comes just after an uncalled grab;
- defense and on flag are two scenes;
- victims start at low armor.

Draft:
- "Offense: enrich that scene with a heavy HoF near the flag and a Clear killing it (only show last 1s of that) with no clock running and close to the capture"
- "Defense: add a MD, that spots the capper (gets points), kills the Clear (gets points), kills the capper shortly after grab (gets points) and returns the flag (gets points)"
- "on Flag: ... have the hof kill the outbound capper instead and have the MD do the return"
- "add a second clock on the offense videos of another capper that announces also the direction, (West to East in 40)"

## Scope

- In, all under `tools/capture/advent/19/`:
  - `scene_lib.sh`: one new function, `scene19_expect_event_step`.
  - New `roles.sh`: three scenes, their checks and step files, three captures and five stills.
  - Three new tracks: `r_pov0.track.ubd`, `r_pov2.track.ubd`, `r_pov9.track.ubd`.
  - `README.md`: a "Roles" section.
- Out:
  - `lesson.json`, the callout texts and the trims (piece 7).
  - Moving 6a's cast into `scene_lib.sh` (follow-ups).
  - Any C++ change.

## Current state

- `scene_lib.sh` (after 6a) has eight functions, including:
  - `scene19_expect_step NAME AGENT DELTA FROM TO`: AGENT's first score change, written to `NAME.step`;
  - `scene19_cap_hud`: HUD set `cap`, which is `ego` plus the offense timer box.

  The cast is in `capper.sh` (`CAST`, `roles`). The 6a README has the cast table.
- Trace (`scene_replay_run.hpp`; line formats `tools/scene_viewer/scene_runner.cpp:611-680`):
  - A tick block opens with `tick `. Then come the world lines, among them `event death <killer> <victim>` and `event flag <kind> <agent> <flag_team> <agent_team>`. Then the `voice` lines, then the `score` lines.
  - `score` is printed for every row on the first tick, afterwards only when a row changes.
  - Recording ms = 10 × (number of `tick ` lines up to the line − 1), as `scene19_expect_step` counts.
- Scoring (`rules/match_stats.hpp` rules 2g, 3b, 4a+, 5c; `rules/role_points.hpp`; `scoreboardScore` adds `extra_points_milli / 1000`, truncating; ctf pays 10 per kill and 100 per return):
  - **Offense kill near the enemy flag:** 20, plus 50 within 5 s after an own grab.
  - **Defense:**
    - kill of an enemy offense: 10;
    - kill of an enemy capper: 100;
    - a kill up to 5 s before an enemy stand grab: 50, paid on the grab's tick;
    - an enemy kill within 5 s after an enemy grab: 50.
  - **On flag:** kill near the own flag 20; the partner role (defense ↔ on flag) gets 60 % of the other's rows.
  - **Base, every role:** carrier kill 100, spot of a capper 10.
  - **Damage points:** 0.01 per hitpoint near a flag, folded in as thousandths. A kill's step can carry a damage remainder, and lone +1 steps appear on damage ticks.
- Wrist-laser spot (`physics/world_state.hpp` marker pass, `rules/spotting.hpp`): the spotter's `look.laser_mark` is the first agent hit by the ray from its eye along its aim. A teammate standing in that ray takes the mark, and nothing is spotted.
- **Probes** (BASE `8240e410a`; sanity passed in both rounds: capper.sh's `c_walk` gives `780 score 1 300`):
  - `probes/advent-19-6b-1/` (script `probe.patch`, trace output `output.txt`, stills `off_*.png`, `def_*.png`) ran r_offense, r_defense and r_onflag. Every beat landed except the spot.
    - The ego Bastion stood 0.27 m off the line from Warden's eye to Vex at 300 ms, so the laser marked a teammate.
    - The variants "a" (keep `aim_at` and walk) and "b" (`look`, then walk) gave identical traces; the plan uses "a".
  - `probes/advent-19-6b-2/` moved Bastion to F1 − 6 m p for r_defense only. Now `190 score 2 10` is the spot, and the later steps are unchanged.
  - Measured (recording ms, scorer's step on that tick):

    | scene | event | ms | scorer | step |
    |---|---|---|---|---|
    | r_offense | `voice 8 VREQ8` | 0 | – | – |
    | r_offense | `event flag grabbed 1 1 2` | 1620 | Vex (1) | +300 |
    | r_offense | (damage) | 2150 | Maul (9) | +1 |
    | r_offense | `event death 9 0` | 2360 | Maul (9) | +80 |
    | r_offense | (damage) | 2440 | Maul (9) | +1 |
    | r_defense | (spot) | 190 | Warden (2) | +10 |
    | r_defense | `event death 2 9` | 990 | Warden | +32 |
    | r_defense | `event flag grabbed 1 1 2` | 1620 | Warden | +50 |
    | r_defense | `event death 2 1` | 2060 | Warden | +272 |
    | r_defense | `event flag returned 2 1 1` | 3420 | Warden | +100 |
    | r_onflag | `event flag grabbed 1 1 2` | 1620 | Vex | +300 |
    | r_onflag | `event death 0 1` | 2060 | Bastion (0) | +220 |
    | r_onflag | `event flag returned 2 1 1` | 3420 | Warden | +100 |

  - Each step recomputed from the rules:
    - 80 = 10 + 20 + 50;
    - 32 = 10 + 10 + 12 (60 % of 20) + damage remainder;
    - 272 = 10 + 100 (carrier) + 100 (capper) + 12 + 50;
    - 220 = 10 + 100 (carrier) + 60 (60 % of 100) + 20 + 30 (60 % of 50).
  - Stills of round 1:
    - `off_1900.png` (Maul's view, `cap` HUD): the timer box reads "Wisp … west to east 39s" (faint, as in 6a), and the game's line "(30 km/h) Vex grabbed [CORE FLAG]" shows.
    - `def_300.png`: Warden's laser beam reaches Vex.

## Design

### `scene_lib.sh`: `scene19_expect_event_step`

Header entry, verbatim (and the header's "eight functions" becomes nine):

```bash
# scene19_expect_event_step NAME AGENT EVENT TAG DELTA FROM_MS TO_MS: AGENT's score step on the
#   tick of the first line of $scene19_out/NAME.trace equal to EVENT (a whole line, e.g.
#   "event death 2 9"): the AGENT score printed in that tick's block minus the last AGENT score
#   printed before that block (0 when the block prints none). A line's recording ms is
#   10 x (number of "tick " lines before it - 1). Passes when the step is DELTA and the tick's
#   ms lies in FROM_MS..TO_MS (inclusive): writes "<ms> <delta>" to $scene19_out/NAME.TAG.step
#   and prints "SCRIPT: scene NAME: TAG: agent AGENT +<delta> at <ms> ms". Otherwise exits 1
#   with "SCRIPT: scene NAME: TAG: agent AGENT steps <delta> at <ms> ms, expected DELTA in
#   FROM_MS..TO_MS", or "SCRIPT: scene NAME: TAG: no line 'EVENT'" when the trace has none.
```

It is one `awk` pass in the style of `scene19_expect_step`:
- count ticks;
- keep the last printed score of AGENT;
- at the first EVENT line, freeze that value as the base and note the tick;
- inside that tick's block, a `score AGENT <s>` line gives the step s − base;
- the next `tick ` line ends the block, and a block without such a line gives step 0.

### Tracks

Each one is a single key after a `#` comment that names the scene:
- `r_pov9.track.ubd`: `pov @0 9` (Maul, r_offense).
- `r_pov2.track.ubd`: `pov @0 2` (Warden, r_defense).
- `r_pov0.track.ubd`: `pov @0 0` (Bastion, r_onflag).

### `roles.sh`

- `set -euo pipefail`, then a header comment in `capper.sh`'s style.
- `source scene_lib.sh`, `scene19_setup roles`, `scene19_cap_hud`.
- `ROLES_CHECKS_ONLY=1` stops after the checks and step files.

The scene function, verbatim from the probe (6b-2's `run_scene`, with output through `scene19_run`):

```bash
# roles_scene NAME UNTIL VEX WARDEN MAUL [extra args...]; the ego's spawn is $EGO_XY, default
# Bastion's post F1 + 6 m p.
roles_scene() {
    local name=$1 until=$2 vex=$3 warden=$4 maul=$5
    shift 5
    scene19_run "$name" --map katabatic_ta --mode ctf --until "$until" \
        --spawn-xy "${EGO_XY:--317294,-536073}" --suit heavy --ego-team 1 --name Bastion \
        --agent "$vex" --agent "$warden" \
        --agent "suit=medium,team=1,x=-308385,y=-547974,name=Sentry" \
        --agent "suit=medium,team=1,x=142741,y=165384,name=Raid" \
        --agent "suit=medium,team=1,x=159413,y=154336,name=Breach" \
        --agent "suit=light,team=1,x=128981,y=126516,name=Dart" \
        --agent "suit=light,team=1,x=120645,y=132040,name=Flint" \
        --agent "suit=light,team=2,x=173173,y=193204,name=Wisp" \
        --agent "$maul" \
        --agent "suit=medium,team=2,x=-277692,y=-514329,name=Cleave" \
        --agent "suit=medium,team=2,x=180314,y=218463,name=Keep" \
        --agent "suit=medium,team=2,x=193652,y=209625,name=Bulwark" \
        --agent "suit=heavy,team=2,x=189223,y=206562,name=Anvil" \
        --role 0=on_flag --role 1=capper --role 2=defense --role 3=defense --role 4=offense \
        --role 5=offense --role 6=capper --role 7=capper --role 8=capper --role 9=offense \
        --role 10=offense --role 11=defense --role 12=defense --role 13=on_flag "$@"
}
```

Variables:

```bash
WARDEN="suit=medium,team=1,x=-321723,y=-539136,name=Warden"
WARDEN_GUN="suit=medium,team=1,x=-321723,y=-539136,slot=2,name=Warden"
MAUL="suit=medium,team=2,x=-302700,y=-497757,name=Maul"
VEX15="suit=light,team=2,x=-304006,y=-526883,yaw=-123.53,pitch=0,armor=10,shield=0,name=Vex"
```

Positions and weapons:
- VEX15 is F1 + 15 m u, the plateau's edge. Walking at 30 km/h, Vex grabs at 1620 ms (probe 6a-1's 15 m walk: tick 162).
- `slot=2` is the chaingun_s of the medium and heavy default loadouts (`unbound/game/loadout.hpp` `defaultLoadout`).

**The scenes**, exactly the probed arguments:

- `r_offense`: Maul at F1 + 9 m u + 3 m p, 9.5 m from Bastion.

  ```bash
  roles_scene r_offense 3500 "$VEX15" "$WARDEN" "suit=medium,team=2,x=-309821,y=-530227,slot=2,name=Maul" \
      --armor 5 --shield 0 --speed 1=30 --do 1:move:f:4000@0 --voice 8=VREQ8@0 \
      --do 9:aim_at:0@0 --do 9:fire_hold:1000@1700
  ```

  - Bastion has 5 % armor and no shield.
  - Wisp's `VREQ8` is the capper menu path To East (`E`), From West (`Q`), 8 × 5 s = 40 s.
  - Vex makes no grab call.

- `r_defense`: Bastion moves to F1 − 6 m p, off Warden's laser line. Maul stands at F1 + 6 m u + 6 m p with 5 % armor and no shield, 11.2 m from Warden.

  ```bash
  DEF=(--speed 1=30 --do 1:move:f:4000@0 --do 2:aim_at:1@0 --do 2:laser:300@100
      --do 2:aim_at:9@500 --do 2:fire_hold:600@600 --do 2:aim_at:1@1300 --do 2:fire_hold:600@1750
      --do 2:move:f:2500@2500)
  EGO_XY=-307290,-542701 roles_scene r_defense 5000 "$VEX15" "$WARDEN_GUN" \
      "suit=medium,team=2,x=-313979,y=-531071,armor=5,shield=0,name=Maul" "${DEF[@]}"
  ```

  Once Vex is dead, Warden keeps the `aim_at` of Vex and walks forward onto the dropped flag. In probe 6b-2 the flag dropped at (−313513, −541180), and Warden reached it at 3420 ms.

- `r_onflag`:

  ```bash
  roles_scene r_onflag 5000 "$VEX15" "$WARDEN_GUN" "$MAUL" --slot 2 --speed 1=30 \
      --do 1:move:f:4000@0 --do 0:aim_at:1@1500 --do 0:fire_hold:800@1750 --do 2:aim_at:1@1500 \
      --do 2:move:f:2500@2500
  ```

**Checks**, after all three scenes and before any capture. Windows are the probed ms ± 100.

| scene | check | writes |
|---|---|---|
| `r_offense` | `scene19_expect_trace r_offense "voice 8 VREQ8"` | – |
| `r_offense` | `scene19_expect_event_step r_offense 1 "event flag grabbed 1 1 2" grab 300 1520 1720` | `r_offense.grab.step` |
| `r_offense` | `scene19_expect_event_step r_offense 9 "event death 9 0" kill 80 2260 2460` | `r_offense.kill.step` |
| `r_defense` | `scene19_expect_step r_defense 2 10 90 290` (the spot is Warden's first step) | `r_defense.step` |
| `r_defense` | `scene19_expect_event_step r_defense 2 "event death 2 9" clear 32 890 1090` | `r_defense.clear.step` |
| `r_defense` | `scene19_expect_event_step r_defense 2 "event flag grabbed 1 1 2" grab 50 1520 1720` | `r_defense.grab.step` |
| `r_defense` | `scene19_expect_event_step r_defense 2 "event death 2 1" capper 272 1960 2160` | `r_defense.capper.step` |
| `r_defense` | `scene19_expect_event_step r_defense 2 "event flag returned 2 1 1" return 100 3320 3520` | `r_defense.return.step` |
| `r_onflag` | `scene19_expect_event_step r_onflag 0 "event death 0 1" capper 220 1960 2160` | `r_onflag.capper.step` |
| `r_onflag` | `scene19_expect_event_step r_onflag 2 "event flag returned 2 1 1" return 100 3320 3520` | `r_onflag.return.step` |

No fallbacks: the arguments are the probe's. A failing check means the code moved under the scene; stop and report.

**Captures** (HUD set `cap`, recording ms). The windows leave piece 7 room to trim; the draft wants only the last 1 s before the offense kill.

| capture | scene | track | from–to | beats inside (ms) |
|---|---|---|---|---|
| `r_offense` | `r_offense` | `r_pov9` | 1300–2800 | grab 1620, kill 2360 |
| `r_defense` | `r_defense` | `r_pov2` | 0–3700 | spot 190, Clear kill 990, grab 1620, capper kill 2060, return 3420 |
| `r_onflag` | `r_onflag` | `r_pov0` | 1300–3700 | grab 1620, kill 2060, return 3420 (Warden's, seen from Bastion if in view) |

Stills (video ms):
- `r_offense 1000`: Maul's view at recording 2300, just before the kill, with Wisp's timer row.
- `r_defense 300`: the laser on Vex.
- `r_defense 2100`: just after the capper kill.
- `r_onflag 800`: recording 2100, just after the kill.
- `r_onflag 2200`: recording 3500, after the return.

**README.md**: a "Roles" section after "Capper", in the same style:
- how to run;
- the cast differences from 6a's table (Maul's and Bastion's positions per scene; armor, shield and slot staging);
- the per-scene arguments;
- the check table with the run's printed lines;
- the step file names and their format;
- the captures with measured raw lengths (ffprobe);
- the stills.

### Public API sketch

No C++ API. The script contract is `scene19_expect_event_step`'s header entry above.

### Blast radius

- No Bazel target; 0 dependents.
- Files: `scene_lib.sh` and `README.md` (edits); `roles.sh` and three tracks (new). One directory.
- The three scenes took 12–14 s together in the probes. The captures add 1.5–3.7 s of footage each.
- About 40–60 coder turns.

### Derived data

None in the game.
The nine step files (`r_*.step`, `r_*.*.step`) under `generated/advent/19/` are new outputs, regenerated by each `roles.sh` run.

## Acceptance criteria

- `ROLES_CHECKS_ONLY=1 tools/capture/advent/19/roles.sh` exits 0, with every check in the table passing. The README's Roles section records its printed step lines.
- `BOARDS_CHECKS_ONLY=1 boards.sh` and `CAPPER_CHECKS_ONLY=1 capper.sh` still pass (`scene_lib.sh` changed).
- `generated/advent/19/` holds `r_offense.mp4`, `r_defense.mp4` and `r_onflag.mp4` (1536x1080, with an audio stream; raw lengths in the README) and the five stills.
- The art critic judges the five stills:
  - first-person view with crosshair;
  - `r_offense_1000`: the timer box at the top centre holds a row ending in a seconds count, and Bastion is in front of the view;
  - `r_defense_300`: a laser beam from the view's left arm to Vex.

  The faint timer text is the game's known look (runway) and no finding.

## Test contract

No C++ and no Bazel test; the tester has nothing to add.
The script's checks are the contract:
- the exact step per beat;
- each beat's time window;
- the VREQ8 call in the trace.

Do not test the cast positions or the capture files.

## Playtest steps

None. The developer judges the footage in piece 7's render.

## Sequencing

1. `scene_lib.sh`: `scene19_expect_event_step` and its header entry. Run `BOARDS_CHECKS_ONLY=1 boards.sh` and `CAPPER_CHECKS_ONLY=1 capper.sh` (both must still pass). Commit "Advent 19: scene_lib event step check".
2. `roles.sh` and the three tracks. Run `ROLES_CHECKS_ONLY=1 tools/capture/advent/19/roles.sh`. Commit "Advent 19: role scenes and checks".
3. Captures and stills (needs a display; run `roles.sh` outside the sandbox), then the README section with measured lengths. Commit "Advent 19: role captures".

## Open questions

None.

## Out of scope / follow-ups

- The cast lives in `capper.sh` and `roles.sh` twice. A later cleanup could move it into a `scene_lib.sh` function, once piece 7 has shown which shots stay.
- Piece 7 places callouts from the step files:
  - Offense shows +80; the +1 damage steps are not shown.
  - Defense shows +10, +32, +50 (at the grab, for the earlier kill), +272 and +100.
  - On flag shows +220, then Warden's +100.

## Ready checklist (planner)

- [x] No C++ API; the new function's contract is written out.
- [x] Every step number and time is measured (probes 6b-1 and 6b-2, sanity passed both rounds) and recomputed from `rules/match_stats.hpp` and `role_points.hpp`.
- [x] Every "Current state" claim is cited from code or probe output.
- [x] The scenes are exactly the probed arguments; no unprobed position remains.
- [x] Times are multiples of 10 ms; no "with tests" in coder steps; each step runs alone.
- [x] Blast radius: no target. Open questions empty.
