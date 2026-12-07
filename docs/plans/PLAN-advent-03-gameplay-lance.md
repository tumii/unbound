# PLAN-advent-03-gameplay-lance: advent video 3 gameplay "lance a friend", two renders to pick from

Status: ready
Pair: low
Backlog source: `docs/backlog/short-videos.md` ("3rd video: … Gameplay: "Lance a friend" (high speed lance duel from playtest)"); runway `docs/plans/PLAN-RUNWAY-advent-videos.md` piece V3-game.
Concept sources: none (a video section from a recorded playtest; no game rule changes).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Advent video 3's middle section shows a speed-lance kill from the 12-02 playtest. The developer's duel memory is from an older, unreadable recording, so this plan renders the two best lance kills of the snapshot-84 replays as two finished sections, and lets the developer pick one by changing one string in `tools/capture/advent/series.json` and re-running `assemble.py 03`.

## Scope

- In:
  - `assemble.py`: an optional per-video `"sections"` object in `series.json` that names the file used for a section (default `<section>.mp4`), documented in `load_series` and `ASSEMBLY.md`.
  - `tools/capture/advent/03/gameplay.sh`: builds `generated/advent/03/gameplay_fast.mp4` and `generated/advent/03/gameplay_standing.mp4` from two camera tracks and two clip_edit lists.
  - `series.json` video `03` gets `"sections": {"gameplay": "gameplay_fast.mp4"}`.
  - `tools/capture/advent/03/GAMEPLAY.md`: the two scenes and every capture line.
- Out:
  - Video 3's feature section (`PLAN-advent-03-feature`, separate) and its assembly run (`assemble.py 03` needs `feature.mp4`; the orchestrator runs it once both plans land).
  - Fixing ISSUE 26-12-06-17 (respawn drawn beside corpse) in the replay code: this plan cuts the affected frames in the edit list instead.
  - A third candidate, other replays, a second title text.

## Current state

- Replay `20261202-212413-ubd_drop-client-low.ubreplay` sits in the main checkout's `replays/` (git-ignored, snapshot 84; the runway's "Replays" table). Roster in that file: imot = 0, tumi = 1, hendrik = 2 (`tools/capture/advent/SHENANIGANS.md` names the same roster for the 214646 file of the same session).
- `bazel-bin/src/unbound/replay/replay_info --kills` over all nine replays lists eleven `weapon=speed_lance` kills, none midair. The two with the highest closing speed, both in 212413:
  - **fast**: `kill time_ms=1283330 killer=0 victim=1 … gap_mm=4838 killer_mps=63.9 victim_mps=5.7 rel_mps=63.6`;
  - **standing**: `kill time_ms=1163700 killer=1 victim=2 … gap_mm=4236 killer_mps=29.2 victim_mps=0.0 rel_mps=29.2`.
  - Every other lance kill closes at 25.1 m/s or less.
- Probe `generated/probe/advent03-lance-1/` (BASE `31ab1fc`) sampled both kills from the recorded worlds every 100 ms:
  - fast: the killer skis at 61–64 m/s for the whole 5 s before the kill, leaves the ground at kill − 1430 ms, flies 2–3 m up, and comes down on the victim. At kill − 130 ms the gap is 6.7 m (killer 63.5 m/s, victim 5.7 m/s, hovering 0.1 m above the ground). At kill − 30 ms it is 0.8 m.
  - standing: the killer stands still until kill − 3400 ms, jets up to about 18 m above the ground by kill − 1800 ms, and dives at 31.5 m/s. It levels out about 0.1 m above the ground at kill − 300 ms and lances the motionless victim. Victim position (1080, −22333, 11004) mm.
  - Sanity: standing matches `replay_info --kills` exactly (29.2 / 0.0 m/s, 4236 mm). For fast, `findKills` samples the world 100 ms before the kill (`kill_list.cpp` `k_look_back_ns`), which falls between the probe's rows at −130 ms (63.5 / 5.7 m/s, 6.7 m) and −30 ms (0.8 m). That is consistent with --kills' 63.9 / 5.7 m/s and 4.8 m.
  - Both victims leave the recorded world at the kill and reappear at their respawn placeholder, 330 m and 118 m away, within the next 100 ms. This is the ISSUE 26-12-06-17 situation: the client can draw the victim sliding from the kill point toward the placeholder for a few frames.
  - Fixed eyes (free, see the kill point and see the killer 1 s before the kill), 1 m above the victim:
    - fast: (29766, −195248, 6619) mm looking at (35419, −193237, 6619);
    - standing: (2123, −28242, 12004) mm looking at (1080, −22333, 12004).
    - Each is 6 m from the victim, so the victim reads against the horizon (ISSUE 26-12-06-25 is about eyes looking down; these look level).
