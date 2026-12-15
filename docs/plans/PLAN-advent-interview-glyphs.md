# PLAN-advent-interview-glyphs: glyphs, a strike hook and a Kokoro line speaker for the interview videos

Status: ready
Pair: low
Backlog source: none; the developer's brief in a planning session (2026-12-15), recorded in `docs/plans/PLAN-advent-interview.md` "Backlog source". This plan is the first of two; the second (`PLAN-advent-interview`) builds the three videos on it.
Concept sources: none (offline presentation tooling; no `guidance/` row touches it).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The interview videos 12–14 show their questions and bullet points in the logo lettering, which today has only lowercase letters, digits, `.`, `:`, `-`, space and the logo `U`. This plan adds the glyphs the texts need (`?`, `,`, `D`, a heart, a lightning bolt and the shrug kaomoji `¯\_(ツ)_/¯`), lets a line carry extra strokes (for the strike-through), packages `make_message` as a library, and adds a one-line Kokoro speaker for the interviewer's voice. Nothing existing changes its output.

## Scope

- In:
  - `tools/logo/alphabet.py`: 13 new chars `D , ? _ ¯ \ / ( ) ♥ ⚡ ツ` (code points below) with pieces, widths and docstring rules.
  - `tools/logo/make_title.py`: `line_svg` gains `extra=()`, centre-line pieces drawn into the line's mask like glyph strokes.
  - `tools/logo/BUILD.bazel`: a `py_library` `:make_message` visible to `//tools/capture/advent`.
  - `tools/voice/speak.py` (new) and its `py_library` in `tools/voice/BUILD.bazel`.
  - Docs that list the alphabet: `tools/capture/advent/ASSEMBLY.md`, `tools/capture/advent/LESSON.md` (the alphabet sentence only), and the check commands below in `ASSEMBLY.md`.
- Out:
  - Other capitals (`T`, `A`, `I`: the developer chose lowercase `tribes`, `t:a`, `ai`), any other new glyph.
  - `lesson.py`: its texts stay printable ASCII; the non-ASCII glyphs are not offered there.
  - The interview composer, the videos, the question recordings (`PLAN-advent-interview`).
  - Re-rendering any final video (02–11 are unchanged: no existing glyph and no default `line_svg` output changes).

## Current state

- `tools/logo/alphabet.py`: `CHARS = "abcdefghijklmnopqrstuvwxyzU.:-0123456789 "`; pieces in `_PIECES` (lambdas of `_line`, `_arc`, `_dot`), widths in `_WIDTHS` (default `W`); `glyph_pieces` returns `make_logo.glyph_pieces(ch)` for `LOGO_LETTERS = "onubdU"`. Constants in letter units: `W` 30, `R` 15, `SMALL_R` 9, `ASCENDER` 52.5, `DESCENDER` 30, `TOP_Y` = −(ASCENDER − R) = −37.5, `DASH_WIDTH` 18, `LETTER_GAP` 12.6. `_two` computes a tangent point the way the heart needs. Kerning is sample-based (`_kern`), so new glyphs need no kerning table. The `glyph_pieces` docstring holds the glyph rules `alphabet_test` checks: every arc of radius `R` or `SMALL_R`; every sample within `0 <= x <= glyph_width` and `-ASCENDER <= y <= DESCENDER` (the `U` excepted).
- `make_logo.sample_piece` accepts arcs with `a1 > 2π` (as `_two` uses); `piece_d` draws a zero-length line as a dot.
- `tools/logo/make_title.py` `line_svg(text, uid, box, scale, outline, colour=make_logo.GLOW)` → `(defs, body)`: the mask holds every glyph's full stroke (white, `STROKE`), then every glyph's stroke less `2 * outline` (black), then the `U` outline parts; the mask and the glow rect cover the line box plus `GLOW_MARGIN` (16) letter units. `_stroke_mask_part(ch, tf, outer, outline)` draws one glyph's part.
- `tools/logo/BUILD.bazel`: `:make_title` (`alphabet.py`, `make_logo.py`, `make_title.py`, visibility `//tools/capture/advent:__pkg__`); `make_message.py` and `logo_anim.py` are only test sources (`:make_message_test`, with data `//src/unbound/world:team_palette.hpp`).
- `tools/voice/generate_standin.py`: `shape(samples, rate)` (trim above 0.01 plus 30 ms, 5 ms fades, peak −3 dBFS, PCM16 values), `write_wav(path, values, rate)` (mono PCM16); `main` imports `kokoro_onnx` after argument parsing. `:generate_standin` is a `py_library` without visibility.
- Kokoro on this machine: venv `generated/kokoro/venv` (Python 3.14, kokoro-onnx 0.4.7), models `generated/kokoro/models/kokoro-v1.0.onnx` and `voices-v1.0.bin` (main checkout, git-ignored). `af_heart` is in the voices file (read with numpy in the planning session). Probe `probes/interview-cues-1/` (BASE `e85bdce`): `hi` in `am_onyx` through `shape` gives 0.506458 s at 24000 Hz, equal to the committed `sounds/voice/standin_deep/hi.wav`, so Kokoro runs deterministically here.
- Docs naming the alphabet: `ASSEMBLY.md` "Titles and the ad use the alphabet of `tools/logo/alphabet.py` (lowercase a to z, 0 to 9, `.`, `:`, `-`, space and the logo's capital `U`)"; `LESSON.md` `kicker`/`title` bullet "(lowercase a to z, 0 to 9, `.`, `:`, `-`, space, capital `U`)".

