# PLAN-advent-11-invite: advent video 11, a message card ("come play with us")

Status: ready
Pair: low
Backlog source: none; the developer's brief in a planning session (2026-12-14), recorded here and in `docs/plans/PLAN-RUNWAY-advent.md` row 11:
- "add a short advent video 11; it only has a text message as its content (next to the logo and the ad): "come play with us", "2026-12-15 21:00 CET", "Unbound discord"".
- Decisions in the session: the time is written `21:00 cet` (a `:` glyph is added to the logo lettering, which has no capitals but the logo `U`); the three lines are drawn in **one size**, each centred; the card shows for **5 s** and its glow **runs through the faction colours like the logo's pulse in video 01** (`tools/logo/logo_anim.py` `glow_rgb`).
Concept sources: none (a presentation tool; no `guidance/` row touches it).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Video 11 invites viewers to the playtest on 2026-12-15 at 21:00 CET on the Unbound discord: logo, one animated message card, the ad card, about 10.4 s. It is needed today; the plan keeps to the existing advent tools (`assemble.py`, the logo lettering, `clip_edit`) and adds only a message card renderer and a second kind of video entry in `series.json`.

## Scope

- In:
  - `:` in the logo lettering (`tools/logo/alphabet.py`).
  - `tools/logo/make_message.py` (new): a card of 1 to 4 equal-size centred lines in the logo lettering, as a PNG still or as an mp4 whose glow colour runs green → MERC → CORE → DEEP effect colour → green once over the clip.
  - `tools/capture/advent/assemble.py`: a video entry with `message` instead of `titles`/`sections`, assembled as logo, message clip, ad card.
  - `series.json` entry `"11"`; `ASSEMBLY.md` and `LESSON.md` text; the render `generated/advent/final/11.mp4` (main checkout).
- Out:
  - Capitals other than `U`, any other new glyph (`,`, `!`, `?`).
  - A per-line or per-letter colour wave, several colour cycles, a different cycle length; the cycle is one pass over the card (developer may ask later).
  - Changing the ad card text or `timing` (issue 26-12-11-77 stays open, untouched).
  - `lesson.py` (it reads only `timing` and `ad` from `series.json`; see Current state).
  - Music or audio: video 11 is silent.

## Current state

