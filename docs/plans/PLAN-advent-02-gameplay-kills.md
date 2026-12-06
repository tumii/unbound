# PLAN-advent-02-gameplay-kills: "Midair a friend" redone from the two best midair kills of all playtest replays

Status: ready
Pair: art-ultra
Runway: `PLAN-RUNWAY-advent-videos.md`, piece V2-game-2 (phase A: runs on `main`).
Backlog source: `docs/backlog/short-videos.md`, video 2 gameplay: "Midair a friend (3s with shot, slowdown until hit and slow mo player model explosion from longest midair from playtest 12-02 [...]; first person and then 'bullet cam' (camera following the disc a bit above and behind it, stopping for a good perspective on the hit))".

Developer decisions:
- section budget 7 s;
- "take the most impressive ones (distance + relative movement speed score)";
- "the midair for video 2 may come from any of these" (all current replays).

Concept sources: none (video content).
Probe: `generated/probe/replay-highlights-5/` (BASE `d5f53b6`, sanity passed, no compile fixes).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Replace the gameplay section's two rabbit-replay midair hits with the two best midair **kills** among all snapshot-84 replays. The section stays 7.00 s at 1920×1080 and 60 fps.
- **Quick cut:** a first-person 115 m impaler kill.
- **Bullet cam:** a first-person 90 m disc kill that slows down, rides the disc and ends on the target as it dies.

## Scope

- In:
  - `tools/capture/advent/02/`: rewrite `gameplay_a.track`, `gameplay_b_lead.track`, `gameplay_b.track`, `gameplay.sh`, `gameplay_edit.json`, and the README's gameplay lines, capture lines and stills.
  - Output: `generated/advent/02/gameplay.mp4` (ignored) and its stills.
- Out:
  - the feature section (unchanged);
  - code;
  - issues 26-12-06-05 (slowed-capture discs, missing blast) and 26-12-06-03 (HUD `no` keeps the spectator strip), which are worked around here, not fixed.

## Current state

- **`gameplay.sh`** (read for this plan) captures three clips from the rabbit replay:
  - A: first person, 60 fps;
  - B-lead: first person, easing to 50 %;
  - B: `chase` then `orbit`, captured at `--capture-fps 30` with `speed 30`, so each frame is one whole 10 ms tick (the 26-12-06-05 workaround); muxed `--fps 30`.
  - It joins them in `gameplay_edit.json` with a closing held still.
  - It takes the replay from the main checkout's `replays/` by `git rev-parse --path-format=absolute --git-common-dir`, and uses the config dir `generated/advent/02/config` with `self_view = high`.
- **Probe 5 picks.** Times are recording ms. Both files are client recordings by agent 1, so `viewer=1` for both rows, which is the shooter.

  | role | replay (`replays/`) | shooter → victim | weapon | fire | round ends | kill feed | distance | round in recorded world |
  |---|---|---|---|---|---|---|---|---|
  | quick cut | `20261202-214646-ubd_drop-client-low.ubreplay` | 1 → 0 | impaler S (21) | 102870 | 104000 (despawn) | 104080 | 115192 mm | 22 of 23 samples |
  | bullet cam | `20261202-211148-ubd_drop-client-low.ubreplay` | 1 → 0 | disc launcher S (15) | 210100 | 210670 (explosion, inside the capsule) | 210740 | 89988 mm (feed 89924) | 12 of 12 |

- **The decision rule, fixed before the probe:**
  - Bullet cam: the highest score (distance in m + 0.5 × relative speed in m/s) among disc rows whose round is present in at least 80 % of samples. The 90 m kill qualifies; the two rows above it are at 69 % and 70 %.
  - Quick cut: the next best midair of any weapon, an exact kill beating any candidate scoring less than 20 above it. The 115 m impaler kill scores 119.6 by `replay_info --highlights` (rel 8.9 m/s), the highest of all files.
  - The rabbit picks (score 71.1 and 49.3, hits only) drop out.
- **What a death looks like.** No status file describes a death effect (`grep` over `docs/status/`). The section shows the kill as the game draws it; the backlog's "player model explosion" is not promised.

## Design

All paths under `tools/capture/advent/02/`; the replays are read from the main checkout as today. `gameplay.sh` keeps its structure (config dir, three captures, three muxes, edit); only the replay paths, windows and tracks change. It defines `replay_a` (the 214646 file) and `replay_b` (the 211148 file).

