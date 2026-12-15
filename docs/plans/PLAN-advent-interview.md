# PLAN-advent-interview: advent videos 12–14, the developer interview

Status: ready (start after `PLAN-advent-interview-glyphs` has merged; it needs that plan's glyphs, `line_svg(extra=)`, `//tools/logo:make_message` and `tools/voice/speak.py`)
Pair: normal
Backlog source: none; the developer's brief in a planning session (2026-12-15), quoted:
> we are doing 3 more parts in the advent series. This time it is an "interview" with the main developer. 3 videos are 3 questions with an answer each. The questions can be read by our voice engine (take the best-rated voice from kokoro, I think its some AE female voice) as interviewer for these questions: 1) What is the origin story of Unbound? 2) What differentiates Unbound from the next-best AI slop game? 3) Why are you doing this project, there is like zero chance that this becomes popular?
> Question is always a fullscreen card in unbound font, white. Then, black with question in small on top. I have waves with the answer but want visualization of some words/bullet points per video
> 1) Tribes <3 / T:A <3 (where a </3) is build.. better even: draw a real heart (add it to the font) and strike it through during the point) / fps (lighning symbol) ping (lightning symbol) / freedom of movement / design docs 2013 / hubris => points pop up when I talk about them and stay. all in unbound font/green, colorway pulsing while I talk about them. the hubris point comes after I talked and has 3s of the full colorway
> 2) one prompt (strike it through) => software engineering (below right of it in next line)) / graphics engine with game (strike through) => game with graphics engine (below right of it in next line) / zero-ping feel / all the fps
> 3) :D / ¯\_(ツ)_/¯ / sharing is caring
> answers are in question1,2,3.wav