## Design

Modules: `tools/logo` (alphabet, make_title, BUILD), `tools/voice` (speak, BUILD), two docs in `tools/capture/advent`. No new dependency edge between packages (`:make_message` uses only `tools/logo` files and the existing data label).

### The glyphs

All in letter space (baseline y = 0, y grows down), pieces in this order, widths as given. Constants as in Current state.

| char | code point | width | pieces |
|---|---|---|---|
| `D` | U+0044 | `W` | line (0, 0)→(0, −ASCENDER); line (0, −ASCENDER)→(R, −ASCENDER); arc about (R, TOP_Y), radius R, 1.5π→2π; line (W, TOP_Y)→(W, −R); arc about (R, −R), radius R, 0→0.5π; line (R, 0)→(0, 0) |
| `,` | U+002C | 0.25 W | line (0.25 W, 0)→(0, 0.5 W) |
| `?` | U+003F | `W` | arc about (R, TOP_Y), radius R, π→2.5π; line (R, TOP_Y + R)→(R, −0.5 W); dot (R, 0) |
| `_` | U+005F | 0.6 W | line (0, 0)→(0.6 W, 0) |
| `¯` | U+00AF | 0.6 W | line (0, −ASCENDER)→(0.6 W, −ASCENDER) |
| `\` | U+005C | 0.75 W | line (0, −ASCENDER)→(0.75 W, 0) |
| `/` | U+002F | 0.75 W | line (0, 0)→(0.75 W, −ASCENDER) |
| `(` | U+0028 | R | arc about (R, TOP_Y), radius R, π→1.5π; line (0, TOP_Y)→(0, DESCENDER − R); arc about (R, DESCENDER − R), radius R, 0.5π→π |
| `)` | U+0029 | R | arc about (0, TOP_Y), radius R, 1.5π→2π; line (R, TOP_Y)→(R, DESCENDER − R); arc about (0, DESCENDER − R), radius R, 0→0.5π |
| `♥` | U+2665 | 2 W | line (W, 0)→T_L; arc about (R, TOP_Y), radius R, θ_L→2π; arc about (3R, TOP_Y), radius R, π→3π − θ_L; line T_R→(W, 0) |
| `⚡` | U+26A1 | `W` | line (0.75 W, −ASCENDER)→(0, −0.8 W); line (0, −0.8 W)→(W, −W); line (W, −W)→(0.25 W, 0) |
| `ツ` | U+30C4 | 1.2 W | line (0, −1.15 W)→(0.2 W, −0.8 W); line (0.45 W, −1.3 W)→(0.65 W, −0.95 W); line (1.2 W, −1.4 W)→(1.2 W, −R); arc about (1.2 W − R, −R), radius R, 0→0.5π; line (1.2 W − R, 0)→(0.3 W, 0.3 W) |

- **Heart.** The lobes are the circles of radius R about (R, TOP_Y) and (3R, TOP_Y); they touch at (W, TOP_Y), the dip. The tip is (W, 0). T_L is the point where a line from the tip touches the left lobe on its outer side (the tangent point with the smaller x), θ_L its angle about the lobe centre (SVG sense, in (0.5π, π)); T_R = (2W − T_L.x, T_L.y), the mirror image about x = W. Computed like `_two` (`reach = hypot`, `along = sqrt(reach² − R²)`, heading ± `asin(R / reach)`, pick the smaller x). Values on the current constants (computed in the planning session): T_L ≈ (4.138, −27.155), θ_L ≈ 0.7578 π. Height: the lobe tops reach y = −ASCENDER, the tip y = 0 (lining, like the digits).
- **Reading.** `D` is the `0` with a square left side; `?` hooks from the left over the top round to a short stem, its dot 15 units below the stem as the `i` dot sits 15 above its stem; the shrug's `\` and `/` are the arms, `¯` the raised hands, `_` the shoulders; `ツ` is two short ticks at the upper left and a stem that bends left over a quarter circle into a short tail below the baseline.
- Every new glyph meets the existing rules (arc radii R; samples within `[0, width] × [−ASCENDER, DESCENDER]`); `( ) ,` and `ツ` reach below the baseline, `( )` to `DESCENDER`.

`CHARS` becomes, in this order:

```python
CHARS = "abcdefghijklmnopqrstuvwxyzUD.:,?-_¯\\/()0123456789♥⚡ツ "
```

Measured with these pieces in memory (planning session, `alphabet.layout` on the current tree): "what is the origin story of Unbound?" 1315.5 units, "tribes ♥" 284.8, "t:a ♥" 176.5, "fps ⚡ ping ⚡" 400.0, ":D" 42.6, "¯\_(ツ)_/¯" 263.2, "like zero chance that this becomes popular?" 1560.1.

### The strike hook

`line_svg(..., extra=())`: `extra` is a sequence of make_logo pieces in the line's letter space (origin at the line's origin, the space of `alphabet.layout(text, 0, 0)`). Each is drawn into the mask exactly as a glyph piece: its full stroke appended after the glyphs' full strokes (white, `STROKE`, round caps), its reduced stroke appended after the glyphs' reduced strokes (black, `STROKE − 2 * outline`), so a strike and the letters it crosses form one hollow outline, as joined letters of the logo do. The mask area and the glow rect are unchanged (line box plus `GLOW_MARGIN`); a piece outside it is clipped. With `extra` empty the returned `(defs, body)` are character for character what they are today.

### `speak.py`

`tools/voice/speak.py` speaks one text with one Kokoro voice into a shaped WAV (the shaping of the stand-in packs). It runs with the Kokoro venv's interpreter; under any other interpreter it fails cleanly.

```sh
generated/kokoro/venv/bin/python tools/voice/speak.py --model generated/kokoro/models/kokoro-v1.0.onnx \
  --voices generated/kokoro/models/voices-v1.0.bin --voice af_heart --lang en-us \
  --text "What is the origin story of Unbound?" --out generated/advent/12/question.wav
