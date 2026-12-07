# PLAN-advent-02-redo: a shared capture config with ego and spot HUD sets, first-person quick midair kills, the pillar anchor in the 02 shenanigans

Status: ready
Pair: low
Backlog source: docs/backlog/improve-advent-videos-2-4.md, "video 02":
> midair a friend can keep shooters perspective for the first two shots. Why is there no ego hud drawn?
> shenanigans: extend the video to two seconds before what is shown (going up to 30s exactly), this way we should see that the pillar was used as an anchor (and showcase that part of the physics)

Concept sources: none (capture scripts, camera tracks and HUD sets only)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 3 of the advent 02–04 redo (list in `PLAN-advent-ad-card.md`). `PLAN-advent-03-redo.md` and `PLAN-advent-04-redo.md` wait for its step 1 (`config.sh`). Its renders (step 4) wait for `PLAN-replay-follow-hud-debris.md`, because the `ego` set's minimap and compass draw in a replay POV only after that plan.

## Goal

- Every first-person (POV) shot of video 02 draws the shooter's own HUD (the developer's answer: "every POV shot").
- The two quick midair kills stay in the shooter's first person through the kill.
- The 02 shenanigans clip starts 2 s earlier, so the rope's wrap round the pillar is seen.
- One shared helper writes the capture config and the HUD sets, for 02, 03 and 04.

## Scope

- In:
  - New `tools/capture/advent/config.sh`.
  - `tools/capture/advent/02/gameplay.sh`: uses it, and the `ego` set for its three POV captures.
  - `tools/capture/advent/02/gameplay_q1.track` and `gameplay_q2.track`: no `pose` key.
  - `tools/capture/advent/02/shenanigans.track`: a fixed eye from 498600.
  - `tools/capture/advent/shenanigans.sh`: only the 02 range and its header line.
  - `tools/capture/advent/SHENANIGANS.md`: the 02 row and the 02 stills.
  - `tools/capture/advent/02/README.md`: the new HUD and shots.
  - Close issue 26-12-06-25: delete `docs/issues/low-26-12-06-25-advent-quick-kill-eyes-look-down.md` and the `# ISSUE 26-12-06-25` lines in the two q tracks. The orchestrator rewrites the PLAYTEST.md line that names it (`docs/PLAYTEST.md:2003`).
- Out:
  - `02/feature.sh` and its tracks: a third-person follow and no POV shot, so it keeps its config block.
  - The 03, 04 and 05 scripts: 03 and 04 move to `config.sh` in their own plans.
  - The `shenanigans.sh` config block (`PLAN-advent-04-redo.md` moves it to `config.sh`).
  - `series.json` and the final assembly (`PLAN-advent-ad-card.md`, then `PLAN-RUNWAY-advent-videos.md`).

## Current state

- `02/gameplay.sh` builds `generated/advent/02/config` inline:
  - it copies `configs/default.*.cfg`, `no.hud.cfg`, `pov.hud.cfg` and `video.hud.cfg`;
  - it writes `player.<kind>` from `default.<kind>` with `self_view = high`;
  - it writes `killfeed.hud.cfg` = `video.hud.cfg` with the `score` and `announce` elements blanked (`sed -E 's/^((hud|spectator)_element_[0-9]+ = )type=(score|announce) .*/\1/'`).
- `02/gameplay.sh` runs four captures, all with `--capture-hud killfeed`:
  - `gameplay_q2`: raindance TA replay 204524, 216390–218410;
  - `gameplay_q1`: drop replay 211148, 330110–332120;
  - `gameplay_b_lead`: drop replay 211148, 207700–210160, track `pov @207700 1`, `speed @209900 50 ramp 100`;
  - `gameplay_b`: the disc ride and orbit, 30 fps, 210165–211055.
  - So no POV shot draws a player HUD: the killfeed set keeps only the event log. This answers the draft's "why is there no ego hud".
