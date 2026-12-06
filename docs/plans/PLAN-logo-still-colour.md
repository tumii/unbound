# PLAN-logo-still-colour: the settled logo as a 1920×1080 PNG in any glow colour

Status: ready
Pair: low
Runway: `PLAN-RUNWAY-advent-videos.md`, piece T2 (phase A: runs on `main`).
Backlog source: `docs/backlog/short-videos.md` via the runway's decision: "each video opens with the still logo … each video gets its own logo colour (piece T2)". The runway's spec: "a `--color <hex>` option (glow and outline) on the frame renderer, 1920×1080 PNG for `clip_edit` image clips".
Concept sources: none (tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Each advent video's assembly opens on the finished logo in its own colour. `make_logo_anim.py --still OUT.png --color '#ffb347'` writes that frame as a PNG that `clip_edit` takes as an image clip.

## Scope

- In:
  - `tools/logo/logo_anim.py`: `frame_svg` takes an optional glow colour.
  - `tools/logo/make_logo_anim.py`: a new `--still OUT.png` mode and a `--color HEX` option (valid with `--still` and `--frame`); the pure helper `parse_colour`; usage docstring.
- Out:
  - the animation's own colours;
  - `make_logo.py` and the committed SVGs and headers (`--check` outputs are unchanged);
  - `make_title.py` colours;
  - an animated single letter (the runway's alternative, not planned).

## Current state

- `make_logo_anim.py` modes are mutually exclusive: `--check`, `--stills DIR`, `--frame T OUT.svg`, `--video [DIR]`. It also takes `--width`, `--height` (default 1080), `--fps`, `--hold-ms` and `--dry-run`.
  - `--frame` writes `logo_anim.frame_svg(t, 1920, 1080, "#000000")` as SVG.
  - `--stills` pipes `frame_svg(...)` into `rsvg-convert -w W -h H -o PNG` (`_write_stills`, `make_logo_anim.py:77-93`).
  - `_require(tool)` raises the exit-2 usage error when a tool is missing.
  - `main` maps a `_UsageError` to exit 2 with "make_logo_anim: <message>".
- `logo_anim.frame_svg(t, width, height, background=None)` (`logo_anim.py:897-933`):
  - draws every glowing element (shield edge, letters, patch) in one colour, `"#%02x%02x%02x" % glow_rgb(t)`;
  - the glow filter blurs the source graphic, so the glow takes that colour too;
  - the shield's fill is `make_logo.SHIELD_FILL` (black).
- `glow_rgb(t)` is `make_logo.GLOW` (`#8fd6a0`) outside the faction pulse.
- The video holds the settled mark after `logo_anim.DURATION_S` (11.0 s; `frame_times`), so `frame_svg(DURATION_S, …)` is the finished logo.
- `clip_edit` image clips take a PNG and a `duration_ms` (`tools/clip_edit/edit.py`, kind `image`).
- Tests: `tools/logo/logo_anim_test.py` (`py_test logo_anim_test`) parses `frame_svg` with ElementTree and calls the CLI's `main`. Tests needing `rsvg-convert` skip without it.

## Design

### `logo_anim.frame_svg`

The signature becomes `frame_svg(t, width, height, background=None, glow=None)`:

```python
def frame_svg(t, width, height, background=None, glow=None):
    r"""\brief A standalone SVG of the scene at time t.
    \detail ... (unchanged text) ...
    glow None draws every glowing element in glow_rgb(t); a "#rrggbb" string (lowercase, as
    parse_colour returns it) draws them all in that colour instead, at every t. The shield's fill
    stays make_logo.SHIELD_FILL and the background stays `background`."""
```

The only code change is `colour = glow if glow is not None else "#%02x%02x%02x" % glow_rgb(t)`.

### `make_logo_anim.py`

- **`parse_colour`:**
  ```python
  def parse_colour(text):
      r"""\brief The colour `text` names, as "#rrggbb" in lowercase.
      \detail Accepts "#rrggbb" or "rrggbb", hex digits in any case. Anything else (another length,
      a non-hex digit, an empty string, "#rgb") raises ValueError("not a colour: <text>")."""
  ```
- **New mode `--still OUT.png`**, in the mutually exclusive group:
  - It writes the finished logo, `frame_svg(logo_anim.DURATION_S, W, H, BACKGROUND, glow)`, as a PNG through `rsvg-convert -w W -h H -o OUT.png` (SVG on stdin, as `_write_stills` does).
  - W = `--width` (default 1920), H = `--height` (default 1080). Both must be at least 16, otherwise usage error "--still needs a size of at least 16x16".
  - It creates OUT's parent directory.
  - Exit 0 on success. Exit 1 when `rsvg-convert` fails, with its stderr printed. Exit 2 when `rsvg-convert` is missing.
- **`--color HEX`:**
  - Valid with `--still` and `--frame`, where it sets `glow` to `parse_colour(HEX)`.
  - Absent: `glow` None, which keeps today's colour.
  - With any other mode, or with no mode: usage error "--color needs --still or --frame" (exit 2).
  - A value `parse_colour` rejects: usage error "--color: not a colour: <HEX>" (exit 2).
- **Usage docstring:** the usage lines gain `python3 tools/logo/make_logo_anim.py --still OUT.png [--color HEX] [--width 1920] [--height 1080]` and `--frame T OUT.svg [--color HEX]`, plus one paragraph describing `--still` and `--color` as above.

No other file changes. `--check` outputs are unchanged, so `make_logo_anim_check_test` stays green.

### Blast radius

2 Python files in `tools/logo/` and no BUILD change (`logo_anim_test` already lists both sources). No C++ dependents. About 15 coder turns.

### Derived data

None. The committed outputs do not change.

## Acceptance criteria

1. `python3 tools/logo/make_logo_anim.py --still generated/logo_still/amber.png --color '#ffb347'` exits 0 and writes a 1920×1080 PNG (`file` or `ffprobe` shows the size; name the command and its output in the commit message).
2. `python3 tools/logo/make_logo_anim.py --still generated/logo_still/default.png` writes the logo in `#8fd6a0`.
3. `--color zzz` with `--still`, and `--color '#ffb347'` without `--still` or `--frame`, exit 2 with the messages above.
4. `python3 tools/logo/make_logo_anim.py --check` exits 0; `bazel test //tools/logo/...` is green.

## Test contract

`parse_colour`:
- **Accepted:** `"#FFB347"`, `"ffb347"` and `"#ffb347"` all give `"#ffb347"`.
- **Rejected with ValueError:** `"#fff"`, `"#ffb3477"`, `"#ffb34g"`, `""` and `"ffb34"`.

`frame_svg(t, w, h, bg, glow)`:
- **With a colour:** at `DURATION_S` and at a time inside the faction pulse, every stroke or fill that `glow=None` draws in `glow_rgb(t)` is drawn in the given colour, and no element carries `glow_rgb(t)`'s colour (unless it is the same string).
- **Unchanged parts:** the shield's fill and the background rect keep their colours.
- **Default:** `glow=None` gives exactly today's document.

CLI (`main`):
- **Usage errors:** `--color` without a mode, `--color` with `--video` or `--stills`, and a bad colour each return 2.
- **Size:** `--still` with `--width 8` returns 2.
- **Smoke** (skipped without `rsvg-convert`): `--still <tmp>/s.png --color '#4fc3f7' --width 320 --height 180` returns 0 and writes a PNG whose header gives 320×180.
- **Do not test:** pixel colours of the PNG, or the glow's blur.

## Playtest steps

P-VIS-12 (logo still in a colour): run
```sh
python3 tools/logo/make_logo_anim.py --still generated/logo_still/amber.png --color '#ffb347'
```
then the same with `#4fc3f7` and with no `--color`, and view the three PNGs full screen.
- **Correct:** each is the finished logo (shield, letters) on black, in its one colour, glow included, the glow the same strength as in the logo video's last frame.
- **Wrong:** a second colour anywhere but the black shield fill; the logo off-centre or cut.

## Sequencing

1. `logo_anim.frame_svg`'s `glow` parameter.
2. `make_logo_anim.py`: `parse_colour`, `--still`, `--color` and the docstring.

Each step leaves `bazel test //tools/logo/...` green.

## Out of scope / follow-ups

- The colour of each video's logo is decided in each assembly plan (V2-asm first).

## Open questions

None.

## Ready checklist (planner)

- [x] Every changed function has `\brief`/`\detail` with its input classes.
- [x] Every claim is cited from `make_logo_anim.py`, `logo_anim.py`, `make_logo.py` and the test file.
- [x] No geometric premise; no probe needed.
- [x] P-VIS-12 is free; no "with tests" in coder steps.
- [x] Blast radius filled in; fits `low`.
- [x] Acceptance criteria cover every "In" line; open questions are empty.