```

### Public API sketch

`tools/logo/alphabet.py` (docstrings extended; no signature changes):

```python
CHARS = "abcdefghijklmnopqrstuvwxyzUD.:,?-_¯\\/()0123456789♥⚡ツ "

def glyph_pieces(ch):
    r"""... (existing rules, which every new char meets) ...
    Symbols: "D" is a stem at x = 0 from the baseline to y = -ASCENDER, bars along y = -ASCENDER
    and y = 0 from x = 0 to x = R, and the right side of "0" (two quarter arcs of radius R
    about (R, TOP_Y) and (R, -R) joined by a stem at x = W); "," is one line from (0.25 W, 0) to
    (0, 0.5 W); "?" is an arc of radius R about (R, TOP_Y) from pi to 2.5 pi, a line from
    (R, TOP_Y + R) to (R, -0.5 W) and a dot at (R, 0); "_" and "¯" are one line of length
    0.6 W along y = 0 and y = -ASCENDER, from x = 0; "\\" runs from (0, -ASCENDER) to (0.75 W, 0)
    and "/" from (0, 0) to (0.75 W, -ASCENDER); "(" and ")" are mirror images about x = R / 2:
    a quarter arc of radius R into a stem at x = 0 (resp. x = R) from y = TOP_Y to
    y = DESCENDER - R and a quarter arc out, reaching y = -ASCENDER and y = DESCENDER;
    "♥" (heart) has two arcs of radius R about (R, TOP_Y) and (3R, TOP_Y), which meet at
    (W, TOP_Y), and two lines from the tip (W, 0), each tangent to its arc at the arc's other
    end (the line's direction is perpendicular to the radius there, within 1e-9); its pieces are
    mirror-symmetric about x = W (within 1e-9) and reach y = -ASCENDER; "⚡" (lightning) is
    three lines through (0.75 W, -ASCENDER), (0, -0.8 W), (W, -W), (0.25 W, 0) in that order;
    "ツ" is two lines of the ticks (0, -1.15 W)-(0.2 W, -0.8 W) and (0.45 W, -1.3 W)-
    (0.65 W, -0.95 W), a stem at x = 1.2 W from y = -1.4 W to y = -R, a quarter arc of radius R
    about (1.2 W - R, -R) from 0 to 0.5 pi and a line from (1.2 W - R, 0) to (0.3 W, 0.3 W)."""

