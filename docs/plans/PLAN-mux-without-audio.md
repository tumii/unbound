# PLAN-mux-without-audio: mux.py warns and muxes video only when audio.wav is missing

Status: ready
Pair: low
Backlog source: developer request in a planning session, 2026-12-02: "small patch plan for mux to just warn if no audio is there but to generate". Context: a capture crashed before writing `audio.wav` (see `PLAN-capture-download-buffer.md`), and `mux.py` refused its 1954 good frames.
Concept sources: none (tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A capture directory with frames but no `audio.wav`, such as a crashed or aborted capture, still becomes an mp4. `mux.py` prints a warning and writes a video-only file instead of exiting 2.

## Scope

- In: `build_command` gains an `audio` flag. `main` refuses only a missing first frame; a missing `audio.wav` gives a stderr warning and a video-only mux.
- Out:
  - Making `./play --capture` write audio incrementally.
  - Silence padding.
  - Changes to ffmpeg settings for the video stream.

## Current state

Read at `868a7e4`.
- `tools/capture/mux.py`:
  - `build_command(capture_dir, out_path, fps)` returns the fixed argv in its docstring. It contains `-i <dir>/audio.wav` and `-c:a aac -b:a 192k`.
  - `main` exits 2 with "mux: <DIR> holds no capture (frame_000000.png and audio.wav)" when either `frame_000000.png` or `audio.wav` is missing (lines 61-68). It exits 3 when ffmpeg is missing; otherwise it returns ffmpeg's exit code.
- `tools/capture/mux_test.py:60-68`, `test_a_missing_file_alone_exits_2_with_the_no_capture_message`: subtests (frame, audio) in {(F, T), (T, F), (F, F)}, all expecting exit 2 and that message. The (T, F) case contradicts this plan.
- `tools/capture/mux_smoke_test.py`: a six-frame capture with audio, checked with ffprobe (one h264 and one aac stream). It skips without ffmpeg.
- `docs/status/network.md:25` says mux "joins frames and audio". The orchestrator updates it.

## Design

`build_command(capture_dir: str, out_path: str, fps: int, audio: bool = True) -> list[str]`:
- `audio=True` gives today's argv, unchanged.
- `audio=False` gives the same argv without `"-i", f"{capture_dir}/audio.wav"` and without `"-c:a", "aac", "-b:a", "192k"`:
  `["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-framerate", str(fps), "-i", f"{capture_dir}/frame_%06d.png", "-c:v", "libx264", "-crf", "16", "-pix_fmt", "yuv420p", "-movflags", "+faststart", out_path]`.

`main`, in order:
1. Usage and `--fps` errors, as today.
2. A missing `frame_000000.png` gives exit 2 with the stderr line "mux: <DIR> holds no capture (frame_000000.png)".
3. ffmpeg missing gives exit 3, as today.
4. A missing `audio.wav` gives the stderr line "mux: warning: <DIR> has no audio.wav; writing video only". Then `build_command(..., audio=False)`.
5. Return ffmpeg's exit code.

The ffmpeg check comes before the warning, so a run that cannot mux prints no warning.
The module docstring and `main`'s docstring state the new rule and the exact strings.

### Blast radius

`tools/capture/mux.py` and `tools/capture/mux_test.py` (the minimal edit below). One module, no C++, no dependents beyond the two tests. Rough coder turns: 10.

### Derived data

None.

## Acceptance criteria

1. `build_command`'s docstring lists both argv forms. `audio` defaults to `True`, and the default argv is identical to today's.
2. `main`'s docstring lists the exit codes and the three stderr strings above, exactly.
3. The coder keeps the tree green with one minimal edit to `mux_test.py:60-68`:
   - The subtests become the two frame-missing cases (F, T) and (F, F).
   - They expect "mux: <d> holds no capture (frame_000000.png)".
   - Nothing else in the test file changes.
4. `bazel test //tools/capture/...` and `tools/run_tests.sh` pass, as do the gate scripts.

## Test contract

`tools/capture/mux_test.py`:
- `build_command` with `audio=False`:
  - the exact argv above;
  - no element names `audio.wav`;
  - no `-c:a`;
  - fps and paths follow the arguments.
- `build_command` with the default is unchanged; the existing test stays.
- `main`:
  - Frames without audio, with ffmpeg stubbed on PATH the way the existing exit-3 test controls PATH: the warning line on stderr, the exit code is the stub's, and the stub received the video-only argv.
  - Frames without audio and no ffmpeg: exit 3, and no warning on stderr.
  - No first frame (with or without audio): exit 2 and the new message.
- `mux_smoke_test.py` (real ffmpeg, skips without it): add a six-frame capture without `audio.wav`. ffprobe shows exactly one h264 stream and no audio stream, and stderr has the warning.
- Do not test: ffmpeg's own output or encoding quality.

## Playtest steps

None. The developer's crashed directory is the natural check: `python3 tools/capture/mux.py generated/routes/kata_frames generated/routes/kata_partial.mp4` warns and writes a silent mp4 of 1954 frames.

## Sequencing

1. `mux.py` (`build_command`, `main`, docstrings) and the minimal `mux_test.py` edit, in one commit.

Independent of every other plan.

## Out of scope / follow-ups

- Incremental `audio.wav` writing in `CaptureRun`, so a crash keeps the audio up to the last frame. This is only needed if captures still crash after `PLAN-capture-download-buffer`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function has its documented contract.
- [x] No numbers.
- [x] Current state cited from `mux.py` and its tests at `868a7e4`.
- [x] No probe needed (no geometry or search).
- [x] No playtest ID; no issue IDs.
- [x] No dependency edges.
- [x] Blast radius filled in.
- [x] Simulation invariants untouched.
- [x] Acceptance and test contract cover every "In" line.
- [x] Open questions empty.