- Video 2's gameplay section is the template: `tools/capture/advent/02/gameplay.sh`. It covers the config directory (shipped defaults with `self_view = high`), `killfeed.hud.cfg` (the video HUD without its score and announce elements), `./play --replay … --capture … --capture-track … --capture-hud killfeed`, `tools/capture/mux.py` and `tools/clip_edit/edit.py`.
- Camera-track grammar (`src/unbound/shell/camera_track.hpp` `parseCameraTrack`): `pov @<ms> [<id>]`, `pose @<ms> eye <x,y,z> at <x,y,z> [fov <deg>]`, `speed @<ms> <percent> [ramp <ms>]`. Times are multiples of 10.
- `tools/capture/advent/assemble.py`:
  - `load_series` accepts exactly `logo_color` and `titles` per video and raises `SeriesError("<where>: unknown key '<key>'")` for anything else.
  - `main` reads `<sections>/<name>.mp4` for each name of `SECTIONS = ("feature", "gameplay", "shenanigans")`.
  - Its tests are `tools/capture/advent/assemble_test.py`.
- `generated/advent/03/shenanigans.mp4` exists (5.40 s). `series.json` timing: logo 2000, title 1500, ad 2500, fade 300 ms, which gives 6900 ms of fixed material (`ASSEMBLY.md`).

## Design

Files, all in `tools/capture/advent/` (one subtree, no C++):

| file | change |
|---|---|
| `assemble.py` | `load_series` accepts an optional `"sections"` per video; `main` resolves section files through it |
| `series.json` | `"03"` gets `"sections": {"gameplay": "gameplay_fast.mp4"}` |
| `ASSEMBLY.md` | one subsection "Picking a section file" with the key's shape and the 03 example |
| `03/gameplay.sh` | new, modelled on `02/gameplay.sh` |
| `03/gameplay_fast.track`, `03/gameplay_standing.track` | new |
| `03/gameplay_fast_edit.json`, `03/gameplay_standing_edit.json` | new clip_edit lists |
| `03/GAMEPLAY.md` | new: both scenes, the capture lines, how to pick |

### The two tracks (recording ms of the 212413 replay)

Each track runs first person on the killer, eases to 25 % speed while it cuts to the fixed eye for the strike, and eases back to 100 % after the kill. A speed ramp of 300 ms from 100 % to 25 % takes 300 · ln 4 / 0.75 ≈ 555 ms of output.

`03/gameplay_fast.track` (capture 1280330 to 1284330):
```
# Drop replay 12-02 21:24, agent 0's speed-lance kill on agent 1, 63.6 m/s closing: kill 1283330.
# Agent 0's first person on the ski run, then a fixed eye 6 m beside and 1 m above the victim,
# looking level, for the strike at quarter speed.
pov     @1280330 0
speed   @1282730 25 ramp 300
pose    @1283030 eye 29766,-195248,6619 at 35419,-193237,6619 fov 60
speed   @1283630 100 ramp 300
```
Output: 2400 + 555 + 600 / 0.25 + 555 + 400 ≈ 6.3 s.