### Clip A, quick cut: 115 m impaler kill (drop 214646)

- `gameplay_a.track`:
  ```
  # Drop replay 12-02 21:46, agent 1's 115.2 m midair impaler kill on agent 0: fire 102870, round ends 104000, kill 104080.
  pov     @102070 1
  ```
- Capture: `--capture-from 102070 --capture-to 104900 --capture-track $here/gameplay_a.track --capture-hud no`, 60 fps.
  - The mp4's t = 0 is 800 ms before the fire.
  - The round ends at 1930 ms, the kill feed comes at 2010 ms.
- Edit: `in_ms` 0, `out_ms` 2600 (670 ms after the round ends).

### Clip B-lead: agent 1's first person up to the disc shot (drop 211148)

- `gameplay_b_lead.track`:
  ```
  # Drop replay 12-02 21:11, agent 1's 90.0 m midair disc kill on agent 0: fire 210100, hit 210670, kill 210740.
  # Agent 1's first person up to the shot, easing to half speed for the fire.
  pov     @207700 1
  speed   @209900 50 ramp 100
  ```
- Capture: `--capture-from 207700 --capture-to 210160 --capture-track $here/gameplay_b_lead.track --capture-hud no`, 60 fps.

### Clip B: disc ride and the target's death (drop 211148)

- `gameplay_b.track`:
  ```
  # Drop replay 12-02 21:11, agent 1's 90.0 m midair disc kill on agent 0: fire 210100, hit 210670, kill 210740.
  # The disc ride and the orbit round the target. Captured at 30 fps and 30 % speed, so that each
  # frame is one whole 10 ms tick after the last.
  speed   @210160 30
  chase   @210160 1 eye 0,-2500,600 at 0,4000,0 fov 70
  orbit   @210600 0 radius 5000 height 1000 rate 20 fov 70
  ```
  The chase eye, target and fov, and the orbit radius, height and rate, are the merged rabbit track's values, which the critic passed.