- `tools/logo/alphabet.py`: `CHARS = "abcdefghijklmnopqrstuvwxyzU.-0123456789 "`; `check_text` refuses any other char (`"unsupported character ':'"`). `"."` is one dot `_dot(0.0, 0.0)` with `glyph_width` 0 (`_WIDTHS`); `i`/`j` carry a dot at `DOT_Y = -1.5 W`. `W = 30`, `make_logo.STROKE = 8`. `glyph_pieces`' docstring holds the glyph rules `alphabet_test` checks.
- `tools/logo/make_title.py`: `PX_PER_UNIT_AT_1080 = 2.4`, `TAGLINE_SCALE`, `MAX_WIDTH_SHARE = 0.9`, `BOX_TOP = -56.5`, `BOX_BOTTOM = 34.0`, `LINE_GAP = 8.0` (letter units); `line_box(x, baseline, scale, total)`; `line_svg(text, uid, box, scale, outline, colour=make_logo.GLOW)` draws one glowing line with any SVG colour; the document must define `make_logo.glow_filter("title")`.
- `tools/logo/make_ad.py`: the pattern to follow (`ad_layout` / `ad_svg` / `main`, `_UsageError`, `_Parser`, `_parse_size`, `MIN_SIZE = 64`, `BODY_MAX_SHARE = 0.85`, rsvg-convert via stdin, exit 0/1/2).
- `tools/logo/logo_anim.py`: `FACTION_ORDER = ("MERC", "CORE", "DEEP")`; `PALETTE_HEADER` (`src/unbound/world/team_palette.hpp`); `faction_effect_rgb(header_text)` → `{"MERC": (r,g,b), ...}`; `glow_rgb(t)`: `make_logo.GLOW` (`#8fd6a0`) outside the `pulse` beat (9.6–11.0 s), each faction's effect colour at pulse start + k·(len)/4, k = 1..3, linear per channel between keys, rounded. That is video 01's colour run.
- `tools/logo/make_logo_anim.py` `_write_video`/`video_commands`: frames rendered by rsvg-convert in a `ThreadPoolExecutor(os.cpu_count())`, encoded by ffmpeg to yuv420p H.264 crf 18.
- `tools/capture/advent/assemble.py`: `load_series` requires every video to be `{logo_from, titles (3), sections?}`; `build_edit` builds 9 clips; `expected_length_ms`; `main` measures three section files (exit 3 when missing), renders `logo_from.png`, `logo.png`, `title_1..3.png`, `ad.png` through `[sys.executable, <REPO>/tools/...]` and runs `tools/clip_edit/edit.py` on `<work>/assembly.json`.
- `tools/clip_edit/edit.py`: a `"file"` clip with `"audio": false` gets `anullsrc` of its length; image clips are silent; it does not run ffprobe.
- `lesson.py` calls `assemble.load_series` but reads only `timing` and `ad` (`lesson.py` main docstring: "NN need not be in its videos"), so a new video kind does not reach it.
- `series.json` holds videos 02–05; 06–10 are lessons. `logo_from` for 11 is `deep.player` (`PLAN-RUNWAY-advent.md` table).
- Docs naming the alphabet: `tools/capture/advent/ASSEMBLY.md` line "Titles and the ad use the alphabet…", `LESSON.md` `kicker`/`title` line, `docs/status/presentation.md` "Title cards" (orchestrator's).

## Design

Modules: `tools/logo` (alphabet, new `make_message.py`) and `tools/capture/advent` (assemble, series, docs). No C++; no new Bazel dependency edge (assemble calls `make_message.py` as a subprocess by path, as it calls `make_ad.py`).

### The `:` glyph

`CHARS` gains `":"`. `_PIECES[":"] = [_dot(0.0, 0.0), _dot(0.0, -W)]`, `_WIDTHS[":"] = 0.0`: the lower dot on the baseline like `"."`, the upper dot on the x-height centre line (the top of `a c e m n o …`'s centre line), so `21:00` reads at the letters' height. Layout and kerning are unchanged code (`_kern` works on samples).

### The message card (`tools/logo/make_message.py`)

Layout, at frame `width × height`: `s = PX_PER_UNIT_AT_1080 · height / 1080` (the title cards' size); `b = min(s, BODY_MAX_SHARE · width / (widest + STROKE))`, `widest` the largest `alphabet.layout(line)[1]`; every line at `b`, each line's visible span centred on `width / 2`, consecutive line boxes `LINE_GAP · b` apart, the stack centred vertically. For video 11 at 1920 × 1080: widest is "come play with us" at 654.2 units → 1589 px at `s` = 2.4 < 0.85 · 1920 = 1632, so `b = s` and all three lines are title size; the stack is 3 · 90.5 · 2.4 + 2 · 8 · 2.4 = 690 px of 1080. At 1280 × 720 the same ratios hold (`s` = 1.6). (Widths from `alphabet.layout` on the current tree; "2026-12-15 21.00 cet" is 648.7 units and a `:` adds no advance.)

Colour: one pass over the clip with the keys of `glow_rgb`'s pulse mapped onto shares: share 0 `GLOW`, 0.25 MERC, 0.5 CORE, 0.75 DEEP effect colour, 1 `GLOW`. Frame k of N shows share k / (N − 1), so the first and the last frame are green (the logo before it ends green; the ad after it is green). Video 11: N = 5000 · 60 / 1000 = 300 frames, a colour key every 1.25 s.

Video: N frames rendered by rsvg-convert in a thread pool of `os.cpu_count()` workers into a temporary directory, encoded with `ffmpeg -y -loglevel error -framerate <fps> -i <tmp>/frame_%05d.png -c:v libx264 -crf 18 -pix_fmt yuv420p <OUT>`; no audio stream.

### The message video (`assemble.py`, `series.json`)

```json
"11": {"logo_from": "deep.player",
       "message": {"lines": ["come play with us", "2026-12-15 21:00 cet", "Unbound discord"],
                   "ms": 5000}}
```

Clips: `logo_from.png` (`logo_hold_ms + logo_fade_ms`), `logo.png` (`logo_ms − logo_hold_ms`, `fade` crossfade `logo_fade_ms`), `message.mp4` (`[0, ms)`, `audio: false`), `ad.png` (`ad_ms`); the last two join by a `fade_ms` fade through black. Length `logo_ms + ms + ad_ms − 2 · fade_ms` = 2000 + 5000 + 4000 − 600 = **10400 ms**.

### Public API sketch

`tools/logo/alphabet.py` (changed docstrings only where they list chars):

```python
CHARS = "abcdefghijklmnopqrstuvwxyzU.:-0123456789 "

def glyph_pieces(ch):
    r"""... (existing rules) ... "." is one dot at (0, 0); ":" is exactly two dots (zero-length
    line pieces), at (0, 0) and at (0, -W). ..."""

def glyph_width(ch):
    r"""\brief ... 0 for "i", ".", ":"; ..."""
```

`tools/logo/make_message.py` (new):

```python
MAX_LINES = 4
BODY_MAX_SHARE = 0.85          # make_ad's share; the widest line fits 85 % of the frame width
MIN_SIZE = 64

def message_layout(lines, width, height):
    r"""\brief Where the card's lines go, in pixels.
    \pre width >= 64 and height >= 64 (ints), else ValueError("size must be at least 64x64");
    1 <= len(lines) <= MAX_LINES, else ValueError("1 to 4 lines, got <n>").
    \detail Returns {"scale": b, "lines": [box, ...]}, one make_title.line_box per line in order.
    s = make_title.PX_PER_UNIT_AT_1080 * height / 1080; b = min(s, BODY_MAX_SHARE * width /
    (widest + make_logo.STROKE)), widest the largest alphabet.layout(t, 0, 0)[1] over lines.
    Relations, all within 1e-6 px:
      - every line: left + right == width (each line centred on its own);
      - line[i+1] top - line[i] bottom == make_title.LINE_GAP * b;
      - line[0] top + line[-1] bottom == height (the stack centred vertically);
      - every line's visible width (right - left) <= BODY_MAX_SHARE * width;
      - b <= s, and b == s when (widest + STROKE) * s <= BODY_MAX_SHARE * width.
    Errors, ValueError, in this order: the size; the line count; alphabet.check_text of each
    line in order -> "line <i>: " + message (i from 1); a stack taller than the frame (line[0]
    top < 0) -> "card is <h> px tall, more than the frame's <height> px" (<h> = height - 2 *
    line[0] top, rounded to an int). Pure."""

def message_svg(lines, width, height, colour):
    r"""\brief The card as an SVG document string, its glow in `colour`.
    \pre as message_layout (same errors, same order); colour is "#rrggbb" (6 hex digits, any
    case), else ValueError("colour must be #rrggbb, got '<colour>'"), checked after the layout.
    \detail viewBox "0 0 <width> <height>", width/height attributes equal to the size; the first
    drawn element is a full-frame rect filled #000000; then each line drawn by make_title.line_svg
    at message_layout's box and scale, outline make_logo.OUTLINE, colour `colour`, ids starting
    "line<i>" (i from 1); defs hold make_logo.glow_filter("title"). Every id is unique. The
    document differs between two colours only in the glow rects' fill. Pure."""

def cycle_rgb(share, palette):
    r"""\brief The glow colour at `share` of one colour run, as an (r, g, b) tuple of ints 0..255.
    \pre 0 <= share <= 1, else ValueError("share must be in [0, 1], got <share>"); palette maps
    each of logo_anim.FACTION_ORDER to an (r, g, b) tuple (logo_anim.faction_effect_rgb's
    result), else KeyError.
    \detail Keys: share 0 and 1 -> make_logo.GLOW; 0.25, 0.5, 0.75 -> palette["MERC"],
    palette["CORE"], palette["DEEP"] (FACTION_ORDER in order); linear per channel between
    neighbouring keys, rounded to the nearest int. The same run as logo_anim.glow_rgb over the
    pulse beat: for t in that beat, cycle_rgb((t - start) / (end - start), palette) equals
    glow_rgb(t) within 1 per channel. Pure."""

def frame_colours(duration_ms, fps, palette):
    r"""\brief The colour of each video frame as "#rrggbb" strings (lower-case hex).
    \pre duration_ms and fps are positive ints with duration_ms * fps divisible by 1000 and N =
    duration_ms * fps / 1000 >= 2, else ValueError("duration_ms * fps / 1000 must be a whole
    number of at least 2 frames").
    \detail N entries; entry k is cycle_rgb(k / (N - 1), palette), so the first and last entries
    are make_logo.GLOW. Pure."""

def main(argv):
    r"""\brief CLI: make_message.py OUT --line TEXT [--line TEXT ...] [--size WxH]
    [--duration-ms MS] [--fps N]. Returns the exit code.
    \detail Without --duration-ms: OUT.png, the card in make_logo.GLOW (width x height, opaque).
    With --duration-ms: OUT must end in ".mp4" (else exit 2, "make_message: a video needs an
    .mp4 OUT"); a silent H.264 yuv420p video of exactly N = MS * fps / 1000 frames at fps (default
    60), frame k being message_svg(lines, w, h, frame_colours(MS, fps, palette)[k]) with palette =
    logo_anim.faction_effect_rgb(logo_anim.PALETTE_HEADER.read_text()); its duration is MS.
    --size defaults to 1920x1080 (a video needs even sides, else exit 2). Exit 2 on bad input
    before any file is written and before any tool is looked up ("make_message: <message>" on
    stderr): argparse errors (no --line included), a bad --size, every message_layout /
    frame_colours error. Exit 1 when rsvg-convert or (for a video) ffmpeg is missing
    ("make_message: <tool> not found") or fails (its stderr printed). Exit 0 after writing OUT.
    Missing parent directories are created; frames live in a temporary directory that is
    removed."""
```

`tools/capture/advent/assemble.py` (changed and new):

```python
def load_series(path):
    r"""... (existing contract) ... A video is either a titles video {logo_from, titles,
    sections?} (unchanged rules) or a message video {logo_from, message}: an entry holding
    "message" allows no other key but logo_from ("videos.<NN>: unknown key 'titles'" /
    "'sections'"). "message" is an object with exactly the keys "lines" and "ms": lines a list
    of 1 to 4 non-empty strings, else "videos.<NN>.message: lines must be a list of 1 to 4
    non-empty strings"; ms an int above timing.fade_ms, else "videos.<NN>.message: ms must be an
    integer above fade_ms"; unknown or missing keys give the existing "<where>: unknown key" /
    "<where>: <key> is required" with where "videos.<NN>.message", checked before lines and ms.
    An entry with neither titles nor message gives "videos.<NN>: titles is required". Message
    text is not checked against the alphabet here (make_message refuses it at render time)."""

def message_length_ms(timing, message_ms):
    r"""\brief A message video's timeline length: logo_ms + message_ms + ad_ms - 2 * fade_ms.
    \pre timing is load_series's "timing"; message_ms > fade_ms. Pure."""

def build_message_edit(series, video, message_file, assets):
    r"""\brief The clip_edit list of a message video: {"output": OUTPUT, "clips": [4 clips]}.
    \pre series["videos"][video] holds "message"; message_file is an absolute path string;
    assets maps "logo_from", "logo", "ad" to absolute path strings.
    \detail Clips: {"image": logo_from, "duration_ms": logo_hold_ms + logo_fade_ms}; {"image":
    logo, "duration_ms": logo_ms - logo_hold_ms, "xfade_ms": logo_fade_ms, "transition":
    "fade"}; {"file": message_file, "in_ms": 0, "out_ms": message.ms, "audio": false};
    {"image": ad, "duration_ms": ad_ms}. The last two carry "xfade_ms": fade_ms and
    "transition": "black", or with fade_ms 0 "xfade_ms": 0 and no "transition" (build_edit's
    rule). Its clip_edit length equals message_length_ms(timing, message.ms). Pure."""

def main(argv):
    r"""... (existing contract for titles videos) ... For a message video: --sections is accepted
    and ignored; no section file is looked up or measured (no exit 3, no ffprobe). Renders, when
    not a dry run, in order: logo_from.png and logo.png (as for a titles video), then message.mp4
    via make_message as [<work>/message.mp4, "--line", <line> per line in order,
    "--duration-ms", str(ms), "--fps", str(OUTPUT["fps"])], then ad.png (as for a titles video).
    --work receives logo_from.png, logo.png, message.mp4, ad.png and assembly.json. The dry run
    prints build_message_edit's list and writes nothing. Success prints "assemble: wrote <out>
    (<message_length_ms> ms)". A failed make_message prints "assemble: make_message failed",
    exit 1."""
```

### Blast radius

- `//tools/logo:alphabet.py` (in `:make_title`'s srcs): 8 targets depend (`//:smoke`, `:lesson`, `:lesson_smoke_test`, `:lesson_test`, `:alphabet_test`, `:make_ad_test`, `:make_title`, `:make_title_test`). Adding a char changes no existing glyph.
- `//tools/capture/advent:assemble`: 7 targets (`//:smoke`, `:assemble`, `:assemble_test`, `:assemble_smoke_test`, `:lesson`, `:lesson_test`, `:lesson_smoke_test`). The titles-video path keeps its contract.
- `make_message.py` is new and has no dependants.
- Size: 6 coder files (alphabet.py, make_message.py, assemble.py, series.json, ASSEMBLY.md, LESSON.md), 2 modules, about 40 coder turns.

### Derived data

- `docs/art/logo/*.svg`, `logo_svg.hpp`, `logo_anim_svg.hpp`: not touched (make_logo does not use the alphabet); `:make_logo_check_test` stays green.
- `generated/advent/final/11.mp4`: new render, in scope. Finals 02–10: unchanged, not re-rendered.
- No kernel hash, snapshot or map data.

## Acceptance criteria

- `alphabet.check_text("2026-12-15 21:00 cet")` is None; `glyph_pieces(":")` is two dots at (0, 0) and (0, −W); `glyph_width(":")` is 0.
- `make_message.message_layout` meets every relation in its docstring for the video-11 lines at 1920 × 1080 and 1280 × 720, with `scale == PX_PER_UNIT_AT_1080 · height / 1080` at both (no line hits the 85 % cap).
- `tools/capture/advent/series.json` holds `"11"` exactly as in Design.
- `python3 tools/capture/advent/assemble.py 11 --dry-run` prints 4 clips; their clip_edit length is 10400 ms.
- `generated/advent/final/11.mp4` (main checkout) exists; `ffprobe` gives a duration of 10.40 s ± 0.02 s at 1920 × 1080, 60 fps.
- Assembling 02 (`assemble.py 02 --dry-run`) prints the same 9-clip list as before the change.
- `ASSEMBLY.md` documents the message video (format, clip order, length formula, the 11 row with `logo_from` `deep.player`, `make_message.py` check commands at 1080 and 720) and lists `:` in the alphabet; `LESSON.md`'s alphabet list names `:`.

## Test contract

Tests are the tester's; the coder writes none. New target `//tools/logo:make_message_test` (srcs `alphabet.py`, `make_logo.py`, `make_title.py`, `logo_anim.py`, `make_message.py`, `make_message_test.py`; data `//src/unbound/world:team_palette.hpp`; `target_compatible_with` Linux, as `make_ad_test`).

- `alphabet`: `":"` in `CHARS`; `check_text` accepts `"21:00"`, still refuses `","` and `"C"`. Existing `alphabet_test` `test_widths` lists width-W exceptions in `special = set("i.jlsfrtmw -1")`; `":"` joins it (the colon is 0 wide). Every existing glyph rule that iterates `CHARS` holds for `":"` (samples inside `-ASCENDER..DESCENDER`, x in `[0, width]`).
- `message_layout`: classes 1, 3 and 4 lines; a single long line that hits the 85 % cap (scale below `s`, visible width ≤ 0.85·width + 1e-6); sizes 1920×1080, 1280×720, 64×64 boundary (accepted unless the stack overflows), 63×1080 rejected; 0 and 5 lines rejected with the count message; a bad char in line 2 → `"line 2: unsupported character …"`; error order (size before count before text). Relations from the docstring, not pixel literals.
- `message_svg`: starts with the black full-frame rect; ids unique; two colours give documents equal after replacing the fill strings; `"#8FD6A0"` accepted, `"8fd6a0"` and `"#8fd6a"` rejected with the colour message.
- `cycle_rgb`: share 0 and 1 → GLOW; 0.25/0.5/0.75 → the palette's MERC/CORE/DEEP; a midpoint between two keys is the channel-wise rounded mean; −1e-9 and 1 + 1e-9 rejected; relation to `logo_anim.glow_rgb` over the pulse beat (sample ≥ 20 times, within 1 per channel) with the repository palette.
- `frame_colours`: (5000, 60) → 300 entries, first and last `GLOW` lower-case; (1000, 60) → 60; (33, 30) and (16, 60) rejected (not a whole frame count); (500, 2) rejected (1 frame); (1000, 2) → 2 entries, both GLOW; 0 or negative args rejected.
- `make_message.main` (stub rsvg-convert/ffmpeg via PATH or the subprocess seam as `make_ad_test` does): exit 2 cases write nothing; `--duration-ms` with a `.png` OUT → 2; odd `--size` with a video → 2.
- `assemble.load_series`: a message video loads; `titles` or `sections` beside `message` → unknown key; `lines` empty or 5 long → lines message; `ms` equal to `fade_ms` → ms message, `fade_ms + 1` accepted; `ms` as bool rejected; neither key → `titles is required`; the committed `series.json` loads.
- `build_message_edit` / `message_length_ms`: 4 clips in order with the docstring's keys; `fade_ms` 0 → no `transition` on clips 3–4; `edit.load_edit` length equals `message_length_ms` (as `assemble_test` does for `build_edit`).
- `assemble.main` (stubbed subprocess seam): a message video renders make_logo_anim ×2, make_message, make_ad in that order with the documented argv; no section lookup, no ffprobe, no exit 3 with an empty `--sections` dir; dry run writes nothing; a failing make_message → exit 1 and the documented line.
- Smoke (extend `assemble_smoke_test`, tag `smoke`, skips without ffmpeg/ffprobe/rsvg-convert): a temporary `series.json` with a message video of `ms` 1000 assembled for real; ffprobe duration equals `message_length_ms` within 20 ms, 1920 × 1080.
- Do not test: the palette's colour values, `PX_PER_UNIT_AT_1080`, the 85 % share as a literal beyond the relation, rendered pixels.

## Playtest steps

- P-REP-95 Advent video 11, the invite. Watch `generated/advent/final/11.mp4` (10.4 s) at 1080p; rebuild with `python3 tools/capture/advent/assemble.py 11` from the main checkout (no display needed). Correct: the logo opens in the DEEP player colour and turns green; a dip to black; three lines in one size, each centred, "come play with us", "2026-12-15 21:00 cet", "Unbound discord", the colon read as a colon; their glow starts green, passes through the MERC, CORE and DEEP colours in turn and ends green, at an even pace; a dip to black; the ad card to the end. Wrong: a line clipped or wider than the frame, lines of different size, a colour jump between frames, the colon read as a dot or an "i". Over-corrected: the colour run so fast it flickers, or the colours so pale the faction colours cannot be told apart.

Supersedes no step.

## Sequencing

1. `alphabet.py`: `:` in `CHARS`, `_PIECES`, `_WIDTHS`, docstrings (`glyph_pieces`, `glyph_width`, `check_text`'s example list). `alphabet_test` fails on `test_widths` until the tester adds `":"` to `special`; the tester's change lands in the same branch.
2. `tools/logo/make_message.py` per the API sketch (modelled on `make_ad.py`; the frame pool on `make_logo_anim._write_video`). No BUILD change by the coder (the tester adds `make_message_test`).
3. `assemble.py`: `load_series`, `message_length_ms`, `build_message_edit`, `main` per the sketch; the titles-video path unchanged.
4. `series.json` entry `"11"`; `ASSEMBLY.md` (message video section, alphabet line, 11 row; check commands `python3 tools/logo/make_message.py generated/advent/message_check/msg_1080.png --line "come play with us" --line "2026-12-15 21:00 cet" --line "Unbound discord"` and the same with `--size 1280x720` to `msg_720.png`); `LESSON.md` alphabet list.
5. Render: `python3 tools/capture/advent/assemble.py 11` (writes the main checkout's `generated/advent/final/11.mp4`); run the two check commands and look at both PNGs.

Disjoint from the video-10 plans (`PLAN-advent-10-*` touch `tools/capture/advent/10/` and `lesson.json`), so it may run beside them; it shares no file with them.

Docs for the orchestrator at merge: `docs/status/presentation.md` "Title cards" alphabet list gains `:`, a line for `make_message.py` and the message video; `docs/MAP.md` `tools/logo` line names `make_message.py`; `PLAN-RUNWAY-advent.md` row 11 → landed.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise (layout widths computed with `alphabet.layout` on the current tree); derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants: not touched (offline tooling).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