- `gameplay_q1.track`: `pov @330110 1`, then `pose @330810 eye -48602,84548,20554 at -47854,72571,17554 fov 60`. Kill at 331090.
- `gameplay_q2.track`: `pov @216390 1`, then `pose @217090 eye 24790,612381,108568 at 24898,624381,105568 fov 60`. Kill at 217390.
- Both carry `# ISSUE 26-12-06-25 the fixed eye looks down, ...`.
- `gameplay_edit.json` cuts q2 100–1920, q1 100–1910, b_lead 1093–2660, b 0–1933 and b 2100–3000. Both quick kills lie inside their cut windows (kill − capture start = 1000 ms and 980 ms).
- `configs/pov.hud.cfg` element types:
  - `hud_element_1..20`: ping, fps, panel, bar×5, panel, weapons, chat, crosshair, debug_vectors, minimap, keymap, score, compass, announce, eventlog, voice_menu.
  - `spectator_element_1..15`: panel, bar×5, panel, weapons, chat, crosshair, minimap, score, compass, announce, eventlog.
  - The kill feed is the `eventlog` element.
- `shenanigans.sh`:
  - 02 is `from=500600 to=506100`, header line `# - 02: tumi swings imot round on a tether hooked to imot (500600 to 506100, 5.50 s);`;
  - HUD `no`.
  - Its config block writes only when `no.hud.cfg` is missing.
- `02/shenanigans.track`: `orbit @500600 1 radius 26000 height 10000 rate 20 phase 40 fov 70`.
- `SHENANIGANS.md`: row `| 02 | ... | 500600–506100 | 5.50 s |`; stills `still 02 33 01_swing`, `still 02 166 02_swing`, `still 02 298 03_swing` (fractions 0.1/0.5/0.9 of 331 frames).
- Probe `generated/probe/advent-redo-3/` (BASE `92763ec`), drop replay 214646:
  - At 498600 tumi (id 1) is at (−116.8, 4.0, 6.0) m, in rope phase 2 hooked to imot at (−112.5, 17.0, 7.8) m, with no pivot.
  - The rope wraps structure 25 (the pillar at (−110, 0) m) from 499800 to 500000: one pivot, wrapped angle 213011 → 27979 µrad.
  - A capture with `look_at @498600 1 eye -139200,17200,16000 fov 70` and HUD `no` shows the pillar, tumi, imot and the rope in every sampled frame (0, 30, 60, 90, 120 of 127: `eye02_*.png`). Frame 90 shows the rope bent at the pillar.
- Lengths: `final/02.mp4` is 28.47 s today (ad 2500 ms). With `PLAN-advent-ad-card.md`'s `ad_ms` 4000 it becomes 29.97 s (the assembly length is 6900 ms plus the sections plus the ad's extra 1500 ms).

## Design

### `tools/capture/advent/config.sh`

Sourced, not run. Defines one function. Header comment as the sketch.

```bash
# advent_config DIR: writes the capture config directory DIR for the advent scripts.
#   Copies configs/default.*.cfg, configs/no.hud.cfg, configs/pov.hud.cfg and configs/video.hud.cfg;
#   writes player.<kind> (default.<kind> with self_view = high) and three HUD sets:
#   - killfeed.hud.cfg: video.hud.cfg without its score and announce elements (event log only);
#   - ego.hud.cfg: pov.hud.cfg's player layout without ping, fps, debug_vectors, keymap, score,
#     announce, voice_menu and chat, and with no spectator element but the event log;
#   - spot.hud.cfg: as ego, but the player layout keeps chat (the spot callout) and the spectator
#     layout is pov.hud.cfg's.
#   Overwrites every file each call. Blanked elements keep their key ("hud_element_N = "), so each
#   set still has all 64 hud_element and 64 spectator_element lines.
advent_config() { ... }
```

The three seds, verbatim:

```bash
sed -E 's/^((hud|spectator)_element_[0-9]+ = )type=(score|announce) .*/\1/' \
    configs/video.hud.cfg > "$dir/killfeed.hud.cfg"
sed -E -e 's/^(hud_element_[0-9]+ = )type=(ping|fps|debug_vectors|keymap|score|announce|voice_menu|chat) .*/\1/' \
    -e 's/^(spectator_element_[0-9]+ = )type=(panel|bar|weapons|chat|crosshair|minimap|score|compass|announce) .*/\1/' \
    configs/pov.hud.cfg > "$dir/ego.hud.cfg"
sed -E 's/^(hud_element_[0-9]+ = )type=(ping|fps|debug_vectors|keymap|score|announce|voice_menu) .*/\1/' \
    configs/pov.hud.cfg > "$dir/spot.hud.cfg"
```