- Capture: `--capture-fps 30 --capture-from 210165 --capture-to 210800 --capture-track $here/gameplay_b.track --capture-hud no`; mux with `--fps 30`.
  - The start is half a tick after the first key, as in the merged script.
  - 635 ms of recording at 30 % is 2117 ms of video, 63 or 64 frames:
    - the ride: frames 0 to about 43 (210165 to 210600);
    - the orbit: from about frame 44, the hit at about frame 50, the kill feed at about frame 57.
  - The frame of the hit is read from the frames (the first in which the disc touches agent 0's body or its blast shows) and goes into the commit message.

### Edit list (`gameplay_edit.json`), 7.00 s

`output` 1920×1080, 60 fps, crf 18; hard cuts; `audio` true for every clip.

| # | clip | in_ms | out_ms | length |
|---|---|---|---|---|
| 1 | `gameplay_a.mp4` | 0 | 2600 | 2600 |
| 2 | `gameplay_b_lead.mp4` | L_lead − X | L_lead | X |
| 3 | `gameplay_b.mp4` | 0 | L_B | L_B |

- **L_lead, L_B:** each mp4's length in ms as `ffprobe` reports it, floored to a multiple of 10 (about 2560 and 2110).
- **X:** 4400 − L_B, so the section totals 2600 + X + L_B = 7000.
- **Floor on X:** X must be at least 900 ms, so that the lead-in shows at least the eased last 320 ms (210000 to 210160 at 50 %) plus 580 ms before it. If L_B makes X shorter, set clip 3's `out_ms` to 3500 and drop the frames after the kill feed.
- The chosen L_lead, L_B and X go into the commit message.
- The held still of the merged edit is dropped: the orbit runs through the death instead.

### Fallbacks, decided now

- **The disc is not drawn for a stretch before the hit** (ISSUE 26-12-06-05, seen in the rabbit replay from about 50 ms before the hit). Move the `orbit` key earlier in 10 ms steps, down to 210500, until no ride frame lacks the disc. Then recompute X and say so in the commit message.
- **Agent 0's body is not in the orbit's view at the hit.** Add `phase <deg>` to the orbit (as the merged track did, `phase 340`), trying 0, 90, 180, 270 and keeping the first that shows the body and the disc's end. Record it in the commit message.
- **Clip A's 115 m round is too small to see in first person.** Leave it as it is. It is the quick cut; the kill feed line ("115 m") carries it. If the critic insists, add a `look_at` shot of agent 0 from 104000 to 104200 at the end of clip A, keeping clip A at 2600 ms.

### Stills

From `generated/advent/02/gameplay.mp4` (60 fps) with the README's `still` helper, at frames:
- 40: clip A before the fire, at 667 ms; the fire is at 800 ms;
- 116: clip A at the round's end, at 1930 ms;
- round((2600 + X − 200) × 60 / 1000): the lead-in, 160 ms of recording at 50 % before the fire;
- round((2600 + X) × 60 / 1000): clip 3's first ride frame;
- that frame + 2 × (clip 3's hit frame): the hit, since a 30 fps frame is two 60 fps frames;
- the section's last frame, 419.

The README lists these frame numbers, computed from the final X.

### Blast radius

No code: 6 changed files in `tools/capture/advent/02/` (five scripts and the README), no BUILD targets, no rdeps. About 30 coder turns, most of them captures of 1–3 minutes each.

### Derived data

`generated/advent/02/gameplay*.mp4`, the capture directories and the stills are rebuilt. The rabbit-replay gameplay captures become unused; `gameplay.sh` no longer reads that file.

## Acceptance criteria

- `gameplay_a.track`, `gameplay_b_lead.track` and `gameplay_b.track` equal the blocks above, except for the fallbacks the commit message names.
- `python3 tools/clip_edit/edit.py tools/capture/advent/02/gameplay_edit.json /dev/null --dry-run` exits 0 and prints a total of 7000 ms.
- `gameplay.sh` reads `20261202-214646-ubd_drop-client-low.ubreplay` and `20261202-211148-ubd_drop-client-low.ubreplay` from the main checkout's `replays/`, and no longer reads the rabbit file.
- The commit message lists:
  - L_lead, L_B, X;
  - the hit frame of clip 3;
  - every fallback used;
  - the `ffprobe` duration of `gameplay.mp4`: 7.00 s ± 1 frame.
- The art critic passes the stills:
  - clip A shows agent 1's first-person impaler, then the kill feed line;
  - the lead-in shows agent 1's first-person disc launcher at the fire;
  - the ride frames show the disc ahead of the camera in every frame;
  - the orbit shows agent 0 at the hit and after the kill.

## Test contract

No code, so no tests. The edit list is checked by `--dry-run` above.

## Playtest steps

P-REP-34 (Advent video 2 sections) stands. Its gameplay sentence now reads "a first-person 115 m impaler kill, then a first-person disc shot that slows down, rides the disc and cuts to the target as it dies". That wording is the orchestrator's on merge.

## Sequencing

1. `gameplay_a.track` and clip A's capture lines in `gameplay.sh`.
2. `gameplay_b_lead.track`, `gameplay_b.track`, their capture and mux lines.
3. Run the captures, read L_lead and L_B, write `gameplay_edit.json`, build `gameplay.mp4`.
4. README (gameplay lines, capture lines, stills with frame numbers) and stills.

Each step leaves the tree consistent: until step 3, `gameplay_edit.json` still names the merged clip files, which the script rebuilds.

## Out of scope / follow-ups

- **A bullet cam on the 115 m impaler round** (present in 22 of 23 samples, 1.13 s of flight). The decision rule gave the bullet cam to a disc, as the backlog says "following the disc". If the developer prefers the longest kill for it, it is a track swap in a follow-up.
- **ISSUE 26-12-06-05:** fixing it would let clip B be captured at 60 fps.

## Open questions

None.

## Ready checklist (planner)

- [x] No API; no `\brief` needed.
- [x] Every number has a source (probe 5 rows; the merged track's camera values), and lengths were recomputed: clip B 635 ms at 30 % = 2117 ms; clip A hit at 800 + 1130 = 1930 ms.
- [x] Every "Current state" claim is cited from files read for this plan (`gameplay.sh`, the tracks, the edit list, probe 5 output).
- [x] Premises carry a probe result with a passed sanity line (probe 5 reproduces probe 4's rabbit rows exactly).
- [x] Track times are 10 ms multiples; no "with tests" in coder steps; P-REP-34 exists.
- [x] No new dependency edge.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants hold (no code).
- [x] Acceptance criteria cover every "In" line.
- [x] Open questions empty.