def glyph_width(ch):
    r"""\brief The advance box width of `ch`: 0 for "i", ".", ":"; 0.25 W for ","; SMALL_R for
    "j", "l"; R for "(", ")"; 2 SMALL_R for "s"; 0.6 W for "-", "_", "¯"; 0.75 W for "f",
    "r", "t", "\\", "/"; 1.2 W for "ツ"; 2 W for "m", "w", "♥"; ONE_WIDTH for "1"; SPACE
    for " "; W for every other char of CHARS (so "D", "?", "⚡", "0" and "2"-"9").
    \pre ch is one character of CHARS; anything else raises KeyError."""

def check_text(text):
    r"""... "U", "D", the digits and every symbol of CHARS (":", ",", "?", "-", "_", "¯",
    "\\", "/", "(", ")", "♥", "⚡", "ツ") are supported; "Grab" ->
    "unsupported character 'G'", "a;b" -> "unsupported character ';'"."""
```

`tools/logo/make_title.py`:

```python
def line_svg(text, uid, box, scale, outline, colour=make_logo.GLOW, extra=()):
    r"""\brief One line of text as SVG (defs, body), drawn as make_logo.lettering draws, its glow
    rect filled `colour`, with optional extra strokes.
    \detail (existing contract) ... `extra` is a sequence of make_logo pieces ("line" or "arc")
    in the line's letter space (the space of alphabet.layout(text, 0, 0); the line's origin is
    (0, 0)). Each is drawn into the mask as a glyph piece is: its full stroke (white,
    make_logo.STROKE, round caps) after every glyph's full stroke and its reduced stroke (black,
    STROKE - 2 * outline) after every glyph's reduced stroke, both inside the same translated
    group, so in the mask's markup each extra piece's full stroke precedes the first reduced
    stroke and its reduced stroke follows the last glyph's reduced stroke. The mask area and the
    glow rect do not depend on `extra`. With extra empty (the default) the result equals,
    character for character, the result without the parameter. Ids do not depend on `extra`."""
```

`tools/voice/speak.py` (new):

```python
def main(argv):
    r"""\brief CLI: speak.py --model PATH --voices PATH --voice NAME --lang LANG --text TEXT
    --out OUT.wav [--speed S]. Speaks TEXT with one Kokoro voice into one WAV; returns the exit
    code.
    \detail Writes OUT (parent directories created) as PCM16 mono at the rate Kokoro returns, the
    samples being generate_standin.shape(Kokoro(model, voices).create(TEXT, voice=NAME,
    speed=S, lang=LANG)) (so trimmed, faded and peak-normalized exactly as the stand-in packs),
    written by generate_standin.write_wav; prints "<OUT> <seconds with 3 decimals>s" and returns
    0. --speed defaults to 1.0.
    Exit 2 (argparse's own message and exit, or "speak: <message>" on stderr) before kokoro_onnx
    is imported and before any file is written: a missing required option, an unknown option,
    --text that is empty or only spaces ("speak: --text must not be empty"), --speed not a
    number above 0 ("speak: --speed must be above 0"), --out not ending in ".wav" ("speak: --out
    must end in .wav").
    Exit 1, nothing written: kokoro_onnx cannot be imported ("speak: kokoro_onnx not installed;
    run speak.py with the Kokoro venv's python"), or Kokoro raises while loading or speaking
    ("speak: kokoro failed: <exception text>").
    kokoro_onnx is imported inside main after the checks (`from kokoro_onnx import Kokoro`), so a
    caller may place a stub module "kokoro_onnx" in sys.modules."""
