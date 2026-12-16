# PLAN-advent-reel-asm: reel videos in assemble.py (logo, footage and cards, ad) and the "!" glyph

Status: ready
Pair: low (two Python modules, their tests, a JSON file and a doc section; every message, key, piece and formula is written below)
Backlog source: none. The developer's brief in a planning session (2026-12-16):
- three advent videos 15–17 of playtest highlights, "add the initial scene and the ad at the end";
- for video 15: "The title card after the intro is just a text card: 'thanks for the playtest, guys!'", and a "... and shenanigans" segment.
Concept sources: none (tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Videos 15, 16 and 17 are highlight reels: the logo, an ordered list of items, then the ad card. An item is one of:
- a footage file;
- a title card (as the titles videos draw them);
- a message card (as video 11 draws it).

Today `assemble.py` knows only the three-section titles video and the message video, so this plan adds the reel kind. The alphabet gains "!", so video 15's card reads exactly "thanks for the playtest, guys!".

## Scope

- In:
  - `tools/logo/alphabet.py`: "!" in `CHARS`, `_WIDTHS`, `_PIECES` and the docstrings;
  - `tools/logo/alphabet_test.py`: the refusal test no longer lists "!";
  - `tools/capture/advent/assemble.py`:
    - the reel kind in `load_series`;
    - `reel_length_ms` and `build_reel_edit`;
    - `main`'s reel branch;
  - `tools/capture/advent/series.json`: entries 15, 16 and 17;
  - `tools/capture/advent/ASSEMBLY.md`: a "The reel video" section.
- Out:
  - the footage itself (`PLAN-advent-15-reel`, `-16-reel`, `-17-reel`);
  - the cards of videos 16 and 17 (the developer places them later; each is then one more list item);
  - changes to `lesson.py`, `interview.py`, `make_title.py`, `make_message.py`, `tools/clip_edit`.

## Current state

- `alphabet.py` (read for this plan):
  - `CHARS = "abcdefghijklmnopqrstuvwxyzUD.:,?-_¯\\/()0123456789♥⚡ツ "`.
  - `_WIDTHS` gives "i", "." and ":" width 0.0.
  - "." is `[_dot(0.0, 0.0)]`. "?" ends in `_line(R, TOP_Y + R, R, -0.5 * W), _dot(R, 0.0)`.
  - `check_text("!")` returns `"unsupported character '!'"`.
  - `alphabet_test.py:373`: `test_still_unsupported_chars_are_refused` loops over `("G", "T", ";", "!")`.
  - `make_title.py` and `make_message.py` lay text out through `alphabet`, so they draw "!" as soon as it is in `CHARS`.
- `assemble.py` (read for this plan):
  - `load_series(path)` checks timing, ad and videos.
    - A video holding `"message"` allows only `logo_from` besides it. `_check_message(message, where, fade_ms)` checks `lines` (1–4 non-empty strings) and `ms` (an int above `fade_ms`), with messages prefixed by `where`.
    - Any other video allows `logo_from`, `titles` and an optional `sections`.
    - `_check_sections` checks a file name: a string ending in ".mp4", without "/" or "\\", and not "." or "..".
  - `build_edit` and `build_message_edit` build `{"output": OUTPUT, "clips": [...]}`.
    - The first two clips are the logo pair: `logo_from` for `logo_hold_ms + logo_fade_ms`, then `logo` for `logo_ms - logo_hold_ms` with `"xfade_ms": logo_fade_ms, "transition": "fade"`.
    - Each later clip carries `"xfade_ms": fade_ms` and `"transition": "black"`. With `fade_ms` 0 they carry `"xfade_ms": 0` and no `"transition"`.
    - The message clip is `{"file", "in_ms": 0, "out_ms": ms, "audio": false}`, because `make_message` writes a silent video.
  - `main` renders through `_run_tool(name, [sys.executable, <repo>/tools/..., ...])`:
    - `make_title` is called as `[title, <png>]`, with the default tagline "in Unbound", the look of the "... and shenanigans" cards of videos 02–05;
    - `make_message` is called as `[<mp4>, "--line", ..., "--duration-ms", ms, "--fps", OUTPUT fps]`.
- `series.json` holds videos 02–05 and 11. Videos 12–14 are interviews. The `logo_from` cycle (`ASSEMBLY.md`) after 14's `core.effect` continues with `core.player`, `deep.effect` and `deep.player`.
- Dependents (`bazel query 'rdeps(//..., …)'`):
  - `//tools/capture/advent:assemble` has 10 including itself: `:assemble_test`, `:assemble_smoke_test`, `:lesson`, `:lesson_test`, `:lesson_smoke_test`, `:interview`, `:interview_test`, `:interview_smoke_test`, `//:smoke`;
  - `//tools/logo:make_title` (the library holding `alphabet.py`) has 9: `make_message`, `lesson`, `interview` and their tests, and `//:smoke`;
  - `alphabet.py` is also a source of `alphabet_test`, `make_title_test`, `make_ad_test` and `make_message_test`.

## Design

### The "!" glyph

- `"!"` joins `CHARS`, directly after `"?"`.
- `_WIDTHS["!"] = 0.0`, as for "i" and ".".
- `_PIECES["!"] = [_line(0.0, -ASCENDER, 0.0, -0.5 * W), _dot(0.0, 0.0)]`: a stem from the ascender line down to the height where the stem of "?" ends, and the dot of ".".
- `glyph_pieces`'s docstring gets the shape sentence; `glyph_width`'s docstring lists "!" among the width-0 chars; `check_text`'s docstring lists "!" among the supported symbols.

### The reel

A reel entry is `{"logo_from": <token>, "reel": [<item>, ...]}`. An item is one of:
- a **file**: a string that passes `_check_sections`'s file-name rule;
- a **title**: `{"title": <non-empty string>}`;
- a **message**: `{"message": {"lines": [...], "ms": <int>}}`, checked by `_check_message`.

`load_series` classifies an entry in this order:
- message (`"message"` present, as today);
- else reel (`"reel"` present): allowed keys `logo_from` and `reel`. Any other key gives the existing `"videos.<NN>: unknown key '<key>'"`;
- else titles (as today).

After `logo_from` is checked, `reel` must be a non-empty list. Otherwise the message is `"videos.<NN>: reel must be a non-empty list"`. Each item is then checked in list order, with `<i>` its 1-based position:

| item | check | refusal message |
|---|---|---|
| a string | `_check_sections`'s file-name rule | `"videos.<NN>.reel.<i>: must be a file name ending in .mp4, a title or a message"` |
| a dict with exactly the key `title` | its value is a non-empty string | `"videos.<NN>.reel.<i>: title must be a non-empty string"` |
| a dict with exactly the key `message` | `_check_message(value, "videos.<NN>.reel.<i>.message", fade_ms)` | its existing messages, with that `where` |
| anything else (any other type, an empty dict, other keys, both keys) | — | `"videos.<NN>.reel.<i>: must be a file name ending in .mp4, a title or a message"` |

The same file may appear twice.

**Timeline.** logo_from, logo (crossfade), each item in list order, ad. Each join after the logo is a `fade_ms` fade through black, so n items have n + 1 joins. An item's length is:
- a file: its `_measure_ms` length;
- a title: `title_ms`;
- a message: its `ms`.

  `length = logo_ms + Σ item_ms + ad_ms − (n + 1) · fade_ms`

  With the committed timing and one file of 40000 ms: 2000 + 40000 + 4000 − 600 = 45400 ms.

**`main`'s reel branch.**
- A file item's path is `<sections dir>/<name>`.
- Missing files print `assemble: missing <path>` in list order, once per file item, and return 3 before anything is measured or rendered.
- Each file is measured with `_measure_ms`.
- Renders run when not a dry run, in this order:
  1. `logo_from.png` and `logo.png`, as for a titles video;
  2. per item in list order: a title through `make_title` as `[text, <work>/reel_<i>.png]`; a message through `make_message` as `[<work>/reel_<i>.mp4, "--line", <line> per line, "--duration-ms", str(ms), "--fps", str(OUTPUT["fps"])]`; a file renders nothing;
  3. `ad.png`.
- A failed render prints `assemble: <tool> failed` and exits 1, as today.
- `--dry-run` prints the edit and returns 0 after measuring; it writes no file.
- The finished-line message is unchanged: `assemble: wrote <out> (<length_ms> ms)`.

**`series.json` additions.**

```json
"15": {"logo_from": "core.player",
       "reel": [{"message": {"lines": ["thanks for the playtest, guys!"], "ms": 2500}},
                "gameplay.mp4",
                {"title": "... and shenanigans"},
                "shenanigans.mp4"]},
"16": {"logo_from": "deep.effect", "reel": ["gameplay.mp4"]},
"17": {"logo_from": "deep.player", "reel": ["gameplay.mp4"]}
```

- The card shows for 2500 ms, not `title_ms`'s 1500, because 30 characters need longer to read than a three-word title.

### Public API sketch

```python
# alphabet.py
def glyph_pieces(ch):
    r"""... (existing text) ... "!" is a line from (0, -ASCENDER) to (0, -0.5 W) and a dot at
    (0, 0)."""

def glyph_width(ch):
    r"""\brief The advance box width of `ch`: 0 for "i", ".", ":", "!"; ... (rest unchanged)"""

def check_text(text):
    r"""... "U", "D", the digits and every symbol of CHARS (":", ",", "?", "!", "-", "_", "¯",
    "\\", "/", "(", ")", "♥", "⚡", "ツ") are supported)."""

# assemble.py
def reel_length_ms(timing, item_ms):
    r"""\brief A reel video's timeline length: logo_ms + sum(item_ms) + ad_ms
    - (len(item_ms) + 1) * fade_ms.
    \pre timing is load_series's "timing"; item_ms is a non-empty list of ints, each > fade_ms.
    Pure."""

def build_reel_edit(series, video, item_ms, item_paths, assets):
    r"""\brief The clip_edit list of a reel video: {"output": OUTPUT, "clips": [n + 3 clips]}.
    \pre series["videos"][video] holds "reel" with n items (load_series-checked); item_ms and
    item_paths are lists of length n in reel order: item_ms[i] the file's measured ms, title_ms
    for a title, the message's ms for a message; item_paths[i] the absolute path string of the
    file, of <work>/reel_<i+1>.png (title) or of <work>/reel_<i+1>.mp4 (message); assets maps
    "logo_from", "logo", "ad" to absolute path strings.
    \detail Clips: {"image": logo_from, "duration_ms": logo_hold_ms + logo_fade_ms}; {"image":
    logo, "duration_ms": logo_ms - logo_hold_ms, "xfade_ms": logo_fade_ms, "transition":
    "fade"}; then per item: a file {"file": path, "in_ms": 0, "out_ms": item_ms[i], "audio":
    true}; a title {"image": path, "duration_ms": item_ms[i]}; a message {"file": path,
    "in_ms": 0, "out_ms": item_ms[i], "audio": false}; last {"image": ad, "duration_ms":
    ad_ms}. Every clip after the second carries "xfade_ms": fade_ms and "transition": "black",
    or with fade_ms 0 "xfade_ms": 0 and no "transition" (build_edit's rule). Its clip_edit
    length equals reel_length_ms(timing, item_ms). Pure."""
```

`load_series`'s docstring gains the reel paragraph: the classification order, the allowed keys, the item kinds and the messages in the table above. `main`'s docstring gains the reel branch as written above. The module docstring names the reel video and adds `reel_length_ms` and `build_reel_edit` to "Public API".

### Blast radius

- `alphabet.py`: a source of `//tools/logo:make_title`, with 9 dependents, and of four logo tests. The change only adds a char, so every text that laid out before lays out the same.
- `assemble.py`: target `//tools/capture/advent:assemble`, 10 dependents including itself. The titles and message paths are unchanged.
- Size: 6 files, 2 modules (`tools/logo`, `tools/capture/advent`), about 30–45 coder turns.

### Derived data

None. No sim, wire, map, kernel or snapshot data. The committed logo SVGs do not use "!", so `make_logo_check_test` is not affected.

## Acceptance criteria

- `python3 tools/logo/make_message.py OUT.png --line "thanks for the playtest, guys!"` exits 0.
- `load_series` accepts the committed `series.json` with entries 15–17.
- `assemble.py 15 --dry-run --sections DIR`, with DIR holding `gameplay.mp4` and `shenanigans.mp4`, prints an edit of 7 clips:
  - in order: `logo_from`, `logo`, `reel_1.mp4` (`"audio": false`, `out_ms` 2500), the gameplay file, `reel_3.png` (`duration_ms` 1500), the shenanigans file, `ad`;
  - every clip after the second carries `"xfade_ms": 300, "transition": "black"`.
- `assemble.py 15` with neither file in the sections directory prints two `assemble: missing` lines, gameplay first, and exits 3.
- A titles video (02) and the message video (11) give the same dry-run edit as before the change.
- `ASSEMBLY.md` has a "The reel video" section with:
  - the item kinds;
  - the length rule;
  - the 45400 ms example;
  - the render command.

## Test contract

- `alphabet`:
  - `check_text("!")` is None, and `check_text("guys!")` is None;
  - `glyph_width("!")` is 0;
  - `glyph_pieces("!")` is exactly one line from (0, -ASCENDER) to (0, -0.5 W) and one dot at (0, 0);
  - "!" meets the glyph rules the docstring states for every char of CHARS (the existing loop over `GLYPHS` covers it once "!" is in CHARS);
  - the refusal test keeps "G", "T" and ";".
- `load_series` with the reel:
  - accepts a reel of 1 file, and a reel of 4 items: a message, a file, a title and the same file again;
  - refuses `reel` that is `[]` or that is a string, with `"videos.<NN>: reel must be a non-empty list"`;
  - refuses, with `"videos.<NN>.reel.<i>: must be a file name ending in .mp4, a title or a message"` and the right `<i>`, each of: `"a/b.mp4"`, `"x.mov"`, `""`, `3`, `{}`, `{"file": "a.mp4"}`, and `{"title": "a", "message": {...}}`;
  - refuses `{"title": ""}` and `{"title": 3}` with `"videos.<NN>.reel.<i>: title must be a non-empty string"`;
  - refuses a message item with 5 lines, and one whose `ms` equals `fade_ms`, with `_check_message`'s messages under `"videos.<NN>.reel.<i>.message"`;
  - for an error in the second item, `<i>` is 2 (1-based);
  - gives `"videos.<NN>: unknown key 'titles'"` for a reel entry with `titles`, and the same message naming `'sections'` for one with `sections`;
  - gives `"videos.<NN>: unknown key 'reel'"` for an entry with both `message` and `reel`;
  - gives the existing logo_from message for a bad `logo_from` in a reel entry (logo_from is checked before reel).
- `reel_length_ms`:
  - one item: equals `logo_ms + item + ad_ms − 2 · fade_ms`;
  - three items: subtracts `4 · fade_ms`.
- `build_reel_edit`:
  - with n = 1 (a file) and n = 3 (a message, a file, a title): n + 3 clips in the documented order, each item's clip of its kind's shape (file `audio` true, message `audio` false, title an image clip);
  - with `fade_ms` 0, every clip after the second has `"xfade_ms": 0` and no `"transition"` key;
  - the edit's `clip_edit` length (`load_edit`'s rule) equals `reel_length_ms`.