- `spot` was the set of probe `advent-redo-3`'s turret capture: `./play` accepted it, and its gates logged.
- `ego` has the same form with two more blanked types.

### 02 gameplay

- `gameplay.sh`: `source tools/capture/advent/config.sh` and `advent_config "$config"` replace the inline block.
- `gameplay_q2`, `gameplay_q1` and `gameplay_b_lead` use `--capture-hud ego`.
- `gameplay_b` (free orbit camera) keeps `killfeed`.
- Capture ranges, `gameplay_edit.json` and `gameplay_b*.track` are unchanged.
- `gameplay_q1.track` becomes:
  ```
  # Drop replay 12-02 21:11, agent 1's 48.3 m midair disc kill on agent 0: fire 330710, round end 331020, kill 331090.
  # Agent 1's first person through the fire and the kill.
  pov     @330110 1
  ```
- `gameplay_q2.track` becomes:
  ```
  # Raindance TA replay 12-02 20:45, agent 1's 47.0 m midair disc kill on agent 0: fire 216990, round end 217310, kill 217390.
  # Agent 1's first person through the fire and the kill.
  pov     @216390 1
  ```
- The header comment of `gameplay.sh` and `02/README.md` say the quick kills are first person throughout, and that the POV shots draw the `ego` set.

### 02 shenanigans

- `02/shenanigans.track`:
  ```
  # Drop replay 12-02 21:46, agent 1 (tumi) swings agent 0 (imot) round on a 13.8 m tether hooked to imot: the rope wraps the pillar at (-110.0, 0.0) m from 499800 to 500000, revolutions complete at 503200 and 505200.
  # A fixed eye 26 m from tumi and 10 m above him, on the side away from the pillar, while the rope catches on the pillar.
  look_at @498600 1 eye -139200,17200,16000 fov 70
  # An orbit round tumi, 26 m out and 10 m up, so imot stays in frame while the view turns. Phase 40 sweeps the eye from 40 to 150 degrees, on the far side of tumi from the pillar, so the clipped eye is not pulled into tumi and the pillar does not hide imot.
  orbit   @500600 1 radius 26000 height 10000 rate 20 phase 40 fov 70
  ```
  At 500600 the camera jumps from the fixed eye (about 150° round tumi) to the orbit's start (40°). That is the clip's one cut, on purpose.
- `shenanigans.sh`: `02) from=498600 to=506100 ;;`, and the header line ends with `(498600 to 506100, 7.50 s);`.
- `SHENANIGANS.md`:
  - The 02 row reads `498600–506100 | 7.50 s`, and its text names the pillar wrap.
  - Stills for 451 frames: `still 02 78 00_pillar` (499900), `still 02 45 01_swing`, `still 02 226 02_swing`, `still 02 406 03_swing`.
  - The frame count sentence says 451 (02), 331 (05).

### Lengths

- 02 sections: the shenanigans section grows by 2.00 s (5.50 → 7.50). Feature and gameplay are unchanged.
- The assembled 02 is 29.97 + 2.00 = 31.97 s, inside the developer's 30 ± 2 s.
- If the assembled `final/02.mp4` measures over 32.00 s, the 02 start moves to 498700 in both `shenanigans.sh` and the `look_at` key, and the still frames shift by −6. That is the only allowed fallback.
- The assembly itself is run by `PLAN-RUNWAY-advent-videos.md`'s last step.

### Blast radius

| changed file | target | `rdeps` |
|---|---|---|
| `tools/capture/advent/config.sh` (new) | none (shell) | 0 |
| `02/*.track`, `02/gameplay.sh`, `shenanigans.sh` | none (shell, data) | 0 |
| `SHENANIGANS.md`, `02/README.md` | docs | 0 |

- Size: 8 files plus 1 deleted issue, no C++.
- About 25–40 coder turns, most spent waiting for captures.

### Derived data

