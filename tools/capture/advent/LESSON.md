# Advent learning videos

`lesson.py` turns a lesson file and its captures into a learning video: logo, a three-line title card, scenes in a split view or a grid of 2 × 1, 2 × 2, 3 × 3 or 4 × 4 tiles with an info column on the right, design-note cards, a summary card, an optional coda of design-note cards and the ad card.

```sh
python3 tools/capture/advent/lesson.py NN [--sections DIR] [--work DIR] [--out FILE] [--dry-run]
```

- `NN` is two decimal digits; the lesson file is `tools/capture/advent/NN/lesson.json`. `NN` need not be in `series.json`, which gives only the timing and the ad text.
- `--sections` (default `<main>/generated/advent/NN`) holds the captures the lesson names.
- `--work` (default `<checkout>/generated/advent/NN/lesson`) receives `logo_from.png`, `logo.png`, `title.png`, `u_tile.png` (only with a `"U"` grid tile), `panel_<k>.png` (split, grid and table segments), `mark_<k>_<j>.png` and `callout_<k>_<j>.png` (per split mark and callout), `table_<k>.png` (table segments), `design_<k>.png` (design segments), `coda_design_<j>.png` (one per coda entry), `summary.png`, `outro_title.png` (only with an outro), `ad.png`, `segment_<k>.mp4`, `outro_<j>.mp4` (one per outro clip), `coda_<j>.mp4` (one per coda entry) and `assembly.json`.
- `--out` (default `<main>/generated/advent/final/NN.mp4`) is the finished video.
- `--dry-run` measures the captures and prints the edit list as JSON (the coda clips after the summary, before the ad); it writes nothing.
- Exit codes:
  - 0 done;
  - 1 an external tool failed (`lesson: <tool> failed`: ffprobe, ffmpeg, rsvg-convert, make_logo_anim, make_title, make_ad, edit.py);
  - 2 bad command line, bad `series.json`, no lesson file, a bad lesson file (`lesson: <message>`), or git failing while a default directory is needed (git runs only for the options not given);
  - 3 nothing rendered because a capture is missing (`lesson: missing PATH` each), a capture (an outro clip's or a coda entry's too; a design side needs `in_ms + duration_ms`) is shorter than its use, or a segment, `summary_ms`, an outro clip or a coda entry is not longer than `fade_ms` (`lesson: outro.clips[j] is M ms, not longer than fade_ms`, `lesson: coda[j] is M ms, not longer than fade_ms`, j 0-based).

## The lesson file

```json
{
  "logo_from": "core.effect",
  "kicker": "today we learn about",
  "title": "jetting",
  "points": ["ground effect", "fuel"],
  "segments": [
    {"split": "hover.mp4", "in_ms": 0, "out_ms": 4000, "point": 1,
     "body": "higher for the same thrust near the floor", "note": "optional"},
    {"grid": ["U", {"file": "a.mp4", "in_ms": 500}, "... 2, 4, 9 or 16 tiles, row-major"],
     "duration_ms": 3000, "point": 1, "body": "everyone does it"}
  ],
  "summary_ms": 4000,
  "summary": [{"key": "ground effect", "body": "more lift near the floor"}],
  "outro": {"title": "... and shenanigans",
            "clips": [{"file": "finale_pov.mp4", "in_ms": 100, "out_ms": 3100},
                      {"file": "finale_stay.mp4", "in_ms": 100, "out_ms": 3100}]}
}
```