```

BUILD additions (labels from `bazel query`):

```python
# tools/logo/BUILD.bazel
# The message card and the faction colour run, for the advent interview composer.
py_library(
    name = "make_message",
    srcs = [
        "logo_anim.py",
        "make_message.py",
    ],
    data = ["//src/unbound/world:team_palette.hpp"],
    imports = ["."],
    visibility = ["//tools/capture/advent:__pkg__"],
    deps = [":make_title"],
)

# tools/voice/BUILD.bazel
# Speaks one text with one Kokoro voice into a shaped WAV; needs kokoro_onnx only when it runs.
py_library(
    name = "speak",
    srcs = ["speak.py"],
    imports = ["."],
    deps = [":generate_standin"],
)
```

### Blast radius

- `//tools/logo:alphabet.py`: 9 dependants (`//:smoke`, `:make_title`, `:alphabet_test`, `:make_title_test`, `:make_ad_test`, `:make_message_test`, `//tools/capture/advent:lesson`, `:lesson_test`, `:lesson_smoke_test`). No existing glyph changes, so no existing layout changes.
- `//tools/logo:make_title`: 4 dependants (query lists 5 with itself). `line_svg`'s default output is unchanged.
- `//tools/voice:generate_standin`: 1 dependant (`:generate_standin_test`); not edited.
- Size: 7 files (`alphabet.py`, `make_title.py`, `tools/logo/BUILD.bazel`, `speak.py`, `tools/voice/BUILD.bazel`, `ASSEMBLY.md`, `LESSON.md`), Python only, about 30 coder turns.

### Derived data

- `docs/art/logo/*.svg`, `logo_svg.hpp`, `logo_anim_svg.hpp`: not touched (`make_logo` does not use the alphabet).
- Finals `generated/advent/final/02.mp4`–`11.mp4`: unchanged, not re-rendered.
- No kernel hash, snapshot or map data.

## Acceptance criteria

