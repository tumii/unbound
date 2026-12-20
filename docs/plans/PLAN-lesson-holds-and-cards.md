# PLAN-lesson-holds-and-cards: overlays through the narration hold, a lettering card, design notes read their bold lines

Status: ready
Pair: normal
Backlog source: docs/backlog/advent-19-improve.md:
- "then fade to black (text: a few moments later... in unbound font), fade to inbound scene";
- design note: "only read the thick points";
- the first render's critic note, filed as ISSUE 26-12-20-03.

Runway `docs/plans/PLAN-RUNWAY-advent-19.md`, piece 9.
Concept sources: none (presentation tooling)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Three changes to `tools/capture/advent/lesson.py`, used by video 19's second round:
1. A spotlight, box or callout that lasts to the end of its split's played span stays on through the segment's hold, including the hold the narration grows. A number is then on screen while it is spoken. This closes ISSUE 26-12-20-03.
2. A new segment kind `card`: a full-frame black card with one line in the unbound lettering ("a few moments later..."), silent, faded in and out.
3. A design segment or coda entry without `say` reads only its level-0 lines, the bold ones, and their accents. Today it reads the heading and every line.

## Scope

- In:
  - `tools/capture/advent/lesson.py`;
  - `tools/capture/advent/LESSON.md`;
  - closing `docs/issues/low-26-12-20-03-*.md` together with its code link, if any (`grep -rn 'ISSUE 26-12-20-03'`).