Decisions in the session: lowercase texts (`tribes`, `t:a`, `ai`; no new capitals); every video keeps the series frame (logo first, ad card last); "freedom of movement" is the first point of video 12, at the sentence "I'm a big fan of movement-based shooters", because points stack in the order they are spoken; in video 13 the struck line comes first and the replacement under it, as for "one prompt"; the cue times come from a transcription (probe below); the interviewer voice is Kokoro `af_heart` (the top-rated voice, American English female).
Concept sources: none (offline presentation tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Three advent videos (12, 13, 14), each one interview question and the developer's recorded answer. The interviewer's voice reads the question over a full-screen white card. The answer then plays over a black screen with the question small at the top, and bullet points in the green logo lettering pop up as they are spoken, pulse through the faction colours while they are talked about, and stay. Two points get struck through and replaced. A new composer `interview.py` builds them from a small JSON file per video, in the style of `lesson.py`.

## Scope

- In:
  - `tools/capture/advent/interview.py` (new): the interview file format, the answer screen's layout, colour, pop and strike rules, the per-frame SVG, the two segment videos with audio, the edit list, the CLI.
  - `tools/capture/advent/BUILD.bazel`: `py_library` `:interview`.
  - `tools/capture/advent/12/interview.json`, `13/interview.json`, `14/interview.json` (new), exactly as in Design.
  - `tools/capture/advent/INTERVIEW.md` (new): the format, layout, timing, how to make the inputs, the stills.
  - Inputs and renders in the main checkout: `generated/advent/NN/question.wav` (Kokoro), `generated/advent/NN/answer.wav` (copies of the developer's recordings), finals `generated/advent/final/12.mp4`, `13.mp4`, `14.mp4`, stills.
- Out:
  - Any change to `assemble.py`, `lesson.py`, `series.json` (interview videos need not be in `series.json`; the composer reads only `timing` and `ad` there, as `lesson.py` does).
  - Moving the question card into the top line (an animated transition); the joins are the series' fades through black.
  - Music, subtitles of the answer, a title card.
  - Deleting or moving the developer's `question1.wav`–`question3.wav` in the main checkout root (copied, never moved).
  - Cue retiming beyond the table below; the developer tunes `interview.json` afterwards.

## Current state

- `tools/capture/advent/assemble.py`: `load_series(path)` (checks `timing` `{logo_ms 2000, logo_hold_ms 300, logo_fade_ms 1000, title_ms 1500, ad_ms 4000, fade_ms 300}`, `ad`, `videos`), `SERIES_PATH`, `LOGO_FROM` (six tokens), `OUTPUT = {"width": 1920, "height": 1080, "fps": 60, "crf": 18}`; `build_message_edit` shows the clip pattern this plan follows (logo_from image `logo_hold_ms + logo_fade_ms`, logo image `logo_ms − logo_hold_ms` with a `fade` crossfade of `logo_fade_ms`, later joins `fade_ms` with `"transition": "black"`, with `fade_ms` 0 a hard join without `transition`). `main` renders the logo stills with `[sys.executable, <repo>/tools/logo/make_logo_anim.py, "--still", OUT, "--color", token]` and `[..., "--still", OUT]`, the ad with `make_ad.py OUT --heading H --line L ... [--signature S]`, through `subprocess.run` (the test seam), and runs `tools/clip_edit/edit.py EDIT OUT`.
- `tools/capture/advent/lesson.py`: the composer pattern (NN need not be in `series.json`; `--sections` default `<main>/generated/advent/NN`, `--work` default `<checkout>/generated/advent/NN/<name>`, `--out` default `<main>/generated/advent/final/NN.mp4`; git runs only for defaults not given; exit codes 0/1/2/3); imports `assemble` and inserts `tools/logo` into `sys.path`.
- `tools/clip_edit/edit.py`: a `"file"` clip with `"audio": true` takes its audio from the file (resampled to 48 kHz); joins with `xfade_ms` crossfade the audio (`acrossfade`) over the same span; image clips are silent (`anullsrc`).
- `tools/logo/make_message.py`: `message_layout(lines, w, h)` / `message_svg(lines, w, h, colour)` (1 to 4 lines in one size, the title cards' size shrunk only to fit 85 % of the width, centred, on black; `OUTLINE`), `cycle_rgb(share, palette)` (GLOW → MERC → CORE → DEEP effect colour → GLOW at shares 0, .25, .5, .75, 1, linear), `BODY_MAX_SHARE = 0.85`. `logo_anim.faction_effect_rgb(logo_anim.PALETTE_HEADER.read_text())` is the palette. After the glyphs plan: `//tools/logo:make_message` library, visible to this package.
- `tools/logo/make_title.py`: `PX_PER_UNIT_AT_1080 = 2.4`, `TAGLINE_SCALE = 0.45`, `BOX_TOP = −56.5`, `BOX_BOTTOM = 34.0`, `LINE_GAP = 8.0` (letter units), `line_box(x, baseline, scale, total)`, `line_svg(text, uid, box, scale, outline, colour, extra=())` (after the glyphs plan). `make_logo.SMALL_OUTLINE = 2.2`, `make_logo.GLOW = "#8fd6a0"`, `make_logo.glow_filter("title")`, `make_logo.apply_transform(points, tf)` reads a layout item's transform.
- `alphabet.layout(text, 0, 0)` → `(items, total)`, items `(ch, transform)` for the non-space chars in order. After the glyphs plan the alphabet has `D , ? _ ¯ \ / ( ) ♥ ⚡ ツ`; measured widths (letter units): "what is the origin story of Unbound?" 1315.5, "what differentiates Unbound" 986.1, "from the next-best ai slop game?" 1170.3, "freedom of movement" 782.9, "graphics engine with game" 947.4, "software engineering" 724.0, "t:a ♥" 176.5.
- `rsvg-convert` takes about 1.3 s wall (0.4 s CPU) for a 1920 × 1080 frame with four glowing lines (planning session); the machine has 16 cores.
- The recordings (main checkout root, untracked): `question1.wav` 59.392 s, `question2.wav` 58.880 s, `question3.wav` 50.176 s, each 48 kHz stereo PCM16, integrated loudness −12.8, −12.4, −11.8 LUFS with peaks at +0.2 to +0.3 dBFS (ffmpeg `ebur128`). Kokoro output of `speak.py`: 24 kHz mono PCM16, peak −3 dBFS.

### Probe `interview-cues-1` (`probes/interview-cues-1/`, BASE `e85bdce`)

faster-whisper 1.2.1, `small.en`, int8, word timestamps on the three recordings; Kokoro `af_heart` through `generate_standin.shape` on the three questions.
- Sanity: the three durations match ffprobe; no word starts inside the ffmpeg-measured pauses of answers 1 and 3; Kokoro `hi`/`am_onyx` reproduces the committed `standin_deep/hi.wav` length (0.506458 s). One failed line: answer 2's "Also," is placed at 47.80 s, inside the pause ffmpeg measures at 46.88–48.48 s, so that cue uses the pause end, 48480 ms, not the transcript.
- Kokoro `af_heart`, shaped: question 1 1.969 s (47246 samples), question 2 3.629 s (87100), question 3 4.432 s (106368), at 24000 Hz.
- Cue rule fixed before the run: a point starts at the first word where its topic is named, and ends where the next point starts; the last spoken point ends with the last word. The cue words are in the tables below.

## Design

Module: `tools/capture/advent` only (new `interview.py`, its library, three data files, one doc). Dependencies: `:assemble`, `//tools/logo:make_message`, `//tools/logo:make_title` (both visible to this package). No C++.

### The video

Clips: `logo_from.png` (`logo_hold_ms + logo_fade_ms`), `logo.png` (`logo_ms − logo_hold_ms`, crossfaded in over `logo_fade_ms`), `question.mp4` (Q ms), `answer.mp4` (A ms), `ad.png` (`ad_ms`); the last three each join by a `fade_ms` fade through black, audio crossfaded by clip_edit.

```
length = logo_ms + Q + A + ad_ms - 3 * fade_ms = 5100 + Q + A   (committed timing)
Q = ceil50(LEAD_MS + question_wav_ms + QUESTION_HOLD_MS)          LEAD_MS 600, QUESTION_HOLD_MS 900
A = ceil50(LEAD_MS + max(answer_wav_ms, max until_ms) + ANSWER_HOLD_MS)   ANSWER_HOLD_MS 1500
ceil50(x) = the smallest multiple of 50 >= x (so A * 60 / 1000 frames is a whole number)
wav_ms = floor(frames * 1000 / rate)
```

`LEAD_MS` (600) is longer than `fade_ms` (300), so no speech falls inside a fade. With the probe's numbers:

| NN | `logo_from` | question wav | Q | answer wav | max until | A | length |
|---|---|---|---|---|---|---|---|
| 12 | `merc.effect` | 1968 | 3500 | 59392 | 61200 | 63300 | 71900 ms |
| 13 | `merc.player` | 3629 | 5150 | 58880 | 55700 | 61000 | 71250 ms |
| 14 | `core.effect` | 4432 | 5950 | 50176 | 48520 | 52300 | 63350 ms |

(`logo_from` continues the series cycle after video 11's `deep.player`.)

**Question segment** (`question.mp4`): the card `card.png` = `make_message.message_svg(card, 1920, 1080, "#ffffff")` rendered by rsvg-convert, held for Q ms; the question speech starts at `LEAD_MS`.
**Answer segment** (`answer.mp4`): N = A · 60 / 1000 frames; frame k shows `answer_svg(interview, τ_k, 1920, 1080, palette)` with τ_k = k · 1000 / 60 − LEAD_MS (the answer recording's clock, ms; negative during the lead); the recording starts at `LEAD_MS`. Frames whose SVG documents are equal are rendered once (the PNG is hard-linked under each frame name).

Audio of both segments: `[1:a]aresample=48000,aformat=channel_layouts=stereo,adelay=600:all=1,apad,loudnorm=I=-16:TP=-1.5:LRA=11,aresample=48000[a]`, cut by `-t` to the segment length, AAC 192 kbit/s; video H.264 crf 18 yuv420p at 60 fps. So the interviewer and the developer land at the same loudness (−16 LUFS) and the recordings' +0.3 dBFS peaks are brought below −1.5 dBTP.

```sh
ffmpeg -y -loglevel error -loop 1 -framerate 60 -i card.png -i question.wav -filter_complex "<chain>" -map 0:v -map "[a]" -t <Q/1000> -c:v libx264 -crf 18 -pix_fmt yuv420p -r 60 -c:a aac -b:a 192k question.mp4
ffmpeg -y -loglevel error -framerate 60 -i <tmp>/frame_%05d.png -i answer.wav -filter_complex "<chain>" -map 0:v -map "[a]" -t <A/1000> -c:v libx264 -crf 18 -pix_fmt yuv420p -c:a aac -b:a 192k answer.mp4
```

### The answer screen (1920 × 1080; every length scales with u = height / 1080)

- Background black. Question at the top: the `top` lines in white (`#ffffff`), at the tagline scale st = `PX_PER_UNIT_AT_1080 · TAGLINE_SCALE` · u = 1.08 u px per letter unit, `SMALL_OUTLINE`, each centred, the first box top at `MARGIN` · u (40), consecutive boxes `LINE_GAP · st` apart.
- Points: at sp = `POINT_SCALE` · u (1.2, half the title size) px per unit, `SMALL_OUTLINE`, in list order top to bottom; a point's `then` line sits under it, its visible left edge `INDENT` (120 units = 4 W) right of the point line's; `LINE_GAP · sp` between a point line and its `then` line, `POINT_GAP · sp` (16 units) between points. The column's lines share one visible left edge (except the indented `then` lines); the column's widest visible extent is centred on the frame; the column is centred vertically between the question's last box bottom + `MARGIN` · u and `height − MARGIN · u`. Positions are fixed from the start: a point not shown yet leaves its place empty.
- Colour of a shown point (its line, its `then` line and its strike): while `at_ms <= τ < until_ms` it runs the faction colour run `n` times, n = max(1, round((until − at) / pulse_ms)), share = frac(n · (τ − at) / (until − at)), colour `make_message.cycle_rgb(share, palette)`; afterwards `make_logo.GLOW`. With `pulse_ms` 3000, "hubris" (3000 ms) runs it exactly once, as the brief asks.
- Pop: a line appears at its `at_ms` (the `then` line at its own): over `POP_MS` (250) its opacity rises linearly 0 → 1 and its scale about its box centre goes from `POP_FROM` (0.6) to 1 along 1 − (1 − p)³; afterwards it is drawn without the wrapper group.
- Strike: from `strike.at_ms` a line piece grows from left to right over `STRIKE_MS` (300) through the struck chars, drawn through `line_svg(extra=...)` in the point's colour and lettering style. It runs from `STRIKE_OVERHANG` (0.3 W = 9 units) left of the first struck glyph's origin to 9 units right of the last struck glyph's origin + its width, at y = −W/2 (the middle of the x-height), or at y = −ASCENDER/2 when every struck glyph is "♥" (the heart's middle).

Fit at 1920 × 1080 (from the measured widths; the composer checks it and refuses otherwise):

| NN | top lines | points block | free height below the question | widest point line |
|---|---|---|---|---|
| 12 | 1 (1429 px of 1632) | 6 lines, 623 units = 748 px | 862 px | "freedom of movement" 949 px |
| 13 | 2 | 6 lines (2 `then`), 607 units = 728 px | 756 px | indent + "game with graphics engine" 1290 px |
| 14 | 3 | 3 lines, 303.5 units = 364 px | 650 px | "sharing is caring" 672 px |

### The three interview files (exactly)

Cue words from the probe, times in ms of the answer recording.

`tools/capture/advent/12/interview.json`:
```json
{
  "logo_from": "merc.effect",
  "card": ["what is the origin story", "of Unbound?"],
  "top": ["what is the origin story of Unbound?"],
  "pulse_ms": 3000,
  "points": [
    {"text": "freedom of movement", "at_ms": 1540, "until_ms": 6700},
    {"text": "tribes ♥", "at_ms": 6700, "until_ms": 10380},
    {"text": "t:a ♥", "at_ms": 10380, "until_ms": 30120,
     "strike": {"from": 4, "to": 5, "at_ms": 12760}},
    {"text": "fps ⚡ ping ⚡", "at_ms": 30120, "until_ms": 44800},
    {"text": "design docs 2013", "at_ms": 44800, "until_ms": 57100},
    {"text": "hubris", "at_ms": 58200, "until_ms": 61200}
  ]
}
```
Cues: "I'm a big fan of movement-based shooters" 1540; "tribes 1 and 2" 6700; "tribes ascent came out" 10380, strike at "though I did not like" 12760; "frame rate and on your ping" 30120; "me writing down some concepts" 44800, last word "game" ends 57100; "hubris" after the talk: the recording's last sound ends at 58.18 s (ffmpeg pause start), so 58200 to 61200.

`tools/capture/advent/13/interview.json`:
```json
{
  "logo_from": "merc.player",
  "card": ["what differentiates Unbound", "from the next-best", "ai slop game?"],
  "top": ["what differentiates Unbound", "from the next-best ai slop game?"],
  "pulse_ms": 3000,
  "points": [
    {"text": "one prompt", "at_ms": 7200, "until_ms": 12360,
     "strike": {"from": 0, "to": 10, "at_ms": 9140},
     "then": {"text": "software engineering", "at_ms": 11040}},
    {"text": "graphics engine with game", "at_ms": 12360, "until_ms": 23380,
     "strike": {"from": 0, "to": 25, "at_ms": 16660},
     "then": {"text": "game with graphics engine", "at_ms": 17600}},
    {"text": "zero-ping feel", "at_ms": 23380, "until_ms": 48480},
    {"text": "all the fps", "at_ms": 48480, "until_ms": 55700}
  ]
}
```
Cues: "WebGL one prompt" 7200, strike at "but a work of" 9140, "solid software architecture" 11040; "where I took care" 12360, strike at "a game that has" 16660, "a graphics engine attached" 17600; "The core of the game is a deterministic physics simulation … zero ping feel" 23380; "Also, it should run rather smoothly" at the pause end 48480 (see the probe's failed line), last word "resources" ends 55700.

`tools/capture/advent/14/interview.json`:
```json
{
  "logo_from": "core.effect",
  "card": ["why are you doing this project,", "there is like zero chance", "that this becomes popular?"],
  "top": ["why are you doing this project,", "there is like zero chance", "that this becomes popular?"],
  "pulse_ms": 3000,
  "points": [
    {"text": ":D", "at_ms": 2360, "until_ms": 8780},
    {"text": "¯\\_(ツ)_/¯", "at_ms": 8780, "until_ms": 41680},
    {"text": "sharing is caring", "at_ms": 41680, "until_ms": 48520}
  ]
}
```
Cues: "That's a really good point" 2360; "but I, well, I just wanted to give it a shot" 8780; "other projects might like some of the ideas" 41680; "sharing is caring" ends 48520.
(The JSON files are UTF-8 with the symbols written directly; `"¯\\_(ツ)_/¯"` is the JSON escape of the one backslash.)

### Public API sketch

`tools/capture/advent/interview.py` (new):

```python
"""Builds an advent interview video: logo, a question card read by the interviewer's voice, the
recorded answer over the question with bullet points that pop up, pulse and stay, the ad card.

Usage: python3 tools/capture/advent/interview.py NN [--sections DIR] [--work DIR] [--out FILE]
                                                 [--dry-run]
"""

LEAD_MS = 600            # silence before the speech of each segment; above fade_ms
QUESTION_HOLD_MS = 900   # card held after the question
ANSWER_HOLD_MS = 1500    # answer screen held after the later of the recording's end and the last until_ms
POP_MS = 250
POP_FROM = 0.6
STRIKE_MS = 300
STRIKE_OVERHANG = 0.3 * alphabet.W
MARGIN = 40              # px at 1080 rows
POINT_SCALE = 1.2        # px per letter unit at 1080 rows (half the title size)
POINT_GAP = 16.0         # letter units between points (2 LINE_GAP)
INDENT = 4 * alphabet.W  # letter units a then line starts right of its point line
QUESTION_COLOUR = "#ffffff"
MAX_TOP = 3
MAX_POINTS = 6

class InterviewError(Exception):
    r"""\brief A bad interview file; str() is the message printed after "interview: "."""

def load_interview(path):
    r"""\brief The interview file at `path`, checked, as a dict.
    \detail Format: {"logo_from": one of assemble.LOGO_FROM, "card": 1 to 4 strings, "top": 1 to
    MAX_TOP strings, "pulse_ms": int >= 100, "points": 1 to MAX_POINTS objects {"text": string,
    "at_ms": int >= 0, "until_ms": int > at_ms, "strike"?: {"from": int, "to": int, "at_ms":
    int}, "then"?: {"text": string, "at_ms": int}}}. No other key at any level; every listed
    key is required except "strike" and "then"; bool is not an int. Every text (card, top,
    point and then texts) passes alphabet.check_text. Points have strictly increasing at_ms.
    A strike has 0 <= from < to <= len(text), at least one non-space char in text[from:to], and
    at_ms <= strike.at_ms < until_ms; a then line has at_ms <= then.at_ms < until_ms.
    Raises InterviewError on the first violation in document order (top-level keys in the
    order logo_from, card, top, pulse_ms, points; inside a point text, at_ms, until_ms, strike,
    then), with "<path>: cannot read (<reason>)", "<path>: invalid JSON (<detail>)",
    "<where>: unknown key '<k>'", "<where>: <k> is required", "<where>: <k> must be <what>",
    "<where>: <check_text message>" for a text, "points[<i>]: at_ms must be above the previous
    point's", "points[<i>].strike: from/to must select a non-space char of the text",
    "points[<i>].strike: at_ms must be in [at_ms, until_ms)", "points[<i>].then: at_ms must be
    in [at_ms, until_ms)"; <where> is "interview", "card[<j>]", "top[<j>]", "points[<i>]",
    "points[<i>].strike" or "points[<i>].then" (0-based). Layout limits (widths, heights) are
    not checked here (answer_layout and make_message.message_layout do)."""

def wav_ms(path):
    r"""\brief The length of the WAV at `path` in ms: floor(frames * 1000 / rate).
    \pre path names a PCM WAV the stdlib wave module reads, else InterviewError("cannot read
    <path> as a WAV")."""

def answer_layout(top, points, width, height):
    r"""\brief Where the answer screen's lines go, in pixels.
    \pre width >= 64 and height >= 64 (ints), else ValueError("size must be at least 64x64");
    `top` is 1 to MAX_TOP strings; `points` is 1 to MAX_POINTS pairs (text, then_text or None);
    every text passes alphabet.check_text, else ValueError("top[<j>]: ..." / "points[<i>]: ..." /
    "points[<i>].then: ...", 0-based).
    \detail Returns {"top_scale": st, "top": [box, ...], "point_scale": sp, "points":
    [{"line": box, "then": box or None}, ...]}, every box a make_title.line_box. With
    u = height / 1080: st = PX_PER_UNIT_AT_1080 * TAGLINE_SCALE * u, sp = POINT_SCALE * u,
    m = MARGIN * u. Relations, within 1e-6 px:
      - top[0] top == m; top[j+1] top - top[j] bottom == LINE_GAP * st; every top box has
        left + right == width;
      - the point boxes in order (each point's line, then its then box when present) satisfy:
        then top - line bottom == LINE_GAP * sp, next point's line top - the previous box
        bottom == POINT_GAP * sp;
      - every line box has the same left L; every then box has left == L + INDENT * sp;
      - L + max(right over all point boxes) == width (the column centred);
      - first point top - (top[-1] bottom + m) == (height - m) - last point box bottom.
    Errors after the text checks, ValueError, in this order: a top line wider than
    BODY_MAX_SHARE * width -> "top[<j>] is <w> px wide, more than 85 % of the frame's <width>
    px"; the column (L to the max right) wider than that -> "points are <w> px wide, more than
    85 % of the frame's <width> px"; the column taller than the free height -> "points need <h>
    px, <f> px are free below the question" (<w>, <h>, <f> rounded to ints). Pure."""

def point_colour(point, tau_ms, pulse_ms, palette):
    r"""\brief The colour of a point at answer time tau_ms, or None while it is not shown.
    \pre point as in load_interview; pulse_ms >= 100; palette as make_message.cycle_rgb takes.
    \detail None for tau_ms < at_ms. For at_ms <= tau_ms < until_ms: n = max(1, round((until_ms
    - at_ms) / pulse_ms)) (Python round), share = frac(n * (tau_ms - at_ms) / (until_ms -
    at_ms)), result "#%02x%02x%02x" % make_message.cycle_rgb(share, palette). For tau_ms >=
    until_ms: make_logo.GLOW. Consequences: GLOW at tau_ms == at_ms; continuous at until_ms
    (the run ends on GLOW); a span equal to pulse_ms runs the colours once. Pure."""

def pop_state(at_ms, tau_ms):
    r"""\brief (scale, opacity) of a line that appears at at_ms, or None before it.
    \detail None for tau_ms < at_ms; else p = min(1, (tau_ms - at_ms) / POP_MS), scale =
    POP_FROM + (1 - POP_FROM) * (1 - (1 - p) ** 3), opacity = p; exactly (1.0, 1.0) for
    tau_ms >= at_ms + POP_MS. Pure."""

def strike_piece(text, strike, tau_ms):
    r"""\brief The strike's centre-line piece at tau_ms in the line's letter space
    (alphabet.layout(text, 0, 0)), or None while it has no length.
    \detail None for tau_ms <= strike.at_ms. Else q = min(1, (tau_ms - at_ms) / STRIKE_MS) and
    ("line", (x0, y), (x0 + (x1 - x0) * q, y)) with x0 = the x of the first non-space glyph in
    text[from:to] - STRIKE_OVERHANG, x1 = the x of the last such glyph + alphabet.glyph_width of
    it + STRIKE_OVERHANG (a glyph's x read from its layout transform), y = -ASCENDER / 2 when
    every non-space char of text[from:to] is "♥", else -W / 2. Pure."""

def answer_svg(interview, tau_ms, width, height, palette):
    r"""\brief The answer screen at answer time tau_ms as an SVG document string.
    \pre interview as load_interview returns; answer_layout's errors propagate.
    \detail viewBox "0 0 <width> <height>", width and height attributes equal to the size; the
    first drawn element a full-frame rect filled #000000; defs hold make_logo.glow_filter
    ("title"). Then the top lines (ids "top<j>") in QUESTION_COLOUR at the top scale with
    make_logo.SMALL_OUTLINE; then every shown point (point_colour not None), id "p<i>", in its
    colour at the point scale with SMALL_OUTLINE and, when strike_piece is not None,
    extra=[that piece]; its then line, id "p<i>t", in the same colour once tau_ms >= then.at_ms.
    A line whose pop_state is not (1.0, 1.0) is wrapped in <g opacity="<o>" transform=
    "translate(<cx> <cy>) scale(<k>) translate(<-cx> <-cy>)"> with (cx, cy) its box centre;
    otherwise it is not wrapped. Ids are unique. Two times at which every colour, pop state and
    strike piece are equal give equal documents. Pure."""

def ceil50(ms):
    r"""\brief The smallest multiple of 50 that is >= ms (ms an int >= 0). Pure."""

def question_length_ms(question_ms):
    r"""\brief ceil50(LEAD_MS + question_ms + QUESTION_HOLD_MS). Pure."""

def answer_length_ms(points, answer_ms):
    r"""\brief ceil50(LEAD_MS + max(answer_ms, max until_ms over points) + ANSWER_HOLD_MS). Pure."""

def interview_length_ms(timing, question_len_ms, answer_len_ms):
    r"""\brief logo_ms + question_len_ms + answer_len_ms + ad_ms - 3 * fade_ms. Pure."""

def build_edit(series, interview, question_len_ms, answer_len_ms, assets):
    r"""\brief The clip_edit list {"output": assemble.OUTPUT, "clips": [5 clips]}.
    \pre assets maps "logo_from", "logo", "question", "answer", "ad" to absolute path strings.
    \detail Clips: {"image": logo_from, "duration_ms": logo_hold_ms + logo_fade_ms}; {"image":
    logo, "duration_ms": logo_ms - logo_hold_ms, "xfade_ms": logo_fade_ms, "transition":
    "fade"}; {"file": question, "in_ms": 0, "out_ms": question_len_ms, "audio": true}; {"file":
    answer, "in_ms": 0, "out_ms": answer_len_ms, "audio": true}; {"image": ad, "duration_ms":
    ad_ms}. The last three carry "xfade_ms": fade_ms and "transition": "black", or with fade_ms 0
    "xfade_ms": 0 and no "transition". Its clip_edit length (edit.load_edit's rule) equals
    interview_length_ms. Pure."""

def main(argv):
    r"""\brief The command line; returns the exit code.
    \detail argv = NN [--sections DIR] [--work DIR] [--out FILE] [--dry-run]. Reads
    assemble.load_series(assemble.SERIES_PATH) (timing and ad only) and the interview file
    tools/capture/advent/NN/interview.json next to this script. Defaults: --sections
    <main>/generated/advent/NN, --work <checkout>/generated/advent/NN/interview, --out
    <main>/generated/advent/final/NN.mp4 (<main> the main checkout, <checkout> the one the
    command runs in; git runs only for defaults not given). Inputs: <sections>/question.wav and
    <sections>/answer.wav.
    Order: arguments; series; interview file; the two inputs (each missing one prints
    "interview: missing <path>", then exit 3; an unreadable one "interview: cannot read <path>
    as a WAV", exit 3); lengths; make_message.message_layout of the card and answer_layout at
    OUTPUT's size (a ValueError -> "interview: <message>", exit 2). --dry-run then prints
    build_edit's list (json.dumps, indent 2) and returns 0, writing nothing.
    Renders into --work, in order, stopping at the first failure with "interview: <tool>
    failed", exit 1: logo_from.png and logo.png (make_logo_anim, as assemble does), card.png
    (message_svg in QUESTION_COLOUR through rsvg-convert), question.mp4 (ffmpeg, Design's
    command), the answer frames (rsvg-convert in a pool of os.cpu_count() threads, equal
    documents rendered once and hard-linked, in a temporary directory removed afterwards) and
    answer.mp4 (ffmpeg), ad.png (make_ad with series ad), assembly.json, then tools/clip_edit/
    edit.py. Prints "interview: wrote <out> (<interview_length_ms> ms)" and returns 0.
    Exit 2 also for a bad command line ("usage: interview.py NN [--sections DIR] [--work DIR]
    [--out FILE] [--dry-run]"), a SeriesError or InterviewError ("interview: <message>"), or no
    interview file ("interview: no interview file <path>"). Every "interview: ..." line goes to
    stdout; a failed tool's own stderr goes to stderr. Every external tool runs through
    subprocess.run with an argv list and no shell (the test seam)."""
```

BUILD (`tools/capture/advent/BUILD.bazel`):

```python
# Builds an interview video (question card with the interviewer's voice, the recorded answer
# with popping bullet points) from an interview file, reusing assemble's series timing.
py_library(
    name = "interview",
    srcs = ["interview.py"],
    imports = ["."],
    visibility = ["//visibility:public"],
    deps = [
        ":assemble",
        "//tools/logo:make_message",
        "//tools/logo:make_title",
    ],
)
```

### Blast radius

- New files only, except `tools/capture/advent/BUILD.bazel` (a new target; `:assemble` 7 dependants and `:lesson` 4 dependants untouched).
- Size: 7 files (`interview.py`, `BUILD.bazel`, three `interview.json`, `INTERVIEW.md`; the tester's test files), one module, about 70–90 coder turns including the three renders (each answer segment 3138–3798 frames, a few minutes of rsvg-convert on 16 cores).

### Derived data

- New: `generated/advent/NN/question.wav`, `answer.wav`, `generated/advent/NN/interview/*`, finals `generated/advent/final/12.mp4`–`14.mp4`, stills (main checkout, git-ignored). Finals 02–11 unchanged.
- No kernel hash, snapshot or map data.

## Acceptance criteria

- The three `interview.json` files are byte-for-byte the JSON values of Design (whitespace aside) and load with `load_interview`.
- `python3 tools/capture/advent/interview.py NN --dry-run` for 12, 13, 14 (inputs in place) prints a 5-clip list whose clip_edit length is 71900, 71250 and 63350 ms (Design table; the question wavs are the Kokoro output of `INTERVIEW.md`'s commands, which the probe measured at 47246, 87100 and 106368 samples).
- `generated/advent/final/12.mp4`, `13.mp4`, `14.mp4` (main checkout) exist; ffprobe gives those lengths ± 50 ms at 1920 × 1080, 60 fps, with an audio stream.
- `generated/advent/NN/interview/answer.mp4` measures −16 ± 1 LUFS integrated and `question.mp4` −16 ± 2 LUFS (`ffmpeg -i F -af ebur128 -f null -`), true peak at most −1.0 dBTP.
- Stills exist under `generated/advent/final/stills/`: for each NN `NN_card.png` (final time 1700 + Q/2), `NN_end.png` (1400 + Q + A − 1000: every point shown, all green); `12_strike.png` (answer time τ 13500: "t:a ♥" with the heart struck, pulsing), `13_strike.png` (τ 18500: both struck lines and both `then` lines shown), `14_pulse.png` (τ 20000: the shrug in a non-green colour). Final time of answer time τ = 2000 + Q + τ; frame = round(t · 60 / 1000), extracted as `ASSEMBLY.md` "Stills" does.
- `INTERVIEW.md` documents the command, the file format, the answer screen's layout, colour, pop and strike rules, the length formula and table, the input commands (Kokoro and the copies), the stills rule.

## Test contract

Tests are the tester's; the coder writes none. New targets `:interview_test` (deps `:interview`, `:assemble`, `//tools/clip_edit:edit`, `//tools/logo:make_message`, `//tools/logo:make_title`; Linux) and `:interview_smoke_test` (tags `manual`, `smoke`; skips without ffmpeg, ffprobe or rsvg-convert).

- `load_interview`: the three committed files load; each documented error once (unknown key at each level, missing key, `pulse_ms` 99 refused and 100 accepted, `until_ms == at_ms` refused, equal `at_ms` of consecutive points refused, a strike selecting only a space refused, strike `at_ms == until_ms` refused and `until_ms − 1` accepted, `then.at_ms` below `at_ms` refused, a bad char in a then text names `points[i].then`, bool for an int refused, 0 and 7 points refused, 4 top lines refused, 5 card lines refused); document order of errors.
- `wav_ms`: a generated 1000-sample WAV at 48000 Hz → 20; at 24000 Hz 1001 samples → 41 (floor); a non-WAV file → the error.
- `answer_layout`: every docstring relation for the three committed files at 1920 × 1080 and at 1280 × 720; scales `st == 1.08 · u`, `sp == 1.2 · u`; one case per error (a top line too wide, a column too wide, a column too tall: 6 two-line points under 3 top lines), error order.
- `point_colour`: None one ms before `at_ms`; GLOW at `at_ms`, at `until_ms` and after; span equal to `pulse_ms` → the colour at share 0.25 of the span equals `cycle_rgb(0.25)` (the MERC key); span 2.6 · `pulse_ms` → n = 3 (colour at 1/12 of the span equals the MERC key); continuity at `until_ms`: with `until_ms − at_ms` = 3000 and `pulse_ms` 3000, the colour 1 ms before `until_ms` differs from GLOW by at most 1 per channel plus the largest key-to-key channel difference / 750.
- `pop_state`: None before; (0.6, 0) at `at_ms`; (1.0, 1.0) at and after `at_ms + POP_MS`; scale increasing in between.
- `strike_piece`: None at `strike.at_ms`; full length at `at_ms + STRIKE_MS` and after; half the time gives the length the formula gives; `"t:a ♥"` [4, 5) strikes at −ASCENDER/2 and spans the heart's box ± overhang; `"one prompt"` [0, 10) at −W/2 from −overhang to the last glyph's x + width + overhang; a range with a leading space starts at the first non-space glyph.
- `answer_svg`: first element the black rect; ids unique; a point before its `at_ms` absent (`p<i>` not in the document); its `then` line absent before `then.at_ms`; a popping line wrapped, a settled line not; two times after every event of the file give equal documents; the strike adds exactly one white and one black mask stroke.
- `ceil50`, `question_length_ms`, `answer_length_ms`, `interview_length_ms`: boundaries (0 → 0, 1 → 50, 50 → 50, 51 → 100); the answer length takes `max until_ms` when it exceeds the recording (video 12's case) and the recording otherwise.
- `build_edit`: 5 clips with the docstring's keys; `fade_ms` 0 → no `transition`; `edit.load_edit` length equals `interview_length_ms`.
- `main` (subprocess stubbed): exit 2 cases; exit 3 for each missing input and for a non-WAV; dry run writes nothing and prints the list; render order and argv of the logo, card, ffmpeg, ad and edit calls; a failing ffmpeg → exit 1, "interview: ffmpeg failed".
- Smoke: a temporary interview file (two points, one with strike and then, `pulse_ms` 500) with generated 1 s sine WAVs (`ffmpeg -f lavfi -i sine`), built for real at the default size into a temporary out; ffprobe duration equals `interview_length_ms` ± 50 ms, 1920 × 1080, an audio stream.
- Do not test: the cue times as literals, `MARGIN`, `POINT_SCALE`, `POP_MS` and the other tuning constants beyond the relations, the palette's values, rendered pixels, loudness.

## Playtest steps

The orchestrator adds them as the next free `P-REP` numbers (`P-REP-100`–`102` at the time of planning). Each: from the main checkout, with the inputs of `INTERVIEW.md` in place, `python3 tools/capture/advent/interview.py NN` (no display needed), then watch `generated/advent/final/NN.mp4` at 1080p with sound.

- Video 12, "what is the origin story of Unbound?" (71.9 s). Correct: the logo opens in the MERC effect colour; the white question card while a female American voice reads the question, then the answer at the same loudness; each point pops up within about half a second of the words it stands for ("movement-based shooters", "tribes 1 and 2", "tribes ascent", "frame rate … ping", "writing down some concepts"), pulses through green, MERC, CORE and DEEP while it is talked about and settles green; the heart after "t:a" is struck through as you say "though I did not like"; "hubris" pops after the last word and runs the colours once over 3 s; the ad card ends it. Wrong: a point a second or more early or late, a voice clearly louder than the other, clipped or distorted speech, a point that flickers instead of pulsing. Over-corrected: points appear only after the sentence about them has finished.
- Video 13, "what differentiates Unbound …" (71.25 s). Correct as for 12; "one prompt" is struck at "but a work of", "software engineering" pops under it, indented, at "software architecture"; "graphics engine with game" is struck at "a game that has" and "game with graphics engine" pops under it at "graphics engine attached"; "zero-ping feel" pops at "The core of the game"; "all the fps" at "Also, it should run rather smoothly". Wrong: a replacement line that overlaps its struck line or runs off the frame.
- Video 14, "why are you doing this project …" (63.35 s). Correct as for 12; ":D" at "That's a really good point", the shrug `¯\_(ツ)_/¯` at "but I, well" and readable as the shrug, "sharing is caring" at "other projects might like some of the ideas". Wrong: the shrug unreadable or its face glyph mistaken for another letter.

Supersedes no step.

## Sequencing

1. `interview.py`: constants, `InterviewError`, `load_interview`, `wav_ms`, `ceil50` and the three length functions, `answer_layout`, `point_colour`, `pop_state`, `strike_piece`, `answer_svg`, `build_edit`; then `main` (modelled on `lesson.py`'s argument and directory handling and `make_message._write_video`'s pool). `BUILD.bazel` `:interview`.
2. The three `interview.json` files.
3. Inputs, from the worktree with `MAIN=$(git rev-parse --path-format=absolute --git-common-dir)/..` (the Kokoro venv and models exist only in the main checkout):
   ```sh
   mkdir -p "$MAIN/generated/advent/12" "$MAIN/generated/advent/13" "$MAIN/generated/advent/14"
   cp "$MAIN/question1.wav" "$MAIN/generated/advent/12/answer.wav"
   cp "$MAIN/question2.wav" "$MAIN/generated/advent/13/answer.wav"
   cp "$MAIN/question3.wav" "$MAIN/generated/advent/14/answer.wav"
   K="$MAIN/generated/kokoro"
   "$K/venv/bin/python" tools/voice/speak.py --model "$K/models/kokoro-v1.0.onnx" --voices "$K/models/voices-v1.0.bin" --voice af_heart --lang en-us --text "What is the origin story of Unbound?" --out "$MAIN/generated/advent/12/question.wav"
   "$K/venv/bin/python" tools/voice/speak.py --model "$K/models/kokoro-v1.0.onnx" --voices "$K/models/voices-v1.0.bin" --voice af_heart --lang en-us --text "What differentiates Unbound from the next-best AI slop game?" --out "$MAIN/generated/advent/13/question.wav"
   "$K/venv/bin/python" tools/voice/speak.py --model "$K/models/kokoro-v1.0.onnx" --voices "$K/models/voices-v1.0.bin" --voice af_heart --lang en-us --text "Why are you doing this project, there is like zero chance that this becomes popular?" --out "$MAIN/generated/advent/14/question.wav"
   ```
   `speak.py` prints 1.969 s, 3.629 s and 4.432 s (probe). `INTERVIEW.md` holds the same commands with main-checkout-relative paths.
4. `python3 tools/capture/advent/interview.py NN --dry-run` for 12, 13, 14 (lengths as in Acceptance), then the three renders `python3 tools/capture/advent/interview.py NN`; then the stills.
5. `INTERVIEW.md`.

Steps 1–2 build on their own; 3–4 write only git-ignored files in the main checkout.

Docs for the orchestrator at merge: `docs/status/presentation.md` a line for interview videos next to "Lesson videos" (`interview.py`, `INTERVIEW.md`); `docs/MAP.md` the advent tools line names `interview.py`; `PLAN-RUNWAY-advent.md` rows 12–14 (interview, `logo_from` as in Design) → landed.

## Out of scope / follow-ups

- An animated move of the question card into the top line instead of the fade through black.
- Tuning the cue times by ear (the developer edits `interview.json`; no code change).
- The source recordings in the main checkout root can be deleted by the developer once the copies exist.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (series timing, make_title/make_logo constants, probe `interview-cues-1`, the planning session's width measurements) and every criterion was recomputed from them (length table, fit table).
- [x] Every "Current state" claim is cited from code read for this plan; the clip_edit audio and join behaviour from `edit.py`.
- [x] Cue times rest on a probe with sanity lines; the one failed sanity line's number is not used (48480 from the measured pause instead).
- [x] Playtest steps hold only what a human must hear and see, in absolute terms; IDs are the next free `P-REP`.
- [x] No "with tests" in coder steps; no merge or rebase asked.
- [x] No new dependency edge outside `tools/capture/advent → tools/logo` (exists via `:lesson`).
- [x] Blast radius filled in; one module, 7 files.
- [x] Simulation invariants: not touched (offline tooling).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