`03/gameplay_standing.track` (capture 1160500 to 1164700):
```
# Drop replay 12-02 21:24, agent 1's speed-lance kill on the standing agent 2, 29.2 m/s: kill 1163700.
# Agent 1's first person through the jump and the dive, then a fixed eye 6 m beside and 1 m above
# the victim, looking level, for the strike at quarter speed.
pov     @1160500 1
speed   @1163100 25 ramp 300
pose    @1163400 eye 2123,-28242,12004 at 1080,-22333,12004 fov 60
speed   @1164000 100 ramp 300
```
Output: 2600 + 555 + 2400 + 555 + 400 ≈ 6.5 s.

The comments above are the track's own and may be copied. The pose cut sits 300 ms before each kill. Fast: killer about 19 m out. Standing: killer 9.4 m out on the ground.

### gameplay.sh

Same structure as `02/gameplay.sh`:
- header comment listing both scenes;
- `cd "$(git rev-parse --show-toplevel)"`;
- `bazel build //src/unbound/app:main`;
- `out=generated/advent/03`, `config="$out/config"`, created as in 02: copy `configs/default.*.cfg configs/no.hud.cfg configs/pov.hud.cfg configs/video.hud.cfg`, the `self_view = high` sed, and the `killfeed.hud.cfg` sed;
- `replays="$(git rev-parse --path-format=absolute --git-common-dir)/../replays"`;
- for each scene `s` in `fast standing` (in that order):
  - `./play --config-dir "$config" --replay "$replays/20261202-212413-ubd_drop-client-low.ubreplay" --capture "$out/cap_gameplay_$s" --capture-from <from> --capture-to <to> --capture-track tools/capture/advent/03/gameplay_$s.track --capture-hud killfeed`, after an `rm -rf` of that capture directory;
  - `python3 tools/capture/mux.py "$out/cap_gameplay_$s" "$out/gameplay_${s}_raw.mp4"`;
  - `python3 tools/clip_edit/edit.py tools/capture/advent/03/gameplay_${s}_edit.json "$out/gameplay_$s.mp4"`.
- from/to: fast 1280330/1284330, standing 1160500/1164700.
- The script writes under the checkout it runs in. `assemble.py` reads sections from the main checkout, so `03/GAMEPLAY.md` says to run it from the main checkout (as `shenanigans.sh`).

### Edit lists and the respawn frames

- Each `gameplay_<s>_edit.json` has `"output": {"width": 1920, "height": 1080, "fps": 60, "crf": 18}` and clips over `../../../../generated/advent/03/gameplay_<s>_raw.mp4` with `"audio": true`, like `02/gameplay_edit.json`.
- After the first render, the coder extracts the frames of the 1.2 s of output after each kill. The kill sits at output time 2400 + 555 + 300 / 0.25 = 4155 ms (fast) and 2600 + 555 + 1200 = 4355 ms (standing). Use `ffmpeg -i … -vf "select=between(n\,A\,B)" -vsync 0 frame_%03d.png`.
- Where the victim is drawn away from its body, or a second victim figure appears, the edit list leaves those frames out: two clips with a hard cut, as `02/gameplay_edit.json` does for clip B frames 58–62. Otherwise one clip covers the whole raw file.
- `03/GAMEPLAY.md` names the removed frame range, or says none was removed.

### assemble.py: the sections key

