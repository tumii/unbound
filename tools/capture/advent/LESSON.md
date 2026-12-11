# Advent learning videos

`lesson.py` turns a lesson file and its captures into a learning video: logo, a three-line title card, scenes in a split view or a 3 × 3 grid with an info column on the right, a summary card and the ad card.

```sh
python3 tools/capture/advent/lesson.py NN [--sections DIR] [--work DIR] [--out FILE] [--dry-run]
```

- `NN` is two decimal digits; the lesson file is `tools/capture/advent/NN/lesson.json`. `NN` need not be in `series.json`, which gives only the timing and the ad text.
- `--sections` (default `<main>/generated/advent/NN`) holds the captures the lesson names.
- `--work` (default `<checkout>/generated/advent/NN/lesson`) receives `logo_from.png`, `logo.png`, `title.png`, `u_tile.png` (only with a `"U"` grid tile), `panel_<k>.png`, `summary.png`, `outro_title.png` (only with an outro), `ad.png`, `segment_<k>.mp4`, `outro_<j>.mp4` (one per outro clip) and `assembly.json`.
- `--out` (default `<main>/generated/advent/final/NN.mp4`) is the finished video.
- `--dry-run` measures the captures and prints the edit list as JSON; it writes nothing.
- Exit codes:
  - 0 done;
  - 1 an external tool failed (`lesson: <tool> failed`: ffprobe, ffmpeg, rsvg-convert, make_logo_anim, make_title, make_ad, edit.py);
  - 2 bad command line, bad `series.json`, no lesson file, a bad lesson file (`lesson: <message>`), or git failing while a default directory is needed (git runs only for the options not given);
  - 3 nothing rendered because a capture is missing (`lesson: missing PATH` each), a capture (an outro clip's too) is shorter than its use, or a segment, `summary_ms` or an outro clip is not longer than `fade_ms` (`lesson: outro.clips[j] is M ms, not longer than fade_ms`).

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
    {"grid": ["U", {"file": "a.mp4", "in_ms": 500}, "... 9 tiles, row-major"],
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
- `kicker`, `title`: the title card's small top line and big title, in the logo alphabet (lowercase a to z, 0 to 9, `.`, `-`, space, capital `U`), checked when the lesson loads; the tagline is `in Unbound`, its right end under the end of the wider of title and kicker.
- `points`: 1 to 6 keywords; a segment's `point` (1-based) picks its keyword and its counter `point / N`.
- `segments`: each has exactly one of
  - `split`: a capture file, played over `[in_ms, out_ms)`;
  - `grid`: exactly 9 tiles, each `"U"` (the logo's U, still) or `{"file", "in_ms"}` (plays `[in_ms, in_ms + duration_ms)`).

  plus `body` and an optional `note` for the info panel, and an optional `hold_ms`.
- `body` and `note` are each a text, wrapped to the panel, or a list of 1 to 6 texts, each drawn as one line in order and never wrapped; a listed line wider than 328 px is refused.
- `hold_ms` (integer, at least 0, default 0): after the played span the segment shows its last played frame for `hold_ms` more, with the panel and silence; a grid holds each tile's own last frame. The capture only needs to cover the played span.
- `marks` (split only, optional): a list of speed marks `{"from_ms", "to_ms", "kind", "label"}`, times in the capture's clock with `in_ms <= from_ms < to_ms <= out_ms`, each starting at or after the previous one's `to_ms`; `kind` is `fast` (two right-pointing triangles, fast-forward) or `slow` (a triangle and a bar, step); `label` is a text of at most 6 characters, e.g. `x2`, `x0.5`. While the played capture time is in `[from_ms, to_ms)` the mark shows in the video area's top-right corner; the hold never shows one.
- A file is a name without `/` or `\` ending in `.mp4`.
- Every text (`kicker`, `title`, points, bodies, notes, summary keys and bodies) is printable ASCII (space to `~`) and not only spaces.
- `summary`: 1 to 6 rows, a `key` of at most 19 characters and 520 px, a `body` of at most 52 characters and 1000 px (widths as below).
- `outro` (optional): a full-screen finale after the summary. `title` is a text in the logo alphabet, shown as a title card with the default tagline `in Unbound` and no kicker; `clips` is a list of 1 to 4 `{"file", "in_ms", "out_ms"}` (`in_ms` at least 0, `out_ms` above `in_ms`, in the capture's clock), each fitted to 1920 × 1080 on black with no info column, speed mark or hold, with the capture's audio or silence when it has none. Every clip must be longer than `fade_ms`.
- No other key is allowed; `load_lesson` names the first violation (`lesson`, `segments[i]`, `segments[i].grid[j]`, `summary[i]`, `outro` or `outro.clips[j]`).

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

Split: the capture scaled to fit 1536 × 1080 keeping its aspect, centred on black. Grid: tile i in cell (i mod 3, i div 3) at (512 · column, 360 · row), its content fitted to 508 × 356 and centred, so a 2 px black border separates the tiles. A `"U"` tile is `make_title.py U --tagline "" --size 4096x2880`, cropped around the glyph so the U fills about 80 % of the tile's height. A split takes its capture's audio, a grid that of its first file tile; silence without an audio stream or without a file tile.

## Order and length

Clips: `logo_from.png` (`logo_hold_ms + logo_fade_ms`), `logo.png` (`logo_ms - logo_hold_ms`, crossfaded in over `logo_fade_ms`), `title.png` (`title_ms`), each segment, `summary.png` (`summary_ms`), with an outro `outro_title.png` (`title_ms`) and each outro clip (`out_ms - in_ms`), `ad.png` (`ad_ms`).
The title, the first segment, every segment whose `point` differs from the previous one, the summary, the outro title card, the first outro clip and the ad join by a `fade_ms` fade through black; a segment with the previous segment's `point` and every outro clip after the first join by a cut. With `fade_ms` 0 every join is a cut.

```
length = logo_ms + title_ms + sum(segments) + summary_ms + ad_ms - (runs + 3) * fade_ms
```

`runs` is the number of maximal runs of equal `point` among consecutive segments; a split lasts `out_ms - in_ms`, a grid `duration_ms`, each plus its `hold_ms`.
With an outro the length grows by `title_ms + sum(out_ms - in_ms over its clips) - 2 * fade_ms`.