- `alphabet.check_text` returns None for each of: "what is the origin story of Unbound?", "why are you doing this project, there is", "tribes ♥", "t:a ♥", "fps ⚡ ping ⚡", ":D", "¯\_(ツ)_/¯" (the shrug written in Python as `"¯\\_(ツ)_/¯"`).
- Every char of `CHARS` except " " meets the glyph rules of `glyph_pieces` (radii, box, vertical band), the new ones included; the heart's two lines are tangent to their arcs and the glyph is mirror-symmetric about x = W.
- `make_title.line_svg` with `extra=()` returns the same `(defs, body)` as before for every title, tagline and message the series uses (`make_title_test`, `make_message_test`, `make_ad_test`, `lesson_test` stay green unchanged).
- `bazel build //tools/logo:make_message //tools/voice:speak` succeeds; `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.
- `python3 tools/voice/speak.py --model x --voices y --voice af_heart --lang en-us --text hi --out "$TMPDIR/hi.wav"` under the system python exits 1 with the "not installed" line and writes nothing.
- The check PNGs of step 4 exist (main checkout `generated/advent/glyph_check/glyphs_1080.png`, `glyphs_720.png`) and `ASSEMBLY.md` lists the commands.
- `ASSEMBLY.md` and `LESSON.md` name the extended alphabet; `LESSON.md` says lesson texts stay printable ASCII, so the symbols `¯ ♥ ⚡ ツ` are for the interview cards only.

## Test contract

Tests are the tester's; the coder writes none.

- `alphabet_test` (existing target): update the cases that name a newly supported char as unsupported (`"a,b"` → use `"a;b"`; the `UNSUPPORTED` list loses any of the 13 new chars); `test_widths_follow_the_documented_classes` takes the new width classes from `glyph_width`'s docstring (special set grows by the 12 non-`W` chars). New cases from the docstring: every rule over `CHARS` holds for the new chars (the existing loops over `GLYPHS` cover the box and band once `GLYPHS` follows `CHARS`); heart: two arcs of radius R about (R, TOP_Y) and (3R, TOP_Y), the line ends at (W, 0), tangency (dot product of line direction and radius at the touch point within 1e-9), mirror symmetry of the sample set about x = W (each sample's mirror within SAMPLE_STEP of a sample), a sample within SAMPLE_STEP of y = −ASCENDER; `?` dot at (R, 0); `(`/`)` reach −ASCENDER and DESCENDER and mirror each other about x = R/2; `,` and `ツ` reach below the baseline; `check_text` accepts each acceptance text and still refuses `"G"`, `"T"`, `";"`, `"!"`; `layout` of `"(a)"` places three glyphs, each `LETTER_GAP` from the previous by the existing kerning relation.
- `make_title_test`: `line_svg(..., extra=())` equals the call without `extra` for three texts (title, tagline, one with `U`); with one line piece in `extra` the mask contains exactly one more white stroke and one more black stroke than without, the white one before the first black stroke and the black one after the last glyph's black stroke; ids unchanged; the glow rect's attributes unchanged.
- New `//tools/voice:speak_test` (srcs `speak_test.py`, deps `:speak`, `target_compatible_with` Linux): each exit-2 case of the docstring (missing `--text`, empty text, `"   "`, `--speed 0`, `--speed -1`, `--out x.mp3`) writes nothing; without `kokoro_onnx` → exit 1 and the "not installed" line; with a stub `kokoro_onnx.Kokoro` whose `create` returns a known float list and rate 24000 → exit 0, the file is mono PCM16 at 24000 Hz and its samples equal `generate_standin.shape` of the stub's list; a stub that raises → exit 1, "speak: kokoro failed: …", nothing written.
- Smoke: none (no runnable entry point beyond `speak.py`, whose real run needs the Kokoro venv; step 4's PNG commands exercise the glyphs end to end).
- Do not test: the exact tangent point coordinates as literals, the ticks' or tail's exact numbers beyond the docstring's relations, rendered pixels, Kokoro's audio.

## Playtest steps

None. The look of the new glyphs is judged by the art critic on step 4's PNGs (ask: every symbol reads as itself at 1080 and 720; the heart reads as a heart, the bolt as lightning, `¯\_(ツ)_/¯` as the shrug); a human sees them again in the interview videos' steps of `PLAN-advent-interview`.

Supersedes no step.

## Sequencing

1. `alphabet.py`: helper `_heart()` beside `_two`, the 13 entries in `_PIECES` and `_WIDTHS`, `CHARS`, the three docstrings. `alphabet_test` fails until the tester's updates (same branch).
2. `make_title.py`: `extra` in `line_svg` and its docstring.
3. `tools/logo/BUILD.bazel` `:make_message`; `tools/voice/speak.py` and `tools/voice/BUILD.bazel` `:speak` (the tester adds `:speak_test`).
4. Check renders and docs. From the worktree, with `MAIN=$(git rev-parse --path-format=absolute --git-common-dir)/..`:
   ```sh
   python3 tools/logo/make_message.py "$MAIN/generated/advent/glyph_check/glyphs_1080.png" --line 'what is the origin story of Unbound?' --line 'tribes ♥ t:a ♥ fps ⚡ :D' --line '¯\_(ツ)_/¯ zero-ping feel' --line 'why are you doing this, there is'
   python3 tools/logo/make_message.py "$MAIN/generated/advent/glyph_check/glyphs_720.png" --size 1280x720 --line 'what is the origin story of Unbound?' --line 'tribes ♥ t:a ♥ fps ⚡ :D' --line '¯\_(ツ)_/¯ zero-ping feel' --line 'why are you doing this, there is'
   ```
   Look at both PNGs. Then `ASSEMBLY.md`: the alphabet sentence lists lowercase a to z, 0 to 9, the logo's capital `U`, `D`, `.`, `:`, `,`, `?`, `-`, `_`, `¯`, `\`, `/`, `(`, `)`, `♥`, `⚡`, `ツ` and space, and a "Glyph check" paragraph with the two commands (paths relative to the main checkout). `LESSON.md`: the `kicker`/`title` bullet names the same alphabet and that lesson texts stay printable ASCII.

Each step builds on its own; step 1 leaves `alphabet_test` red until the tester's commit on the branch.

Docs for the orchestrator at merge: `docs/status/presentation.md` "Title cards" alphabet list; `docs/MAP.md` `tools/voice/` line names `speak.py` (one text, one Kokoro voice, shaped WAV) and `tools/logo` names the `:make_message` library.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (alphabet constants, the planning session's layout run on the current tree, probe `interview-cues-1` for Kokoro), and every criterion was recomputed from them.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometry: the heart's tangent point computed from the constants; widths measured with the pieces in memory. Derived data listed.
- [x] Playtest: none; the art critic's ask is named.
- [x] No playtest or issue IDs; no "with tests" in coder steps.
- [x] No new dependency edge between packages.
- [x] Blast radius filled in; 7 files, Python only.
- [x] Simulation invariants: not touched (offline tooling).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
