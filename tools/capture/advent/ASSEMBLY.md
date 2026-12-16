# Advent video assembly

`assemble.py` turns a video's three sections into the finished advent video, about 30 s long.

```sh
python3 tools/capture/advent/assemble.py NN [--sections DIR] [--work DIR] [--out FILE] [--dry-run]
```

- `NN` is a video number from `series.json`.
- `--sections` (default `<main>/generated/advent/NN`) holds the three section files: `feature.mp4`, `gameplay.mp4` and `shenanigans.mp4`, unless the video's `sections` key in `series.json` names another file for a section.
- `--work` (default `<checkout>/generated/advent/NN/asm`) receives `logo_from.png`, `logo.png`, `title_1.png` to `title_3.png`, `ad.png` and `assembly.json`.
- `--out` (default `<main>/generated/advent/final/NN.mp4`) is the finished video.
- `--dry-run` measures the sections and prints the edit list as JSON; it writes nothing.
- Exit codes: 0 done; 1 an external tool failed; 2 bad command line, bad `series.json` or unknown `NN`; 3 a section file is missing (one `assemble: missing PATH` line each, nothing rendered).

`<main>` is the main checkout and `<checkout>` the one the command runs in; the sections and the finals always live in the main checkout.

## Order and length

Clips: logo in its start colour (`logo_from.png`, `logo_hold_ms + logo_fade_ms` long), logo in the unbound green (`logo.png`, `logo_ms - logo_hold_ms` long), title 1, feature, title 2, gameplay, title 3, shenanigans, ad.
The two logo clips are joined by a `logo_fade_ms` crossfade (plain `fade`), so the logo spans `logo_ms` on the timeline: the start colour alone for `logo_hold_ms`, the blend for `logo_fade_ms`, then green.
Every join after the logo is a `fade_ms` fade through black (7 joins).

```
length = logo_ms + 3 * title_ms + ad_ms + feature + gameplay + shenanigans - 7 * fade_ms
       = 8400 ms + sections          (with the committed timing)
```

## The series

`series.json` holds the timing (`logo_ms` 2000, `logo_hold_ms` 300, `logo_fade_ms` 1000, `title_ms` 1500, `ad_ms` 4000, `fade_ms` 300), the ad text and one entry per video.
The timing needs `logo_hold_ms + logo_fade_ms + fade_ms < logo_ms`.

`logo_from` is the glow colour the logo starts in; it fades to the unbound green.
It is a token `<faction>.<role>` read from `src/unbound/world/team_palette.hpp`: `core.effect`, `core.player`, `deep.effect`, `deep.player`, `merc.effect`, `merc.player`.
The videos take them in this order, then the cycle repeats.

| Video | `logo_from` | Title 1 | Title 2 | Title 3 |
|---|---|---|---|---|
| 02 | `core.effect` | grab a flag | midair a friend | ... and shenanigans |
| 03 | `core.player` | stop a capper | lance a friend | ... and shenanigans |
| 04 | `deep.effect` | spot an enemy | rail a friend | ... and shenanigans |
| 05 | `deep.player` | protect yourself | protect a friend | ... and shenanigans |
| 11 | `deep.player` | message video, see below | | |