- Out:
  - Callout placement (the critic's "callouts cover their beat");
  - the silence after the summary;
  - the coda clips touching the bottom edge;
  - marks: they keep "the hold never shows one".

  These are follow-ups below.

## Current state

- `_segment_command` (`lesson.py:1421-1566`) gives every spotlight, box, mark and callout `enable='gte(t,start)*lt(t,end)'`, with `start = (from_ms − in_ms)/1000` and `end = (to_ms − in_ms)/1000`. The segment's length is `played + hold`, and the hold clones the last frame (`tpad`). So an overlay ending at `out_ms` vanishes when the hold starts.
- The narration grows a segment's `hold_ms` in `narrated_timing` (`lesson.py:1149-1170`, `card["hold_ms"] = card.get("hold_ms", 0) + extra`). The render then uses the grown segment (`_segment_command` call at `:1942`).
- `_check_callouts` / `_check_boxes` / `_check_spotlights` require `in_ms <= from_ms < to_ms <= out_ms` (LESSON.md "Boxes", "Spotlights", "Callouts").
- `_starts_run` (`:1049`) is true for the first segment, a design segment, the segment after a design segment, and a change of point. `build_edit` fades exactly those runs (`:1201`). `expected_length_ms` counts them (`_runs`).
- `_design_sentences` (`:1068`) reads the heading, then every line's text, then its accent. `spoken_texts` uses it for design segments and coda entries.
- `_segment_sentences` (`:1082`) treats a design segment before a split as "no previous" (it resets the list-prefix rule).
- `summary_svg` (`:930-966`) draws its heading in the unbound lettering:
  - `make_title.line_svg(text, uid, box, scale, make_logo.SMALL_OUTLINE, "#ffffff")`;
  - `scale = make_title.PX_PER_UNIT_AT_1080 * make_title.TAGLINE_SCALE`;
  - `box = make_title.line_box(x, baseline, scale, total)`, with `total = alphabet.layout(text, 0, 0)[1]`, centred on x 960;
  - `make_logo.glow_filter("title")` in the defs.
- `alphabet.check_text(text)` validates the logo alphabet (LESSON.md "kicker, title").
- `_card_command(png, voice_wav, length_ms, out)` (`:1406`) renders a still card with a voice into an mp4. A silent still is an image clip `{"image", "duration_ms"}` in `build_edit`.

## Design

### 1. Overlays through the hold

- For a split's spotlights, boxes and callouts, an overlay with `to_ms == out_ms` is enabled from its start to the end of the segment: `enable='gte(t,start)'`, through the whole hold, including the narration's growth.
- An overlay with `to_ms < out_ms` keeps its window.
- Marks are unchanged.
- The validation is unchanged: `to_ms <= out_ms` already allows it.

### 2. The `card` segment kind

`{"card": "a few moments later...", "duration_ms": 1500}`:
- `card`: a text in the logo alphabet (`alphabet.check_text` passes). Its width at the card scale must fit 1600 px, else `lesson: segments[i].card is wider than 1600 px`.
- Keys: `card`, `duration_ms` (≥ 1 integer) and `hold_ms` (optional, as for every kind). Any other key, including `point`, `body`, `note`, `say` and every overlay, is refused with the generic unknown-key message.
- Rendering:
  - The card is `card_<k>.png`, 1920×1080 from `card_svg(text)`: black, the text in the unbound lettering at `scale = make_title.PX_PER_UNIT_AT_1080 * make_title.TAGLINE_SCALE`, centred on x 960 at baseline 560.
  - The segment is that PNG, silent, for `duration_ms + hold_ms`. It is rendered as a still clip into `segment_<k>.mp4`: `_card_command` with silence, or an equivalent ffmpeg still-plus-`anullsrc` command, so that `build_edit` keeps one file per segment.
- Joins: a card starts a run, and so does the segment after it. `_starts_run` treats `card` like `design`, so it fades through black on both sides. `_runs` and `expected_length_ms` follow from that.
- Narration: a card is never narrated. Its spoken text is "". For the "new lines only" rule, `_segment_sentences` skips cards: a split's previous segment is the last segment before it that is not a card. A design segment still resets. So a body that continues across a card is not read again.
- Point counter: a card has none. The next segment's panel is as usual.

### 3. Design narration

Without `say`, a design segment or coda entry reads its level-0 lines in order, each line's text followed by its accent when it has one, each made a sentence. Its heading and its level-1 lines are not read. A design with no level-0 line is silent ("").

### LESSON.md

Updated where these rules live:
- "The lesson file": the `card` bullet;
- "Boxes", "Spotlights", "Callouts": the hold rule;
- "Narration": the design rule;
- "Order and length": card joins.

### Public API sketch (`lesson.py`)

```python
def card_svg(text):
    r"""\brief The 1920x1080 card of a "card" segment as an SVG string: black, `text` in the
    unbound lettering.
    \detail make_title.line_svg(text, "card", box, scale, make_logo.SMALL_OUTLINE, "#ffffff") with
    scale = make_title.PX_PER_UNIT_AT_1080 * make_title.TAGLINE_SCALE and box =
    make_title.line_box(x, 560, scale, total), total = alphabet.layout(text, 0.0, 0.0)[1] and x
    putting the box centre at 960; defs hold make_logo.glow_filter("title") and the line's defs.
    The text is not a <text> element.
    \pre alphabet.check_text(text) is None and total * scale <= 1600. Pure."""

def _starts_run(segments, k):
    r"""\brief Whether segment k starts a run: the first, a design or card segment, the one after
    a design or card segment, or one whose point differs from the previous one's."""

def _design_sentences(design):
    r"""\brief The automatic spoken text of a design card: the sentence of each level-0 line's
    text, then of its accent when it has one, in line order, joined by one space; the heading and
    level-1 lines are not read; "" without a level-0 line. A string entry is a level-0 line."""
```

The `_segment_command` docstring changes:
- spotlights, boxes and callouts are each "enabled over [(from_ms − in_ms)/1000, (to_ms − in_ms)/1000) s, or from (from_ms − in_ms)/1000 to the segment's end when to_ms == out_ms";
- marks keep their window.

`spoken_texts`: a card segment's text is "".

`load_lesson` errors, new:
- `lesson: segments[i].card ...`, from `alphabet.check_text`'s message;
- `lesson: segments[i].card is wider than 1600 px`;
- `lesson: segments[i] needs duration_ms`, worded like the existing design and grid message.

### Blast radius

- No Bazel C++ target.
- Files: `lesson.py`, `LESSON.md`, the issue file, and `lesson_test.py` (the tester's).
- About 40–60 coder turns.

### Derived data

None. Rendered videos are not re-rendered; video 19 renders again in piece 11.

## Acceptance criteria

- `_segment_command` for a split whose callout has `to_ms == out_ms` gives that callout an enable expression with no upper bound. A callout with `to_ms < out_ms` keeps its window (`lesson_test.py`).
- A lesson with `{"card": "a few moments later...", "duration_ms": 1500}` between two splits of one point:
  - loads;
  - `build_edit` fades the card and the split after it;
  - `expected_length_ms` equals the edit's length;
  - `spoken_texts` gives the card "".
- `_design_sentences` of a design with heading "design note", one level-0 line with an accent and one level-1 line gives exactly the level-0 sentence and its accent.
- `docs/issues/low-26-12-20-03-*.md` is deleted.

## Test contract

- Overlay windows:
  - for each of spotlight, box and callout: `to_ms == out_ms` gives an unbounded window, and `to_ms == out_ms − 10` a bounded one;
  - a mark with `to_ms == out_ms` stays bounded.
- `card` loading:
  - valid text;
  - text outside the alphabet (an uppercase letter other than U/D, e.g. "A") is refused;
  - a text wider than 1600 px is refused (a long string of "w");
  - each forbidden key (`point`, `body`, `say`, `callouts`) is refused;
  - a missing `duration_ms` is refused;
  - `duration_ms` 0 is refused.
- `_starts_run` / `build_edit` / `expected_length_ms`:
  - card first, card last, and card between splits of the same point;
  - two cards in a row.
- `spoken_texts`:
  - a card gives "";
  - a split after a card, with the same point and the same text body as the split before the card, reads nothing;
  - with a list body that extends the earlier one, it reads only the new entries;
  - a split after a card that follows a design segment reads its whole body.
- `_design_sentences`:
  - level-0 only;
  - mixed levels;
  - only level-1 lines, which gives "";
  - an accent on a level-1 line, which is not read;
  - a string entry, which counts as level 0.
- `card_svg`: a well-formed SVG of 1920×1080 with no `<text>` element.
- Smoke: `lesson.py 19 --dry-run` on the merged tree still passes (the current 19 lesson has no card).
- Do not test pixel positions of the lettering or ffmpeg's rendering.

## Playtest steps

None; the art critic judges the card and the held overlays on video 19's next render (piece 11).

## Sequencing

1. Overlay hold rule in `_segment_command`, its docstring, and LESSON.md "Boxes"/"Spotlights"/"Callouts". Delete the issue file and any `ISSUE 26-12-20-03` link. Commit "Lesson: overlays that reach the split's end stay through the hold".
2. Design narration in `_design_sentences` and LESSON.md "Narration". Commit "Lesson: design cards read their bold lines".
3. `card` kind: loading, `_starts_run`, `spoken_texts` and `_segment_sentences`, `card_svg`, the render in `main`, and LESSON.md. Commit "Lesson: lettering card segment".

## Open questions

None.

## Out of scope / follow-ups

- A callout height option (`y`), so a number can sit clear of the beat it names. This was the critic's note on video 19, which the developer did not ask for.
- The silence after a narrated summary.
- The coda clips touching the bottom frame edge.
- Crop/zoom on splits, already a follow-up of piece 7.
