# PLAN-clip-edit: an edit list rendered to a finished clip

Status: ready
Pair: low
Backlog source: docs/backlog/ZZZ-housekeeping.md (scratchpad line "hype trailers from generated recordings => video, all by ai"); runway part 5 of 5. It reads ordinary video files, so it does not wait for PLAN-replay-capture: that plan's `tools/capture/mux.sh` will produce such files, and any mp4 with an audio track works today.
Concept sources: none (tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Turn captured shots into a 30 s hype clip without opening an editor: cuts, crossfades, title cards and lower-thirds, and an optional music bed under the game sound. An agent writes the edit list (JSON) and the tool renders it with ffmpeg. The developer can still finish a clip in Resolve or Kdenlive from the same captures.

## Scope

- In:
  - **The tool.** `tools/clip_edit/edit.py` (stdlib Python 3, no third-party package) runs as `python3 tools/clip_edit/edit.py EDIT.json OUT.mp4 [--dry-run]`.
  - **`tools/clip_edit/BUILD.bazel`** with a `py_library` for the module (its tests are the tester's).
  - **An example edit list,** `tools/clip_edit/examples/demo_edit.json`.
- Out:
  - Colour grading, motion graphics beyond fades, speed ramps (PLAN-replay-camera-track does time remaps at capture time).
  - Checked-in fonts (developer decision: system font via `fc-match`, overridable per edit list).
  - Checked-in music (the developer supplies files; the music block is optional).
  - Reading capture frame directories directly (inputs are video files).

## Current state

- **Tools on the dev machine.** ffmpeg n9.0.2 is at `/usr/bin/ffmpeg`, with libx264, aac and the filters `xfade`, `acrossfade`, `drawtext` (libfreetype) and `amix`. `fc-match` is at `/usr/bin/fc-match`; `fc-match -f '%{file}' 'DejaVu Sans:bold'` gives `/usr/share/fonts/TTF/DejaVuSans-Bold.ttf`.
- **A graph of the planned shape renders.** One graph with all of these was run with a null output, and ffmpeg accepted it:
  - two trimmed video inputs, `xfade=transition=fade:duration=0.3:offset=0.7`;
  - `drawtext` with `enable='between(t,…)'` and an `alpha='if(…)'` fade;
  - `acrossfade`;
  - music `atrim`/`afade`/`volume`;
  - `amix=inputs=2:duration=first:normalize=0`;
  - libx264 and aac encoding.
- **Python 3.14.** Bazel has `rules_python` (`MODULE.bazel`: `rules_python` 2.3.2). `py_test` precedents are in `maps/BUILD.bazel` (`load("@rules_python//python:defs.bzl", "py_test")`, `legacy_create_init = False`).
- **No TTF is checked into the repo.**

## Design

### Edit list (JSON)

```json
{
  "output": {"width": 1920, "height": 1080, "fps": 60, "crf": 18},
  "font": "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
  "clips": [
    {"file": "shots/a.mp4", "in_ms": 1000, "out_ms": 6000},
    {"file": "shots/b.mp4", "in_ms": 0, "out_ms": 4000, "xfade_ms": 300, "audio": true}
  ],
  "titles": [
    {"text": "UNBOUND", "start_ms": 0, "duration_ms": 2000, "position": "center", "size": 120, "fade_ms": 300}
  ],
  "music": {"file": "music/bed.wav", "gain_db": -8, "fade_in_ms": 500, "fade_out_ms": 1500, "game_gain_db": 0}
}
```

- **Keys and defaults.**
  - **`output`:** optional; defaults are `width` 1920, `height` 1080, `fps` 60, `crf` 18.
  - **`font`:** optional; default `fc-match -f '%{file}' 'DejaVu Sans:bold'`.
  - **`clips`:** required, at least one. Per clip: `file` (required), `in_ms` (required, ≥ 0), `out_ms` (required, > `in_ms`), `xfade_ms` (default 0; the first clip's must be 0), and `audio` (default true; false means the clip contributes silence of its length).
  - **`titles`:** optional. Per title: `text` (required, non-empty, may contain newlines), `start_ms` (≥ 0), `duration_ms` (> 0), `position` (`center` | `lower_third` | `top`, default `lower_third`), `size` (px, default 64), `fade_ms` (default 200, at most half the duration).
  - **`music`:** optional. `file` (required), `gain_db` (default -8), `fade_in_ms` (default 500), `fade_out_ms` (default 1500), `game_gain_db` (default 0).
- **Every key** not listed is an error. All ms values are integers.
- **Relative paths** resolve against the edit list's directory.
- **Timeline.** Clip k has length `L_k = out_ms - in_ms`. The total is `T = Σ L_k - Σ xfade_ms`. Clip k (k ≥ 1) starts `xfade_ms` before the end of the timeline so far.
  - `xfade_ms` must be below both neighbours' lengths.
  - A title must end at or before `T`.

### Rendering

`edit.py` builds one ffmpeg argv and runs it with `subprocess.run` (no shell).

- **Inputs:** one `-i` per clip, in order, then the music file when present.
- **Per clip k:**
  - video `[k:v]trim=start=<in s>:end=<out s>,setpts=PTS-STARTPTS,scale=W:H:force_original_aspect_ratio=decrease,pad=W:H:(ow-iw)/2:(oh-ih)/2,fps=FPS,format=yuv420p[v<k>]`;
  - audio `[k:a]atrim=start=<in s>:end=<out s>,asetpts=PTS-STARTPTS,aresample=48000[a<k>]`, or `anullsrc=r=48000:cl=stereo,atrim=duration=<L s>[a<k>]` with `audio: false`.
- **Joining:** left to right. With `xfade_ms > 0`, `xfade=transition=fade:duration=<d s>:offset=<(timeline so far - d) s>` for video and `acrossfade=d=<d s>` for audio. With 0, `concat=n=2:v=1:a=0` and `concat=n=2:v=0:a=1`.
- **Titles:** one `drawtext` per title, chained in list order on the joined video:
  - `fontfile=<font>:textfile=<OUT>.edit/title_<k>.txt:fontsize=<size>:fontcolor=white:borderw=3:bordercolor=black@0.8:x=(w-text_w)/2`;
  - `y` by position: `(h-text_h)/2` for center, `h*0.72` for lower_third, `h*0.08` for top;
  - `enable='between(t,<s>,<e>)'`;
  - `alpha='if(lt(t,<s+f>),(t-<s>)/<f>,if(gt(t,<e-f>),(<e>-t)/<f>,1))'`.

  Text goes through files, so title text needs no escaping. The tool refuses an output or font path containing `'` or `:` (exit 2).
- **Music:** `[m]atrim=start=0:end=<T s>,asetpts=PTS-STARTPTS,afade=t=in:d=<in s>,afade=t=out:st=<(T - out) s>:d=<out s>,volume=<gain>dB` mixed with the game audio `volume=<game_gain>dB` by `amix=inputs=2:duration=first:normalize=0`. Without music, the game audio goes out as it is.
- **Output:** `-map [vout] -map [aout] -c:v libx264 -preset slow -crf <crf> -pix_fmt yuv420p -c:a aac -b:a 192k -movflags +faststart -y OUT.mp4`.
- **Seconds** are printed as ms / 1000 with three decimals.
- **`--dry-run`** prints the argv, one `shlex.quote`d argument per line, after a first line `# total_ms <T>`. It creates no file and runs nothing. It neither checks that clip, music or font files exist nor calls `fc-match`; the font prints as `<fc-match>` when unset.
- **A real run:**
  - checks that every input file exists (exit 2, `edit: missing file '<path>'`);
  - resolves the font (exit 2, `edit: no font found; set "font"` when `fc-match` fails);
  - writes the title files into `<OUT>.edit/`;
  - runs ffmpeg; a non-zero exit gives exit 1 and ffmpeg's stderr is passed through.
- **Validation errors** exit 2 with `edit: <message>` on stderr. The messages:
  - `clips[<k>]: out_ms must exceed in_ms`;
  - `clips[0]: xfade_ms must be 0`;
  - `clips[<k>]: xfade_ms must be below both clip lengths`;
  - `titles[<k>]: ends after the clip (<e> > <T>)`;
  - `titles[<k>]: fade_ms exceeds half the duration`;
  - `<path>: unknown key '<key>'`, with `<path>` such as `clips[2]` or `output`;
  - `<path>: <key> is required`;
  - `<path>: <key> must be <type>`.

### Public API sketch (module `tools/clip_edit/edit.py`)

```python
def load_edit(path: pathlib.Path) -> dict:
    """Reads and validates an edit list; returns it with every default filled in and every path
    made absolute against the list's directory.

    Raises EditError(message) with the messages of the plan's Design on the first violation, in
    document order (output, font, clips in order, titles in order, music). Does not touch any file
    but `path`.
    """

def total_ms(edit: dict) -> int:
    """sum(out_ms - in_ms) - sum(xfade_ms) over the clips of a validated edit."""

def build_command(edit: dict, out_path: pathlib.Path, font: str) -> list[str]:
    """The full ffmpeg argv (starting with "ffmpeg") for a validated edit, per the plan's Design
    (inputs, -filter_complex graph, maps, encoder flags, -y out_path). Pure: equal inputs give
    equal argv; title text files are referenced as <out_path>.edit/title_<k>.txt, k from 0."""

def main(argv: list[str]) -> int:
    """CLI: EDIT.json OUT.mp4 [--dry-run]; returns the exit code (0, 1 ffmpeg failed, 2 bad
    input). Wrong argument count prints usage to stderr and returns 2."""

class EditError(Exception):
    """A bad edit list; str() is the message printed after "edit: "."""
```

### Blast radius

New package `tools/clip_edit` only: `edit.py`, `BUILD.bazel` and `examples/demo_edit.json`. No C++ target is touched, so no dependent counts. About 30 to 50 coder turns.

### Derived data

None.

## Acceptance criteria

- `python3 tools/clip_edit/edit.py tools/clip_edit/examples/demo_edit.json out.mp4 --dry-run` exits 0. Its first line is `# total_ms <T>`, with T computed from the example by the timeline rule.
- `build_command` puts one `-i` per clip in order, then the music; uses `xfade`/`acrossfade` exactly for clips with `xfade_ms > 0` and `concat` otherwise; has one `drawtext` per title; and has an `amix` only with music.
- Each validation error in Design returns exit 2 with its exact message.
- With ffmpeg on PATH, a real render of two generated 2 s test clips (ffmpeg `testsrc2` and `sine`) with a 300 ms crossfade and one title gives an mp4 that `ffprobe` reports as follows:
  - one h264 video stream at the output size and fps, and one aac stream;
  - a duration within one frame of `total_ms`.

## Test contract

Tests live in `tools/clip_edit/` as `py_test` (`legacy_create_init = False`), importing `edit` as a module.

- **`load_edit`.**
  - Defaults filled in, and relative paths resolved against the list's directory.
  - Every error message of Design, including an unknown key at top level, in `output`, in a clip, in a title and in music.
  - `xfade_ms` equal to a neighbour's length (error), and one below it (ok).
  - A title ending exactly at `T` (ok), and at `T + 1` (error).
  - `fade_ms` at exactly half the duration (ok), and one above (error).
- **`total_ms`:** no crossfades; crossfades; one clip.
- **`build_command`:**
  - input order;
  - the filter kinds per join (relation to `xfade_ms`);
  - xfade offsets equal to the timeline so far minus `d`;
  - title `enable` windows from `start_ms`/`duration_ms`;
  - an `audio: false` clip uses `anullsrc`;
  - no `amix` without music;
  - equal inputs give equal argv.
- **`main`:** wrong argument count (2); `--dry-run` creates no file (temporary directory stays empty) and calls no subprocess.
- **Smoke:** as in the acceptance criteria. It is skipped with a reason when `shutil.which("ffmpeg")` is None. It generates its inputs with ffmpeg into the test's temporary directory and sets `font` to a font it finds with `fc-match`, skipping when there is none.
- **Do not test:** encoder quality or exact pixel output; the default font's identity.

## Playtest steps

`P-REP-21`: render `tools/clip_edit/examples/demo_edit.json` after pointing its `clips` at two real captures (or any two mp4 files with sound), then watch `out.mp4`.
- **Correct:** a cut at the first boundary, a soft crossfade at the second, a centred title that fades in and out, a lower-third, and music ducked under game sound.
- **Wrong:** a black flash at a cut, a title flicker, or audio out of sync after the crossfade.

## Sequencing

1. `edit.py` with `EditError`, `load_edit`, `total_ms` and `main` (`--dry-run` printing `# total_ms` only) plus `BUILD.bazel` (`py_library` `edit`).
2. `build_command` and the full dry-run output.
3. The real run (file checks, font resolution, title files, subprocess) and `examples/demo_edit.json`.

This plan touches only the new package, so it runs in parallel with any other plan.

## Open questions

None.

## Out of scope / follow-ups

- Speed ramps or freeze frames in the edit step.
- Brand assets (a logo end card, a chosen display font) once the developer picks them.