- `load_series`: a video may hold `"sections"`. That is an object whose keys are names of `SECTIONS` and whose values are file names: a non-empty string, without `/` or `\`, ending in `.mp4`, not `.` or `..`. The object may be empty. Any other key inside it, or a bad value, raises `SeriesError`. Messages are in the API sketch.
- `main`: `files[name] = sections_dir.resolve() / video_sections.get(name, f"{name}.mp4")`, where `video_sections = series["videos"][video].get("sections", {})`. The missing-file check, the measuring and `build_edit` are unchanged and read `files`.
- `series.json` `"03"` adds `"sections": {"gameplay": "gameplay_fast.mp4"}`. Picking the other render means `"gameplay_standing.mp4"`, then re-running `python3 tools/capture/advent/assemble.py 03`.

### Time budget

- Fixed material 6900 ms, shenanigans 5400 ms, gameplay ≈ 6300 / 6500 ms. That leaves about 11.4 s for the feature, inside the about-30 s video.
- No number here is a test contract; the section lengths come from `ffprobe` at assembly time.

### Public API sketch

```python
def load_series(path):
    r"""\brief The series file at `path`, checked, as a dict with exactly the keys "timing",
    "ad" and "videos" of the format below.
    \detail Format: "timing" {logo_ms, title_ms, ad_ms, fade_ms}: logo_ms, title_ms and ad_ms
    positive ints, fade_ms an int with 0 <= fade_ms < min(logo_ms, title_ms, ad_ms); "ad"
    {text: non-empty string, tagline: string, may be empty}; "videos": a non-empty object whose
    keys are two decimal digits, each {logo_color: "#rrggbb" in lowercase hex, titles: a list of
    exactly 3 non-empty strings, and optionally sections: an object (may be empty) whose keys are
    names of SECTIONS and whose values are file names -- a non-empty string containing neither
    "/" nor "\\", ending in ".mp4"}. No other key is allowed at any level. bool is not an int.
    Raises SeriesError on the first violation in document order (timing, ad, videos in file
    order; inside a video logo_color, titles, sections), with messages "<path>: cannot read
    (<reason>)", "<path>: invalid JSON (<detail>)", "<where>: unknown key '<key>'", "<where>:
    <key> is required", "<where>: <key> must be <what>", <where> being "timing", "ad", "videos",
    "videos.<NN>" or "videos.<NN>.sections". A sections value that is not an object gives
    "videos.<NN>: sections must be an object"; a bad file name gives "videos.<NN>.sections:
    <name> must be a file name ending in .mp4". A bad video key gives "videos: key '<key>' must
    be two decimal digits"; an empty "videos" gives "videos: must not be empty". Title text is not
    checked against the alphabet here (make_title refuses it at render time)."""


def main(argv):
    r"""\brief The command line; returns the exit code.
    \detail (unchanged text, plus:) The file of section <name> is <sections dir>/<file>, <file>
    being series["videos"][NN]["sections"][<name>] when given, else "<name>.mp4"; the "missing"
    lines, the measuring and the edit list use that path."""
```

`_check_keys(video, where, ("logo_color", "titles"))` becomes a check that allows the optional `sections` and still requires `logo_color` and `titles`. The required/unknown messages keep their wording.

### Blast radius

- `//tools/capture/advent:assemble`: `rdeps(//..., …)` = 4 targets (`:assemble`, `:assemble_test`, `:assemble_smoke_test`, `//:smoke`). No C++ header changes.
- Size: 9 files in one subtree, Python, bash and data only. About 40–60 coder turns, most of them the two renders and the frame check.

### Derived data

- None in the sim: no kernel hash, snapshot version or map changes. The runway branch rule's trigger check stays silent.
- Rendered outputs (`generated/advent/03/gameplay_*.mp4`) are git-ignored.

## Acceptance criteria

- `load_series` accepts the committed `series.json` and returns `videos["03"]["sections"] == {"gameplay": "gameplay_fast.mp4"}`. `assemble_test` passes.
- `load_series` rejects each bad `sections` shape in the test contract with the message the docstring names.
- `python3 tools/capture/advent/assemble.py 03 --dry-run --sections D` prints an edit list whose gameplay clip file is `D/gameplay_fast.mp4`, when `D` holds `feature.mp4`, `gameplay_fast.mp4` and `shenanigans.mp4`. Covered by a test in `assemble_test.py`.
- `tools/capture/advent/03/gameplay_fast.track` and `gameplay_standing.track` hold exactly the key lines of "The two tracks" (comments may be reworded), and every time is a multiple of 10.
- `tools/capture/advent/03/gameplay.sh` uses the from/to times of "gameplay.sh" and reads the replay from the main checkout's `replays/`.
- `tools/capture/advent/03/GAMEPLAY.md` lists both scenes (killer, victim, kill time, closing speed), every capture line, the frames removed by each edit list (or "none"), and how to pick between the renders.
- `ASSEMBLY.md` documents the `sections` key with the 03 example.
- `python3 scripts/check_docs_refs.py --check` passes (no plan names or history in the new comments and docs).