- Regenerated, not committed: `generated/advent/02/{gameplay_q1,gameplay_q2,gameplay_b_lead,gameplay,shenanigans}.mp4`.
- The `final/02.mp4` assembly belongs to the runway's last step.

## Acceptance criteria

- `bash -c 'source tools/capture/advent/config.sh; advent_config "$TMPDIR/c"'` writes `killfeed.hud.cfg`, `ego.hud.cfg` and `spot.hud.cfg`. Each has 64 lines matching `^hud_element_[0-9]+ = ` and 64 matching `^spectator_element_[0-9]+ = `.
  - In `ego.hud.cfg` no line names `type=chat`, `type=ping` or `type=score`. The only spectator element left is `eventlog`.
  - `spot.hud.cfg` keeps `hud_element_11 = type=chat`.
  - The coder pastes these counts into the commit message.
- `tools/capture/advent/02/gameplay.sh` runs clean. Stills in `generated/advent-02-redo/` (named in the commit message):
  - `gameplay_q1.mp4` and `gameplay_q2.mp4` at 0.5 s and 1.2 s: first person, with crosshair, bars, weapons, minimap (top left) and compass drawn.
  - `gameplay_b_lead.mp4` at 2.0 s: the same HUD.
  - `gameplay.mp4` at 1.2 s, in q2's window (it opens the edit): the victim's kill is seen from the shooter.
- `tools/capture/advent/shenanigans.sh 02` runs clean; `ffprobe` gives 451 frames. Stills at frames 78 and 226 (named in the commit message):
  - frame 78: the rope bent round the pillar;
  - frame 226: imot in frame.
- `docs/issues/low-26-12-06-25-*.md` is deleted; `grep -rn 'ISSUE 26-12-06-25' tools src` finds nothing.

## Test contract

No C++ and no Python change; `tools/run_tests.sh` stays green. The tester has nothing to add.

## Playtest steps

- P-REP-49 Advent 02 redo.
  - Watch `generated/advent/02/gameplay.mp4` and `shenanigans.mp4` at 1080p.
  - Right:
    - both quick kills stay in the shooter's eyes and show the shooter's HUD;
    - the 90 m lead-in shows the HUD;
    - the shenanigans clip opens on the pillar, the rope catches on it, then the orbit takes over.
  - Wrong:
    - a HUD on the disc ride or orbit;
    - the score or announce banner on any shot;
    - imot or the pillar out of frame in the first 2 s.

## Sequencing

1. `config.sh` alone (no script uses it yet). Check it as the first acceptance criterion.
2. `gameplay.sh` uses `advent_config` and the `ego` set; the q tracks lose `pose`; the issue file and links go; `README.md`.
3. `02/shenanigans.track`, the 02 range in `shenanigans.sh`, `SHENANIGANS.md`.
4. After `PLAN-replay-follow-hud-debris.md` has landed: render `gameplay.sh` and `shenanigans.sh 02`, and take the stills. If that plan has not landed, steps 1–3 still leave a green tree; the orchestrator schedules step 4 later.

Runs in parallel with `PLAN-advent-ad-card.md` and `PLAN-replay-follow-hud-debris.md`. Shares `shenanigans.sh` with `PLAN-advent-04-redo.md`, which waits for this plan.

## Open questions

None.

## Ready checklist (planner)

- [x] No API; the shell function has its contract in the header comment.
- [x] Every number has a source (probe `advent-redo-3` for the eye and the wrap; today's tracks and edit list; the lengths from `final/02.mp4` and the ad plan).
- [x] Every "Current state" claim is cited from files read for this plan.
- [x] The camera premise carries a probe result: `generated/probe/advent-redo-3/eye02_*.png`, BASE `92763ec`, sanity rows held.
- [x] Playtest ID P-REP-49 is free; issue 26-12-06-25 exists; track times are 10 ms multiples; no "with tests" in coder steps.
- [x] Every step leaves a green tree; step 4 waits for a named plan.
- [x] Open questions empty.

Not established by probe: the `ego` set itself was never captured (the `spot` set, of the same form, was). Its minimap and compass show only after `PLAN-replay-follow-hud-debris.md`.