- `logo_from`: the logo's start colour, a token of `assemble.LOGO_FROM`.
- `kicker`, `title`: the title card's small top line and big title, in the logo alphabet (lowercase a to z, 0 to 9, capitals `U` and `D`, `.`, `:`, `,`, `?`, `-`, `_`, `¯`, `\`, `/`, `(`, `)`, `♥`, `⚡`, `ツ`, space; lesson texts stay printable ASCII, so the symbols `¯ ♥ ⚡ ツ` are for the interview cards only), checked when the lesson loads; the tagline is `in Unbound`, its right end under the end of the wider of title and kicker.
- `points`: 1 to 6 keywords; a segment's `point` (1-based) picks its keyword and its counter `point / N`.
- `segments`: each has exactly one of
  - `split`: a capture file, played over `[in_ms, out_ms)`;
  - `grid`: 2, 4, 9 or 16 tiles, each `"U"` (the logo's U, still) or `{"file", "in_ms", "still"?}` (plays `[in_ms, in_ms + duration_ms)`);
  - `still` (a tile's optional boolean, default false): the tile shows the one frame at its `in_ms` for the whole segment, played span and hold, and needs only that frame of its capture. To continue a tile that played in the previous segment, set its still's `in_ms` to the previous `in_ms + duration_ms - 17` (17 ms is one frame at 60 fps); the composer does not check it. A design segment's `left` and `right` take no `still`;
  - `design`: a design-note card (see "Design segments"), which takes no `point`, `body`, `note`, `marks`, `pointers`, `boxes` or `spotlights`;
  - `table`: a table in the video area (see "Table segments");
  - `card`: a full-frame black card with one line in the unbound lettering, silent, e.g. `{"card": "a few moments later...", "duration_ms": 1500}`. The text is in the logo alphabet and at most 1600 px wide at the tagline scale, drawn white with the small outline, centred on x 960 at baseline 560 (`card_<k>.png`). Keys: `card`, `duration_ms` (a positive integer) and `hold_ms`; any other key is refused. A card has no point counter and is never narrated; it lasts `duration_ms + hold_ms`.

  A split, grid or table has `point`, `body` and an optional `note` for the info panel; every kind has an optional `hold_ms`.
- `body` and `note` are each a text, wrapped to the panel, or a list of 1 to 6 entries, each a text drawn as one line in order and never wrapped, or exactly `""`, a blank line that takes a line's place and draws nothing; the first and the last entry must be texts, and a listed text wider than 328 px is refused.
- `hold_ms` (integer, at least 0, default 0): after the played span the segment shows its last played frame for `hold_ms` more, with the panel and silence; a grid holds each tile's own last frame. The capture only needs to cover the played span.
- `marks` (split only, optional): a list of speed marks `{"from_ms", "to_ms", "kind", "label"}`, times in the capture's clock with `in_ms <= from_ms < to_ms <= out_ms`, each starting at or after the previous one's `to_ms`; `kind` is `fast` (two right-pointing triangles, fast-forward) or `slow` (a triangle and a bar, step); `label` is a text of at most 6 characters, e.g. `x2`, `x0.5`. While the played capture time is in `[from_ms, to_ms)` the mark shows in the video area's top-right corner; the hold never shows one.
- `pointers` (split only, optional): 1 to 2 arrows in the info column, see "Pointers".
- `boxes` (split only, optional): 1 to 8 outlines in the video area, see "Boxes".
- `spotlights` (split only, optional): 1 to 4 gray-out windows with one lit rectangle each, see "Spotlights".
- `callouts` (split only, optional): 1 to 8 timed large texts above the crosshair, see "Callouts".
- `blackout` (split only, optional): black from the segment's start, then a fade up, see "Blackout".
- A file is a name without `/` or `\` ending in `.mp4`.
- Every text (`kicker`, `title`, points, bodies, notes, summary keys and bodies) is printable ASCII (space to `~`) and not only spaces.
- `summary`: 1 to 6 rows, a `key` of at most 19 characters and 520 px, a `body` of at most 52 characters and 1000 px (widths as below).
- `outro` (optional): a full-screen finale after the summary. `title` is a text in the logo alphabet, shown as a title card with the default tagline `in Unbound` and no kicker; `clips` is a list of 1 to 4 `{"file", "in_ms", "out_ms"}` (`in_ms` at least 0, `out_ms` above `in_ms`, in the capture's clock), each fitted to 1920 × 1080 on black with no info column, speed mark or hold, with the capture's audio or silence when it has none. Every clip must be longer than `fade_ms`.
- `coda` (optional): a list of 1 to 2 design segments, played after the summary and before the ad, each faded in. A lesson has an `outro` or a `coda`, not both (`lesson: outro and coda exclude each other`).
- `narration`, `title_say`, `say`: see "Narration".
- No other key is allowed; `load_lesson` names the first violation (`lesson`, `segments[i]`, `segments[i].grid[j]`, `segments[i].pointers[j]`, `segments[i].boxes[j]`, `segments[i].callouts[j]`, `segments[i].blackout`, `segments[i].table`, `segments[i].design`, `segments[i].design.lines[j]`, `segments[i].left`, `segments[i].right`, `summary[i]`, `outro`, `outro.clips[j]` or `coda[j]` and the same suffixes below it).

### Pointers

`"pointers": [{"y": 700, "text": "flag replaces equipped"}, {"y": 820, "text": ["slugs regenerate", "like grenades"]}]`

- `y` is the frame row (0–1079) the arrow points at. A 1536 × 1080 capture fills the video area 1:1, so `y` is the row's centre measured on a capture still.
- Drawn on the panel in `#8fd6a0`: a filled triangle with its tip at panel (0, y) (frame x 1536) and its base at x 14, from y − 8 to y + 8, and a 2 px line from x 0 to x 36 at y.
- The text is `#ffffff`, 26 px regular, at x 44; first baseline y + 9, further lines at a 32 px pitch. A string is one line, a list 1 to 2 lines; a line is never wrapped and at most `POINTER_TEXT_W` = 384 − 44 − 12 = 328 px wide.
- Checks: `y` is an integer; y ≥ the panel text's last baseline + 41 (the pointer text's top, y − 17, stays 24 px under the panel text); the pointer's last baseline is at most 1040; pointers are in increasing `y`, each at least the previous pointer's last baseline + 41.

### Boxes

`"boxes": [{"x": 100, "y": 600, "w": 300, "h": 200, "from_ms": 400, "to_ms": 1200}]`

- Integers in frame pixels, inside the video area: x ≥ 0, y ≥ 0, w ≥ 8, h ≥ 8, x + w ≤ 1536, y + h ≤ 1080.
- Times as for marks: `in_ms <= from_ms < to_ms <= out_ms` in the capture's clock. Boxes may overlap in time and space.
- Each is a 4 px `#8fd6a0` outline (`drawbox ... t=4`), drawn after the area is padded and before the marks and the panel, shown while the played capture time is in `[from_ms, to_ms)` with hard cuts. An overlay whose `to_ms` equals the split's `out_ms` stays on from `from_ms` through the whole hold, including the hold the narration grows.

### Spotlights

`"spotlights": [{"x": 1302, "y": 1018, "w": 66, "h": 60, "from_ms": 100, "to_ms": 700}]`

- One to 4 entries, in increasing time with no overlap: each `from_ms` is at least the previous entry's `to_ms` (touching is allowed).
- Integers in frame pixels, inside the video area: x ≥ 0, y ≥ 0, w ≥ 8, h ≥ 8, x + w ≤ 1536, y + h ≤ 1080. Times as for boxes: `in_ms <= from_ms < to_ms <= out_ms` in the capture's clock.
- While the played capture time is in `[from_ms, to_ms)`, every pixel of the 1920 × 1080 frame outside the rectangle is gray at 0.4 of its Rec.601 luma (0.299 R + 0.587 G + 0.114 B); the rectangle keeps the source pixels. The edge is hard. The panel is overlaid afterwards and never dims. An overlay whose `to_ms` equals the split's `out_ms` stays on from `from_ms` through the whole hold, including the hold the narration grows.
- Drawing order: area (with its blackout fade) padded to 1920 × 1080, spotlights, boxes, marks, callouts, panel. A box drawn around the lit rectangle therefore stays in colour.

### Callouts

`"callouts": [{"text": "+900", "from_ms": 2400, "to_ms": 3400}]`

- One to 8 entries, in increasing time with no overlap: each `from_ms` is at least the previous entry's `to_ms` (touching is allowed). Times as for boxes: `in_ms <= from_ms < to_ms <= out_ms` in the capture's clock.
- `text` is a text at most 1400 px wide at 72 px bold.
- Drawn as `callout_<k>_<j>.png` (1536 × 200, transparent): the text 72 px bold sans-serif, white, over a 6 px black stroke (`paint-order: stroke`), centred at x 768 with its baseline at y 160. The PNG is overlaid at frame (0, 300), so the baseline sits at frame y 460, 80 px above the crosshair centre (768, 540) of a 1536 × 1080 capture.
- Shown while the played capture time is in `[from_ms, to_ms)` with hard cuts. An overlay whose `to_ms` equals the split's `out_ms` stays on from `from_ms` through the whole hold, including the hold the narration grows.

### Blackout

`"blackout": {"to_ms": 3000, "fade_ms": 500}`

- Integers with `in_ms < to_ms`, `fade_ms >= 0` and `to_ms + fade_ms <= out_ms`, in the capture's clock.
- The video area is black from the segment's start to `to_ms`, then fades up linearly over `fade_ms` (`fade=t=in` on the area before the pad). With `fade_ms` 0 the cut is hard: black up to and including the frame at `to_ms`, the full image from the next frame. The audio plays unchanged; boxes, marks and callouts inside the black still draw; the panel never dims.

### Table segments

```json
{"table": {"header": ["flag", "who", "points"],
           "rows": [["capture", "carrier", "900"], ["return", "returner", "300"]]},
 "duration_ms": 6000, "point": 2, "body": "shared points"}
```

- `table` has `rows` (1 to 9 rows) and an optional `header`; every row and the header have the same number of cells, 2 or 3, each a text. `duration_ms` (a positive integer), `point` and `body` are required; `note`, `hold_ms` and `say` optional. A table takes no `marks`, `pointers`, `boxes`, `spotlights`, `callouts` or `blackout`.
- Drawn as `table_<k>.png`, 1536 × 1080 on black, in the video area: the header at baseline 190, 26 px regular `#808890`; row r (0-based) at baseline 260 + 80 r (the ninth at 900), 38 px; a 1344 × 2 rule `#303840` at x 96, 52 px above every row's baseline. Column 0 is left-aligned at x 96, white regular; with 3 columns the middle one is left-aligned at x 760, `#b0b8c0` regular; the last column is right-aligned at x 1440, `#8fd6a0` bold. Header cells take their column's position.
- Width limits (38 px; header cells at 26 px regular): column 0 at most 1000 px with 2 columns, 620 with 3; the middle 440; the last 300 (bold).
- The segment shows the table for `duration_ms` plus `hold_ms` with the panel and silence, and counts for runs, fades and points like a split.

### Design segments

```json
{"design": {"heading": "design note",
            "lines": ["arm holds all advanced mobility + flagplay options",
                      {"text": "no grapple cap", "level": 1, "accent": "... except shenanigans"}]},
 "left":  {"file": "a.mp4", "in_ms": 100},
 "right": {"file": "b.mp4", "in_ms": 100},
 "duration_ms": 5000, "hold_ms": 0}
```

- `design`, `left`, `right` and `duration_ms` (a positive integer) are required, `hold_ms` optional.
- `design` has a `heading` (a text) and `lines`: 1 to 6 entries, each a text (level 0) or `{"text", "level"?: 0 | 1 (default 0), "accent"?: text}`.
- `left` and `right` are `{"file", "in_ms"}` like grid tiles; each plays `[in_ms, in_ms + duration_ms)`. The audio is `left`'s, or silence when it has none.
- Checks: the last line's baseline is at most 500; every line's right end (its accent's when it has one) is at most x 1760; the heading is at most 1600 px wide.

### Narration

`"narration"` (optional boolean, default true) makes the interviewer's Kokoro voice (`af_heart`, `en-us`, as in INTERVIEW.md) read the title card, every split, grid, table and design segment, every coda entry and the summary. With `"narration": false` nothing below happens and the video is built silent.

- `title_say` (top level) and `say` (on a split, grid, table or design segment, a coda entry or a summary row): a text, or exactly `""`, replacing that card's automatic spoken text; `""` makes the card (or the row) silent. Either key with `"narration": false` is refused with `lesson: say needs narration`.
- Spoken text, each part made a sentence (trailing spaces dropped, `.` appended unless it ends in `.`, `!`, `?` or `:`) and joined by one space:
  - title: `title_say` verbatim, else `kicker + " " + title`; neither is made a sentence (no trailing `.`);
  - split, grid or table: `say`, else the body's new lines only; the point's keyword and the note are never read. The previous segment is the last one before it that is not a card. With a previous segment of the same point that is not a design segment: a list body reads only the entries after that segment's body when that body is a list and a prefix of this one, and a text body equal to that segment's is not read again. Blank `""` lines are skipped; an empty result is a silent segment;
  - design segment and coda entry: `say`, else each level-0 (bold) line's text and its accent, in line order; the heading and level-1 lines are not read, and a design without a level-0 line is silent;
  - summary: per row its `say`, else `key: body`.
- Timing: the voice starts 400 ms into its card (the 300 ms fade plus 100 ms) and the card lasts at least 400 + voice + 400 ms. The title and the summary grow their `title_ms` / `summary_ms`; a segment, design segment or coda entry grows its `hold_ms`, never its played span. The outro, the ad and the outro title are never narrated.
- Mixing: a narrated title or summary is rendered to `title.mp4` / `summary.mp4` (the card PNG with the voice). Under a segment's voice its own sound (capture or silence) is ducked to 0.3 (about -10.5 dB) for the voice's span; the voice is mixed over it at full level.
- Synthesis: `<kokoro>/venv/bin/python tools/voice/speak.py` with `<kokoro>/models/kokoro-v1.0.onnx` and `voices-v1.0.bin`; `--kokoro DIR` defaults to `<checkout>/generated/kokoro`, and a render without `<DIR>/venv/bin/python` exits 3 (`lesson: missing <path>`). Voices are cached as `<work>/narration/<hash>.wav` (first 16 hex digits of sha1 of the voice name, a newline and the text) and reused. A `--dry-run` measures cached voices only, counts a missing one as 0 ms and prints the stretched edit list.
- `--lesson FILE` loads that lesson file in place of `NN/lesson.json`; sections, work, out and timing still follow NN.

## Layout

The frame is 1920 × 1080 at 60 fps. The video area is x 0–1535, the info column x 1536–1919.

Text width is the sum of the characters' advance widths times the font size, without kerning (`text_width`). The advances are a table in `lesson.py` (`ADVANCE_REGULAR`, `ADVANCE_BOLD`), read from the `hmtx` table of `NotoSans-Regular.ttf` and `NotoSans-Bold.ttf`, the faces `rsvg-convert` uses for `sans-serif`.
Panel text is wrapped greedily by words so that no line is wider than 328 px; a word wider than that is refused.

Info panel (384 × 1080, black, text at x 28, 328 px wide):

| Line | Size | Colour | Placement |
|---|---|---|---|
| counter `point / N` | 24 px | `#808890` | baseline 120 |
| keyword | 40 px bold | `#8fd6a0` | first baseline 190, pitch 50 |
| body | 30 px | `#ffffff` | 64 below the last keyword baseline, pitch 42 |
| note | 26 px | `#b0b8c0` | 72 below the last body baseline, pitch 36 |

The last baseline must be at most 1040, else the lesson is refused. A listed body or note takes the places wrapped lines take.

Speed mark (`mark_<k>_<j>.png`, 320 × 80, transparent): the symbol (each triangle 40 × 48; the slow bar 12 × 48, 8 px after its triangle) then the label in 40 px bold sans, 12 px apart, white at opacity 0.85, centred on y 40, the label ending at x 300. It is overlaid at (1536 − 328, 24), right of the HUD speed gauges and above the scene.

Summary card (1920 × 1080, black): heading `<title> in Unbound` in the logo lettering (`make_title.line_svg`, small outline, white glow) at the title card's tagline size (`PX_PER_UNIT_AT_1080 * TAGLINE_SCALE` px per letter unit), its visible span centred on x 960, baseline 150. Row k (0-based) of n sits at baseline `300 + k * pitch`, pitch 180 for n ≤ 4, else `floor(660 / (n - 1))`; a 1600 × 2 rule `#303840` at x 160, `round(pitch * 7 / 18)` above the baseline; the key at x 200 (48 px bold, green, one line, at most 520 px so it ends 40 px before the body), the body at x 760 (38 px white, one line, at most 1000 px, inside x 1760).

Design card (1920 × 1080, black). The top half is `design_<k>.png` (1920 × 540):

| Element | Size | Colour | Placement |
|---|---|---|---|
| heading | 32 px | `#808890` | x 160, baseline 90 |
| level-0 line | 48 px bold | `#ffffff` | x 160 |
| level-1 line | 38 px | dash `-` `#b0b8c0`, text `#ffffff` | dash at x 200, text at x 240 |
| accent | its line's size and weight | `#8fd6a0` | the text's x + `text_width(text)` + `text_width(" ")` |

Line 0's baseline is 170; each later line's baseline is the previous one plus 64 before a level-0 line, plus 54 before a level-1 line. The heading uses the panel's plain font, not the logo lettering. The bottom half holds `left` in the cell (0, 540) and `right` in (960, 540), each fitted to 956 × 536 and centred in its 960 × 540 cell, so a 2 px black border surrounds each clip. The hold shows each clip's own last frame.

Split: the capture scaled to fit 1536 × 1080 keeping its aspect, centred on black. Grid: 2 × 1, 2 × 2, 3 × 3 or 4 × 4 columns and rows for 2, 4, 9 or 16 tiles; a cell is 1536 / columns by 1080 / rows (768 × 1080, 768 × 540, 512 × 360, 384 × 270), tile i sits in cell (i mod columns, i div columns) at (cell width · column, cell height · row), its content fitted to the cell minus 4 px in each direction (764 × 1076, 764 × 536, 508 × 356, 380 × 266; a 1536 × 1080 capture in the 2-tile grid becomes 764 × 536 (rounded down to even), centred vertically with black above and below) and centred, so a 2 px black border separates the tiles. A `"U"` tile is `make_title.py U --tagline "" --size 4096x2880`, cropped around the glyph so the U fills about 80 % of the tile's height. A split takes its capture's audio, a grid that of its first file tile, row-major, that is not a `still`; silence without an audio stream or without such a tile.

## Order and length

Clips: `logo_from.png` (`logo_hold_ms + logo_fade_ms`), `logo.png` (`logo_ms - logo_hold_ms`, crossfaded in over `logo_fade_ms`), `title.png` (`title_ms`), each segment, `summary.png` (`summary_ms`), with an outro `outro_title.png` (`title_ms`) and each outro clip (`out_ms - in_ms`), with a coda each `coda_<j>.mp4` (`duration_ms + hold_ms`), `ad.png` (`ad_ms`).
The title, the first segment, every design segment, every card segment, every segment after a design or card segment, every segment whose `point` differs from the previous one, the summary, the outro title card, the first outro clip, every coda entry and the ad join by a `fade_ms` fade through black; any other segment and every outro clip after the first join by a cut. With `fade_ms` 0 every join is a cut.

```
length = logo_ms + title_ms + sum(segments) + summary_ms + ad_ms - (runs + 3) * fade_ms
```

`runs` is the number of segments that start a run: the first, every design or card segment, every segment after a design or card segment, and every segment whose `point` differs from the previous one (without design segments, the maximal runs of equal `point`). A split lasts `out_ms - in_ms`, a grid, table, design or card segment `duration_ms`, each plus its `hold_ms`.
With an outro the length grows by `title_ms + sum(out_ms - in_ms over its clips) - 2 * fade_ms`.
With a coda it grows by `sum(coda segments) - len(coda) * fade_ms`, each coda entry lasting `duration_ms + hold_ms`.