## Test contract

Tester, from `assemble.py`'s docstrings only (`tools/capture/advent/assemble_test.py`, existing style):

- `load_series`, valid classes:
  - no `sections` key (today's files load unchanged);
  - `sections` `{}`;
  - one key (`{"gameplay": "x.mp4"}`);
  - all three SECTIONS keys.
- `load_series`, each rejected with the documented message:
  - `sections` not an object (a list, a string);
  - unknown key inside (`{"intro": "a.mp4"}`) → `videos.03.sections: unknown key 'intro'`;
  - a value that is not a string, empty, without `.mp4`, containing `/`, containing `\`;
  - `sections` before a missing `titles`: the error is the `titles` one (document order logo_color, titles, sections).
- `main`:
  - with `sections` `{"gameplay": "alt.mp4"}` and a sections dir holding `feature.mp4`, `alt.mp4` and `shenanigans.mp4` (and no `gameplay.mp4`), the dry run prints the edit list with `alt.mp4` as the gameplay clip and exits 0;
  - with `alt.mp4` absent, it prints `assemble: missing <dir>/alt.mp4` and exits 3.
  - Without `sections`, the existing tests stand.
- Smoke: the existing `assemble_smoke_test` stays green unchanged (no `sections` in its fixture).
- Do not test the track files, `gameplay.sh`, the replay times or the eye coordinates (they are data, checked by the playtest step), nor exact section lengths.

## Playtest steps

- P-REP-41 Advent 03 lance renders. Watch `generated/advent/03/gameplay_fast.mp4` and `gameplay_standing.mp4`. Rebuild with `tools/capture/advent/03/gameplay.sh` from the main checkout (needs a display).
  - Correct, fast: imot's first person skiing fast across drop, a cut to a level side view as he flies in, the lance strike on tumi at quarter speed, the kill feed line, back to normal speed.
  - Correct, standing: tumi's first person jumping and diving onto the standing hendrik, the same side view and strike.
  - Wrong: the victim sliding away from the kill point after the strike, a second victim figure, the camera inside terrain, the killer out of frame at the strike.
  - Over-corrected: the slow part so long that nothing moves for more than a second.
  - Then set `series.json` `"03"` `"sections"` `"gameplay"` to the one you prefer and run `python3 tools/capture/advent/assemble.py 03` once the feature section exists.

## Sequencing

1. `assemble.py`: `load_series` accepts and checks `sections`; `main` resolves files through it; docstrings as in the API sketch. `series.json` `"03"` gains the key. `ASSEMBLY.md` subsection. The tree is green: the existing tests do not use the key.
2. `03/gameplay_fast.track`, `03/gameplay_standing.track`, `03/gameplay.sh` (executable), and both edit lists with one whole-file clip each.
3. Run `tools/capture/advent/03/gameplay.sh` (needs a display). Extract and look at the frames after each kill. Where the respawn ghost shows, split that edit list round the bad frames and re-run only its `edit.py` line.
4. `03/GAMEPLAY.md` with the scenes, capture lines, removed frames and how to pick.

Disjoint from `PLAN-advent-03-feature`, which touches `03/feature*` only: either can run first. Both edit nothing in `series.json` except this plan's key.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry a probe result (`generated/probe/advent03-lance-1/`, BASE `31ab1fc`) with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; track times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