Titles and the ad use the alphabet of `tools/logo/alphabet.py` (lowercase a to z, 0 to 9, the logo's capital `U`, `D`, `.`, `:`, `,`, `?`, `-`, `_`, `¯`, `\`, `/`, `(`, `)`, `♥`, `⚡`, `ツ` and space).

Glyph check: from the worktree, with `MAIN` the main checkout, render every symbol at both sizes and look at the PNGs.

```sh
python3 tools/logo/make_message.py "$MAIN/generated/advent/glyph_check/glyphs_1080.png" --line 'what is the origin story of Unbound?' --line 'tribes ♥ t:a ♥ fps ⚡ :D' --line '¯\_(ツ)_/¯ zero-ping feel' --line 'why are you doing this, there is'
python3 tools/logo/make_message.py "$MAIN/generated/advent/glyph_check/glyphs_720.png" --size 1280x720 --line 'what is the origin story of Unbound?' --line 'tribes ♥ t:a ♥ fps ⚡ :D' --line '¯\_(ツ)_/¯ zero-ping feel' --line 'why are you doing this, there is'
```
Videos 3 to 5 are assembled with the same command once their feature, gameplay and shenanigans section files exist (`<section>.mp4`, or the file the video's `"sections"` names).

### The ad card

The video ends on the ad card, shown for `ad_ms` (4000 ms).
`"ad"` holds its text: `heading` (a non-empty string), `lines` (one or more non-empty strings) and `signature` (a string, `""` for none).
`tools/logo/make_ad.py` draws it: the heading in the title cards' size, centred in the upper part of the frame; under it the lines in a smaller size, left-aligned and centred as a block; the signature in that smaller size under the last line, its right edge on the block's right edge.
The smaller size shrinks until the widest line fits 85 % of the frame width, so a long line makes all lines smaller.

Render the card alone to check it at both frame sizes:

```sh
python3 tools/logo/make_ad.py generated/advent/ad_check/ad_1080.png --heading Unbound --line "is a prototype based on my 2013 design docs." --line "playtests will happen regularly in december." --line "stay tuned." --signature "- tumi"
python3 tools/logo/make_ad.py generated/advent/ad_check/ad_720.png --size 1280x720 --heading Unbound --line "is a prototype based on my 2013 design docs." --line "playtests will happen regularly in december." --line "stay tuned." --signature "- tumi"
```

### Picking a section file

A video entry may hold `"sections"`, an object that names the file used for a section (keys `feature`, `gameplay`, `shenanigans`; values file names ending in `.mp4` in the sections directory).
A section not named uses `<section>.mp4`.
Video 3 has two gameplay renders; `"sections": {"gameplay": "gameplay_standing.mp4"}` picks the standing one (the default), `"gameplay_fast.mp4"` the fast one.
Change the string and run `python3 tools/capture/advent/assemble.py 03` again.

## Video 2

Re-render the two raindance sections (needs a display), then assemble:

```sh
tools/capture/advent/02/feature.sh
tools/capture/advent/02/gameplay.sh
python3 tools/capture/advent/assemble.py 02
```

## Stills

Check stills of `generated/advent/final/NN.mp4` go to `generated/advent/final/stills/NN_*.png`.
The logo counts as one clip of length `logo_ms`. Clip k starts at `start_k = start_(k-1) + length_(k-1) - fade_ms` (`start_1 = 0`); the fade into clip k is centred at `start_k + fade_ms / 2`.
The frame number at 60 fps is `round(t_ms * 60 / 1000)`. Extract with
`ffmpeg -i NN.mp4 -vf "select=eq(n\,FRAME)" -frames:v 1 stills/NN_NAME.png`.

| Point | Time | Shows |
|---|---|---|
| logo start | `logo_hold_ms / 2` = 150 ms | the logo in the start colour |
| logo fade | `logo_hold_ms + logo_fade_ms / 2` = 800 ms | the logo half way to green |
| logo green | `(logo_hold_ms + logo_fade_ms + logo_ms - fade_ms) / 2` = 1500 ms | the logo in green |
| title 1, 2, 3 | middle of the clip | the title with "in Unbound" under it |
| feature, gameplay, shenanigans | middle of the clip | the section |
| ad | middle of the clip | the ad card: "Unbound", three lines, "- tumi" |
| fade 1 to 7 | `start_k + fade_ms / 2` for k = 2 to 8 | dark |

### The message video

A video entry holding `"message"` instead of `"titles"` is a message video (video 11, the playtest invite): `{"logo_from": "deep.player", "message": {"lines": [...], "ms": 5000}}`.
`lines` is 1 to 4 non-empty strings, `ms` an integer above `fade_ms`; the entry allows no `titles` and no `sections`.
It has no section files and no sound.
The clips are `logo_from.png`, `logo.png` (crossfade), `message.mp4` and `ad.png`, the last two each joined by a fade through black:

```
length = logo_ms + ms + ad_ms - 2 * fade_ms
       = 2000 + 5000 + 4000 - 600 = 10400 ms   (with the committed timing)
```

`tools/logo/make_message.py` draws the message clip: all lines in one size (the title cards' size, shrunk only when the widest line would pass 85 % of the frame width), each centred, the stack centred vertically.
The glow runs once over the clip through the same colours as the logo's pulse: green, the MERC, CORE and DEEP effect colours, green, with a key every quarter of the clip.
`python3 tools/capture/advent/assemble.py 11` renders it; no section files are needed.

Render the card alone as a still to check it at both frame sizes:

```sh
python3 tools/logo/make_message.py generated/advent/message_check/msg_1080.png --line "come play with us" --line "2026-12-15 21:00 cet" --line "Unbound discord"
python3 tools/logo/make_message.py generated/advent/message_check/msg_720.png --size 1280x720 --line "come play with us" --line "2026-12-15 21:00 cet" --line "Unbound discord"
```

### The reel video

A video entry holding `"reel"` instead of `"titles"` is a reel video (videos 15 to 17, playtest highlights): `{"logo_from": "core.player", "reel": [<item>, ...]}`.
The entry allows no `titles`, no `sections` and no `message`; `reel` is a non-empty list.
An item is one of:

- a footage file: a string ending in `.mp4` without a path, read from `--sections` and played with its sound;
- a title card: `{"title": "text"}`, drawn by `make_title.py` and shown for `title_ms`;
- a message card: `{"message": {"lines": [...], "ms": 2500}}`, drawn by `make_message.py` as in the message video, silent.

The same file may appear twice.
The clips are `logo_from.png`, `logo.png` (crossfade), the items in list order and `ad.png`, each after the logo joined by a fade through black, so n items have n + 1 fades:

```
length = logo_ms + sum(item_ms) + ad_ms - (n + 1) * fade_ms
       = 2000 + 40000 + 4000 - 2 * 300 = 45400 ms   (one file of 40000 ms, committed timing)
```

`--work` receives `logo_from.png`, `logo.png`, `reel_<i>.png` for the title at list position i, `reel_<i>.mp4` for a message, `ad.png` and `assembly.json`.
Missing footage files print `assemble: missing <path>` in list order and exit 3 before anything is rendered.

```sh
python3 tools/capture/advent/assemble.py 15
python3 tools/capture/advent/assemble.py 15 --dry-run --sections DIR
```