- `main`:
  - a reel with missing files prints one `assemble: missing` line per missing file item in list order, exits 3, and calls no render tool;
  - a reel of a message, a file and a title, with the tool seam stubbed, makes render calls in the order make_logo_anim, make_logo_anim, make_message (`reel_1.mp4`), make_title (`reel_3.png`), make_ad, with the argument lists above;
  - `--dry-run` with present files exits 0 and prints the edit JSON on stdout. Use generated 1 s clips as the smoke test does; skip without ffmpeg.
- Smoke: a reel of one generated 1 s clip and one title, assembled for real and measured with ffprobe, gives 2000 + 1000 + 1500 + 4000 − 900 = 7600 ms, within the existing smoke test's tolerance.
- Not tested: the committed timing values, the card and ad texts, rendered pixels, the look of "!".

## Playtest steps

None. The videos' plans carry the human check, and P-REP-101 sees the card.

## Sequencing

1. `alphabet.py` "!" and its docstrings; the refusal list in `alphabet_test.py`. Builds and passes on its own.
2. `assemble.py`:
   - the `load_series` reel branch and docstring;
   - `reel_length_ms` and `build_reel_edit`;
   - the `main` reel branch;
   - the module docstring.
3. `series.json` entries 15–17; the `ASSEMBLY.md` section.

This plan runs before `PLAN-advent-15-reel`, `-16-reel` and `-17-reel` render their finals. Their footage steps can run in parallel with it, because the files are disjoint.

## Open questions

None.

## Out of scope / follow-ups

- The cards of videos 16 and 17, and the shenanigans clips of 16 and 17: one list item each once the developer places them.
