# PLAN-logo-animation: the animated unbound logo, part 1 (timeline, frames, video)

Status: ready
Pair: art-ultra (the result is judged by how it moves and looks; the code is one Python module subtree)
Backlog source: docs/backlog/animate-the-logo.md (the file is empty; the draft was given in the planning session and is quoted below)
Concept sources: no guidance row covers the logo. Colours: `src/unbound/world/team_palette.hpp` (`k_merc_colors`, `canonicalTeamColors(1)`, `canonicalTeamColors(2)`, the `effect` role). Glyphs, shield and glow: `tools/logo/make_logo.py`.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 1 of 2. Part 2 is `docs/plans/PLAN-logo-animation-page.md`: the animated SVG generated from this plan's timeline, and its use on the configure page's home page. Part 2 needs this plan merged.

The draft, verbatim:

> Plan to generate an animated version of the unbound logo.
> It should highlight the movement mechanics and introduce one letter after the other.
> Some ideas you might want to incorporate:
> - The o is a disc flying in, or the crater a disc explosion leaves. This is a candidate to start the animation with.
> - the u:s and n:s could be the trail of a capsule skiing a bowl/half pipe
> - it could also be the trail or a capsule using a grappling hook to do a tight turn
> - one letter could bounce in (rubber patch by some grenade thrown from of screen first, then trampoline into position (could also be the b)
> - wallrun could be shwon by a 2d/3d transform where you are a capsule wall-riding a structure (letter), maybe even one that formerly used differently (we are running out of letters...)
> - the b and d are an utility arm (b stem) reaching for the pole of a flag (d) -- which could be punted (flying and hit with a disc) into position
> - the capital U should be the final part and it can hover in from above with a fan of thrusters lowering it down.
> - once everything is settled , the shield forms around the the letters and the glow goes  through/pulses in  the 3 fraction effect colors before it settles back to the greenish tone it has
>
> This will be used for videos and can also be used on the configure page.

Developer decisions from the planning session:
- Beat sheet: right side first, then left (table under Design).
- Length about 11 s.
- The video ends on the shield mark alone (no word).
- The pulse uses the `effect` role of the team palette.

## Goal

A deterministic, code-generated animation of the shield mark. Each letter enters through one of the game's movement mechanics: disc, ski, grapple, flag punt, grenade bounce with arm reach, wallrun, and thruster hover. The shield then forms, and the glow pulses through the three faction effect colours and settles on the logo's green.
This part delivers the timeline model, standalone frames, stills for review, and a 1080p60 video for trailers.
Part 2 puts the same timeline on the configure page.

## Scope

- In:
  - `tools/logo/logo_anim.py`: the timeline model (`scene(t)`), the glow colour over time, and a static SVG of any frame.
  - `tools/logo/make_logo_anim.py`: a CLI that writes one frame SVG, a set of review stills (PNG), or the video (PNG frames with alpha plus an mp4 on black).
  - An `exports_files` entry for `team_palette.hpp` so the tools and their tests read the faction colours from the game's table.
- Out:
  - The animated SVG and anything on the configure page (part 2).
  - The info page's home mark.
  - Sound.
  - The word "Unbound" under the shield.
  - Any change to `make_logo.py` or to its four outputs.
  - Any edit of the clip editor (`tools/clip_edit`). The mp4 is a clip it can take as it is.

## Current state

- `tools/logo/make_logo.py` (stdlib only) builds the logo from rules. It is imported, never changed:
  - `glyph_pieces(letter)`: centre-line pieces, `("line", p0, p1)` or `("arc", centre, r, a0, a1)`, in letter space (baseline y = 0, x-height y = -W).
  - `piece_d`, `sample_piece`, `glyph_points`.
  - `letter_centres()`, `shield_layout()`: transforms of the form `translate(x y) rotate(deg)`, in `LETTER_NAMES` order `("U", "n1", "b", "o", "u", "n2", "d")`.
  - `cap_u_outline()`: the capital U is drawn as an outline band through a clip path, not as a stroke.
  - `shield_path()`, `shield_geometry()`.
  - `glow_filter(prefix)`: feGaussianBlur stdDeviation 2.2, merged twice over the source.
  - The constants `W = 30`, `R = 15`, `STROKE = 8`, `OUTLINE = 1.7`, `ASCENDER = 52.5`, `GLOW = "#8fd6a0"`, `SHIELD_FILL = "#000000"`, and `f()` (two-decimal number text).
- The placed letters, computed from those functions for this plan:

  | name | transform (`shield_layout`) | body centre | centre-line length | x range | y range |
  |---|---|---|---|---|---|
  | U | `translate(27 123.11) rotate(0)` | (42, 108.11) | 122.48 | 27–57 | 67.6–123.1 |
  | n1 | `translate(27 143.11) rotate(90)` | (42, 158.11) | 77.12 | 27–57 | 143.1–173.1 |
  | b | `translate(34.11 211.01) rotate(44.94)` | (55.32, 210.99) | 131.75 | 40.3–71.2 | 173.8–226.0 |
  | o | `translate(85 247) rotate(0)` | (100, 232) | 94.25 | 85–115 | 217–247 |
  | u | `translate(144.66 232.2) rotate(-44.94)` | (144.68, 210.99) | 77.12 | 123.5–159.7 | 189.8–226.0 |
  | n2 | `translate(173 173.11) rotate(-90)` | (158, 158.11) | 77.12 | 143–173 | 143.1–173.1 |
  | d | `translate(179.21 108.09) rotate(224.94)` | (158, 108.11) | 131.75 | 120.9–173 | 93.1–124.1 |

  - Shield: left x 5, right x 195, top y 13.42 (left) to 45.72 (right), tip y 290.19.
  - The static mark's view box is `-5 3.42 210 296.77`.
  - Ends of the strokes in screen space:
    - u's first piece starts at its left tip (123.5, 211); its last piece ends at its top tip (144.7, 189.8), heading up-left.
    - n2's last piece ends at its upper foot (173, 143.1); its first piece starts at its lower foot (173, 173.1). The arch is on the left, round the centre (158, 158.11).
    - n1's first piece starts at its upper foot (27, 143.1) and its last ends at the lower foot (27, 173.1). The arch is on the right.
    - b's pieces are its circle (length 94.25), then its stem (37.5), so the circle is 0.715 of its length.
- `src/unbound/world/team_palette.hpp` holds the `effect` colours in the form `Color{r, g, b, 255}`. In each `TeamColors{...}` the `effect` is the second `Color`:
  - MERC (`k_merc_colors`): 184, 33, 50.
  - CORE (`case 1:`): 53, 182, 164.
  - DEEP (`case 2:`): 242, 193, 78.
  - Target `//src/unbound/world:team_palette`. The package has no `exports_files` yet.
- `tools/logo/BUILD.bazel` has two `py_test`s, `make_logo_check_test` and `make_logo_test`. Both are `target_compatible_with = ["@platforms//os:linux"]` and both import `make_logo` from the same directory.
- `tools/clip_edit/edit.py` cuts mp4 clips. Its example output is 1920x1080 at 60 fps.
- Host tools on the Linux box: rsvg-convert 2.63.4, ffmpeg with libx264, and 16 cores.
- No status file describes a logo animation. `docs/backlog/ZZZ-housekeeping.md` lists "logo animation" as a scratch item.

Probe results (`generated/probe/logo-anim-1/`, `generated/probe/logo-anim-2/`, BASE 040d190878453cf46fd7df74894b2c56e6508c8f):
- rsvg-convert renders the committed mark (masks, clip path, glow filter) like Chromium:
  - pixel (43, 386) at 840 px wide is srgb(143,214,160) in both;
  - mean green is 0.1162 against 0.1158.
- rsvg rounds a fractional height up (296.77 × 4 → 1188 rows). So frames pass both `-w` and `-h`, and the frame SVG carries exact `width`/`height`.
- rsvg honours `stroke-dasharray`/`stroke-dashoffset` on paths inside a `<mask>`, on lines and arcs alike: the drawn half is lit and the other half dark.
- rsvg takes 0.125 s per 1080-px-high logo frame on one core; there are 16 cores.
- A filter whose region is a percentage of the bounding box draws nothing on a perfectly horizontal line. This holds in rsvg, Chromium and Firefox (all 0). The same blur with `filterUnits="userSpaceOnUse"` draws a halo, identical in all three (69 on the line, 19 at 9 px).

## Design

### Files and dependencies

- New `tools/logo/logo_anim.py`, stdlib only. It does `import make_logo as m` from its own directory, the way `make_logo_test.py` does (`sys.path.insert(0, dirname(abspath(__file__)))`).
- New `tools/logo/make_logo_anim.py`: the CLI. It imports `logo_anim`.
- `src/unbound/world/BUILD.bazel`: `exports_files(["team_palette.hpp"], visibility = ["//tools/logo:__pkg__"])`.
- No C++ change and no new C++ edge. The dependency gate only reads `cc_*` rules (`scripts/depgraph.py` `QUERY_EXPRESSION`).
- Determinism: `scene(t)` is a pure function of `t`. There is no `random` and no wall clock; flame flicker is a function of `t` such as a sine.

### Composition and look (engineering choices)

- View box: 16:9, centred on the static mark's view box centre (100, 151.8). Its height is the mark's view-box height (296.77) divided by `MARK_SHARE = 0.8`, which gives (-229.74, -33.68, 659.48, 370.96). `view_box()` computes it from `shield_geometry()` with the static `svg()` margin of 10, so it follows any logo change.
- "Off-screen" means outside this view box.
- Every actor is drawn in the logo's style: the outline of a stroke, glowing.
  - A centre line is stroked white at its full width in a mask, then black at width − 2 × `OUTLINE`, both with round caps.
  - A rect over the view box, filled with the current glow colour, shows through that mask inside a group with the glow filter.
- Each actor has its own mask and its own glowing rect, so actors that cross each other show two outlines. Settled letters do not overlap: the gaps are at least 5.5 by `make_logo`'s spacing contract.
- The capital U uses `cap_u_outline()` as `make_logo.outline_mask_part` does.
- The glow filter is `make_logo.glow_filter`'s blur and merge, with `filterUnits="userSpaceOnUse"` and the view box as its region (probe logo-anim-2: a bounding-box region drops a straight line). It is defined once per document.
- Colours: every actor and the shield edge use the glow colour of the moment (`glow_rgb(t)`). The shield fill is `SHIELD_FILL`. There are no other hues.
- Prop shapes, in letter units, each with its own local frame:

  | actor | centre line | stroke |
  |---|---|---|
  | capsule | the segment (-5, 0)–(5, 0), heading along +x | 9 |
  | disc | circle r 6, posed with `sy` 0.45 so it reads as a flying disc | 4 |
  | grenade | circle r 3 | 4 |
  | patch | circle r 14, posed with `sy` 0.25 | 4 |
  | flash ring | circle r `R`, scaled | 4 |
  | grapple | the segment (0, 0)–(1, 0), posed with `sx` = length | 1.6, plain white in the mask (no black inner), butt caps |
  | flame | the segment (0, 0)–(1, 0), posed with `sx` = length | 4, round cap |

- A pose's scale also scales the stroke. This is intended: the crater's overshoot and the wall's foreshortening both read through it.

### Beat sheet

`DURATION_S = 11.0`. Beats are contiguous. `s` and `e` are a beat's start and end, `d = e − s`.

| beat | s–e (s) | letter | mechanic |
|---|---|---|---|
| `o` | 0.0–1.2 | o | A disc flies in from off-screen left along a slight arc and hits o's centre at `s + 0.4d`. A flash ring expands and fades; the o grows from nothing past full size and settles (the crater). |
| `u` | 1.2–2.2 | u | The capsule drops in from off-screen above-left and skis the u's bowl from the left tip to the top tip. Its trail is the u being drawn. |
| `n2` | 2.2–3.2 | n (right) | The same capsule flies on without a break: up from the u, arcing right over n2, then turning left into n2's upper foot. It runs left along the upper leg, grapples the arch centre and whips round the arch, then runs out along the lower leg and leaves off-screen right. Its trail is n2. |
| `d` | 3.2–4.4 | d | The d stands as a flag at a rest spot right of the shield. A disc from off-screen right hits it at `s + 0.3d`, and it tumbles along an arc into place. |
| `b` | 4.4–5.6 | b | A grenade thrown from off-screen left lands under b's place at `s + 0.3d` and leaves a rubber patch. The b falls from above the view box, hits the patch, squashes, and trampolines up into place, stem still hidden. The patch fades. |
| `reach` | 5.6–6.2 | b | b's stem grows out of its bowl towards d's pole: the utility arm reaching for the flag. The gap between the stems stays. |
| `n1` | 6.2–7.4 | n (left) | n1 appears as a faint wall seen at a grazing angle (foreshortened and leaning about its feet line). The capsule enters from off-screen left and wall-rides along it, drawing the bright n1 on the wall, then leaves left. The wall then turns flat into the logo plane. |
| `U` | 7.4–8.8 | U | The capital U lowers from above the view box on a fan of five thruster flames, decelerating into place. The flames shrink to nothing as it settles. |
| `shield` | 8.8–9.6 | – | The shield edge draws itself round from its top-left corner, and the black fill fades in. |
| `pulse` | 9.6–11.0 | – | The glow colour runs green → MERC → CORE → DEEP → green, peaking at `s + k·d/4` for k = 1, 2, 3. |

The `pulse` order is the palette's team order for MERC (team 0), CORE (team 1) and DEEP (team 2).

Settle times (letter final, fully drawn and opaque from then on): o 1.2, u 2.2, n2 3.2, d 4.4, b 6.2 (end of `reach`), n1 7.4, U 8.8. The U settles last.

The curves of each flight, the easing and the squash amounts are the coder's art, within the contract below. Draw orders and entry sides are fixed so that each path is continuous (see the table under Current state):
- u is drawn in glyph order.
- n2 in reverse glyph order, starting at its upper foot.
- n1 in glyph order, starting at its upper foot.
- b in glyph order: the circle, then the stem.

### Drawing rule (frames)

An actor with draw fraction `f` draws its pieces in its draw order. Piece `i`, with length `L_i` and cumulative start `C_i` over the total `L`, gets `stroke-dasharray="L_i L_i"` and `stroke-dashoffset = L_i·(1 − clamp((f·L − C_i)/L_i, 0, 1))`.
- Pieces with nothing drawn are left out, which avoids round-cap dots.
- The outer (white) and inner (black) strokes carry the same dash.
- An actor with opacity 0 is left out of the frame.
- Lengths are exact: a line's length, or `r·|a1 − a0|` for an arc.

### Video and stills

- `make_logo_anim.py --video DIR [--width 1920] [--height 1080] [--fps 60] [--hold-ms 1000] [--dry-run]`.
  - It writes `DIR/svg/frame_NNNNN.svg` and `DIR/frames/frame_NNNNN.png` (RGBA, transparent background), then `DIR/unbound_logo_anim.mp4` (the frames over black, H.264 yuv420p, crf 18).
  - The default DIR is `generated/logo_anim/` under the repo root.
  - rsvg-convert jobs run in a thread pool of `os.cpu_count()` workers.
  - Expected run time on the 16-core box: 721 frames × 0.125 s ÷ 16 ≈ 6 s of rendering, plus ffmpeg's 12 s encode at 1080p60. Under 2 minutes in total.
- `make_logo_anim.py --stills DIR [--width 1280]` writes `DIR/still_MMMMM.png` (`MMMMM` = the time in ms, five digits) at `still_times()`, sized width × width·9/16, on black. These are the art critic's batch. They run inside the sandbox, since rsvg needs no display.
- `make_logo_anim.py --frame T OUT.svg` writes `frame_svg(T, 1920, 1080, "#000000")`.
- Exit codes:
  - 0: done.
  - 1: rsvg-convert or ffmpeg failed. The tool's stderr is printed.
  - 2: a bad argument, or a missing `rsvg-convert`/`ffmpeg` (`shutil.which`). The message is printed after `make_logo_anim: `.

### Public API sketch

`tools/logo/logo_anim.py`; Doxygen in the docstrings as `make_logo.py` does (`r"""\brief ..."""`). Times are seconds (float). Points are logo units, SVG y down.

```python
DURATION_S = 11.0
MARK_SHARE = 0.8
FACTION_ORDER = ("MERC", "CORE", "DEEP")
ACTOR_IDS = ("shield", "patch", "wall-n1", "letter-U", "letter-n1", "letter-b", "letter-o",
             "letter-u", "letter-n2", "letter-d", "flash-o", "disc-o", "disc-d", "grenade",
             "grapple", "capsule", "flame-0", "flame-1", "flame-2", "flame-3", "flame-4")

class Beat(NamedTuple):
    r"""\brief One beat: its name and its window [start, end) in seconds."""
    name: str
    start: float
    end: float

class Pose(NamedTuple):
    r"""\brief An actor's placement: translate(x y) rotate(deg) skewX(skew) scale(sx sy),
    applied in that order to the actor's local coordinates (for a letter, letter space)."""
    x: float
    y: float
    deg: float = 0.0
    sx: float = 1.0
    sy: float = 1.0
    skew: float = 0.0

class Actor(NamedTuple):
    r"""\brief One actor at one time: id (one of ACTOR_IDS), pose, opacity in [0, 1] and draw
    fraction in [0, 1].
    \detail For "shield", draw is the drawn share of the edge and opacity the fill's opacity;
    the shield's pose is always Pose(0, 0). Props other than the grapple have draw 1."""
    id: str
    pose: Pose
    opacity: float
    draw: float

def beats() -> tuple[Beat, ...]:
    r"""\brief The ten beats in order: "o", "u", "n2", "d", "b", "reach", "n1", "U", "shield",
    "pulse".
    \detail The first starts at 0, each starts where the previous ends, and the last ends at
    DURATION_S."""

def beat(name: str) -> Beat:
    r"""\brief The beat called name.
    \pre name is one of the names beats() returns; anything else raises KeyError."""

def view_box() -> tuple[float, float, float, float]:
    r"""\brief The animation's view box (x0, y0, width, height) in logo units.
    \detail height = (shield tip - shield top_left + 2 * 10) / MARK_SHARE, width = height * 16 / 9;
    centred on the centre of the static mark's view box (make_logo.svg(False)), so the shield's
    height is MARK_SHARE of the view's minus the static margins."""

def final_pose(name: str) -> Pose:
    r"""\brief A letter's settled pose: the translate and rotate of its make_logo.shield_layout()
    transform, with sx = sy = 1 and skew = 0.
    \pre name is in make_logo.LETTER_NAMES; anything else raises KeyError."""

def pose_transform(pose: Pose) -> str:
    r"""\brief The SVG transform text "translate(x y) rotate(deg) skewX(skew) scale(sx sy)", every
    number written with make_logo.f()."""

def trail_point(name: str, fraction: float, pose: Pose | None = None) -> tuple[float, float]:
    r"""\brief The point at `fraction` of letter `name`'s centre line along its draw order, mapped
    by pose (default final_pose(name)).
    \pre name is one of "u", "n2", "n1", "b"; anything else raises KeyError.
    \detail Draw orders: "u", "n1" and "b" in make_logo.glyph_pieces order; "n2" reversed (its last
    piece first, each piece walked backwards). fraction is clamped to [0, 1] and measured along
    exact piece lengths (line length, r * |a1 - a0| for an arc). trail_point("n2", 0) is n2's upper
    foot, about (173, 143.1); trail_point("u", 0) is u's left tip, about (123.5, 211)."""

def scene(t: float) -> tuple[Actor, ...]:
    r"""\brief Every actor at time t, in ACTOR_IDS order (back to front).
    \detail t is clamped to [0, DURATION_S]. Pure: equal t gives equal results. The per-beat
    contract (letters, props, shield) is the plan's beat sheet; see the Test contract."""

def actor_bounds(actor: Actor) -> tuple[float, float, float, float]:
    r"""\brief (xmin, ymin, xmax, ymax) of the actor's drawn stroke after its pose: the drawn
    centre-line samples (at most make_logo.SAMPLE_STEP apart in local space), posed, widened by
    half the stroke width times the pose's largest scale. For an actor with draw 0, the bounds
    of its undrawn centre line."""

def glow_rgb(t: float) -> tuple[int, int, int]:
    r"""\brief The glow colour at time t as 0..255 integers.
    \detail make_logo.GLOW for t <= beat("pulse").start and for t >= beat("pulse").end; at each
    pulse_peaks() time exactly that faction's effect colour; linear per channel between those
    keys, rounded to the nearest integer."""

def pulse_peaks() -> tuple[tuple[str, float], ...]:
    r"""\brief The three (faction, time) colour peaks in FACTION_ORDER, at pulse start +
    k * (pulse length) / 4 for k = 1, 2, 3."""

def faction_effect_rgb(header_text: str) -> dict[str, tuple[int, int, int]]:
    r"""\brief The effect colours of "MERC", "CORE" and "DEEP" read from the text of
    src/unbound/world/team_palette.hpp.
    \detail MERC: the second `Color{r, g, b, a}` after `k_merc_colors{`; CORE and DEEP: the second
    `Color{...}` after `case 1:` and `case 2:`. Whitespace between tokens is free.
    \pre header_text holds those three blocks; otherwise raises ValueError."""

def frame_svg(t: float, width: int, height: int, background: str | None = None) -> str:
    r"""\brief A standalone SVG of the scene at time t.
    \detail Root <svg> has width, height and viewBox = view_box() (numbers with make_logo.f()),
    role="img" and aria-label="unbound"; every id starts with "f-". One glow filter "f-glow" with
    filterUnits="userSpaceOnUse" and the view box as its region. background None draws no
    backdrop; a colour adds <rect id="f-bg"> over the whole view box, first in the body.
    Each actor with opacity > 0 has a mask "f-<actor id>-m" holding one
    <g transform="pose_transform(actor.pose)"> with its strokes (dashed by the drawing rule), and a
    group <g id="f-<actor id>" opacity="f(opacity)"> holding the masked rect in glow_rgb(t). The
    shield is the exception: it is drawn while its draw or its opacity is above 0, its group has
    opacity 1, and its black fill path (make_logo.shield_path()) carries the fill opacity behind
    the edge, whose dash follows the drawing rule with the shield's draw."""
```

`tools/logo/make_logo_anim.py`:

```python
def still_times() -> tuple[float, ...]:
    r"""\brief The review still times: each beat's midpoint and end, sorted, without duplicates."""

def frame_times(fps: int, hold_ms: int) -> tuple[float, ...]:
    r"""\brief The video's frame times: k / fps for k = 0 .. N - 1, N = round((DURATION_S +
    hold_ms / 1000) * fps) + 1.
    \pre fps >= 1 and hold_ms >= 0 (integers); otherwise raises ValueError."""

def video_commands(out_dir: pathlib.Path, width: int, height: int, fps: int, hold_ms: int):
    r"""\brief The video's jobs as (frames, encode): frames a list of (t, svg_path, png_path,
    rsvg_argv) in frame_times order, encode the ffmpeg argv.
    \pre width and height are positive even integers, fps >= 1, hold_ms >= 0; otherwise raises
    ValueError.
    \detail svg_path is out_dir/svg/frame_NNNNN.svg and png_path out_dir/frames/frame_NNNNN.png
    (NNNNN the frame index, five digits); rsvg_argv is ["rsvg-convert", "-w", W, "-h", H, "-o",
    png_path, svg_path]. encode reads out_dir/frames/frame_%05d.png at fps over a black colour
    source of the same size, overlays, writes yuv420p H.264 at crf 18 to
    out_dir/unbound_logo_anim.mp4, and overwrites (-y). All argv items are strings."""

def main(argv: list[str]) -> int:
    r"""\brief The CLI: --video, --stills or --frame as in the plan's usage; returns 0, 1 or 2."""
```

### Blast radius

- `tools/logo/logo_anim.py`, `make_logo_anim.py`: new scripts with no Bazel dependents. The tester's `py_test` is the only consumer.
- `src/unbound/world/BUILD.bazel`: one `exports_files`. `//src/unbound/world:team_palette` keeps its rule unchanged, so no C++ target rebuilds.
- `tools/logo/BUILD.bazel`: the tester's new `py_test`.
- Size: 2 new Python files (about 700–900 lines in total), 2 BUILD edits, 2 packages. Roughly 90–130 coder turns, most of them on the look (stills reviewed by the art critic).

### Derived data

None.
- `make_logo.py` and its four committed outputs are untouched, so `make_logo_check_test` stays green.
- No committed generated file in this part. Part 2 adds the animated SVG and its header.
- The video and stills land under `generated/`, which is gitignored.

## Acceptance criteria

- `python3 tools/logo/make_logo_anim.py --stills generated/logo_anim/stills` writes one PNG per `still_times()` entry, 1280x720 each.
- `python3 tools/logo/make_logo_anim.py --video generated/logo_anim` writes 721 PNG frames (11 s plus a 1000 ms hold at 60 fps) and `unbound_logo_anim.mp4`, 1920x1080 at 60 fps, 721 frames, about 12.02 s long (`ffprobe` reads it).
- `scene(DURATION_S)`: every letter at `final_pose`, opacity 1, draw 1; the shield's draw and opacity 1; every prop at opacity 0; `glow_rgb` equals `GLOW`.
- `frame_svg(DURATION_S, …)` carries, for each letter, the transform `pose_transform(final_pose(name))`, and `#8fd6a0` as the fill of every glowing rect.
- The faction colours come from `team_palette.hpp` through `faction_effect_rgb`. No hex literal of a faction colour appears in `tools/logo/`.
- Every filter in a frame SVG has `filterUnits="userSpaceOnUse"`.
- `make_logo_check_test` and `make_logo_test` are unchanged and pass.
- The tester's `//tools/logo:logo_anim_test` passes under `tools/run_tests.sh`.

## Test contract

The tester adds `tools/logo/logo_anim_test.py` and a `py_test` `logo_anim_test`:
- srcs `make_logo.py`, `logo_anim.py`, `make_logo_anim.py`, `logo_anim_test.py`;
- data `//src/unbound/world:team_palette.hpp`;
- `target_compatible_with = ["@platforms//os:linux"]`, `legacy_create_init = False`, as the existing logo tests.

Tolerances: positions 0.5 units unless stated, angles 0.5°. Sample `scene` every 10 ms where a test sweeps time.

- `beats()`:
  - ten names in the order above;
  - the first start is 0 and the last end is `DURATION_S`;
  - each start equals the previous end;
  - every beat has positive length.
- `beat(name)`: equals the entry in `beats()`. An unknown name raises KeyError.
- `view_box()`:
  - width / height = 16/9;
  - the static mark's view box (parse `make_logo.svg(False)`) lies inside it and is centred in it (within 0.01);
  - the shield's height (tip − top_left) + 20 equals `MARK_SHARE` × height (within 0.01).
- `final_pose`:
  - for every name in `LETTER_NAMES`, `make_logo.apply_transform` of the letter's `shield_layout` transform maps the letter-space point (0, 0) to the pose's (x, y), and the rotate matches;
  - an unknown name raises KeyError.
- `pose_transform`: the exact text format for a pose with mixed signs, using `make_logo.f()`.
- `trail_point`:
  - fraction 0 and 1 are the documented start and end points for each of u, n2, n1 and b (n2 starts at its upper foot);
  - fractions below 0 or above 1 clamp;
  - the point at 0.5 lies on the placed centre line (`glyph_points` within 0.5);
  - a passed pose maps the same letter-space point;
  - "o" or "U" raises KeyError.
- `scene(t)`, structure:
  - ids equal `ACTOR_IDS` at every t;
  - t < 0 equals t = 0, and t > `DURATION_S` equals t = `DURATION_S`;
  - two calls with the same t are equal;
  - every opacity and draw lies in [0, 1].
- `scene(t)`, letters, for every letter and its own beat `B` (o → `o`, u → `u`, n2 → `n2`, d → `d`, b → `b`, n1 → `n1`, U → `U`; b settles at the end of `reach`):
  - opacity 0 for every t < `B.start`;
  - at and after its settle time: `final_pose`, opacity 1, draw 1;
  - settle times strictly increase in the order o, u, n2, d, b, n1, U.
- `scene(t)`, per beat:
  - `o`:
    - disc-o's bounds lie wholly left of the view box at `s`;
    - at `s + 0.4d` its pose (x, y) is o's body centre (100, 232);
    - it has opacity 0 after `s + 0.4d + 0.05`.
    - letter-o has opacity 0 before `s + 0.4d`. After that, while visible, its body centre (letter-space (R, −R) under its pose) is (100, 232), its `sx` equals its `sy`, and its largest `sx` in the beat is at least 1.3.
    - flash-o is visible only within [`s + 0.4d`, `e`] and centred on (100, 232).
  - `u`:
    - the capsule's bounds lie wholly outside the view box at `s`;
    - letter-u's draw is non-decreasing over the beat, from 0 to 1;
    - while 0 < draw < 1, the capsule's (x, y) is within 1.0 of `trail_point("u", draw)`.
  - `n2`:
    - the capsule's (x, y) is continuous across the u/n2 boundary: no jump over 15 units between 10 ms samples anywhere in [`u.start + 0.1`, `n2.end`];
    - letter-n2's draw goes from 0 to 1, non-decreasing, and the capsule tracks `trail_point("n2", draw)` within 1.0;
    - the grapple has opacity > 0 only while n2's draw lies in the arch's share [15/77.12, 62.12/77.12]. While visible, its pose (x, y) is the capsule's (x, y) within 0.5, and the point `pose` maps (1, 0) to is the arch centre (158, 158.11) within 0.5;
    - at `e` the capsule's bounds lie wholly outside the view box.
  - `d`:
    - letter-d is visible from `s`, at rest with its bounds inside the view box and its xmin > shield right + 20, until `s + 0.3d`;
    - disc-d's bounds lie wholly outside the view box at `s`, and its (x, y) at `s + 0.3d` is d's body centre at that moment;
    - over [`s + 0.3d`, `e`], letter-d's `deg` changes by at least 360 in total (sum of 10 ms steps, each step taken as the smallest signed difference).
  - `b`:
    - the grenade's bounds lie wholly outside the view box at `s`;
    - the patch is visible from `s + 0.3d` and has opacity 0 at `reach.end`;
    - at the first moment letter-b is visible its bounds lie wholly above the view box (ymax < y0);
    - letter-b's draw is 94.25/131.75 (within 0.001) throughout `b` from its first visible moment.
  - `reach`:
    - letter-b's pose is final throughout;
    - its draw is non-decreasing from the circle share to 1;
    - the distance between b's stem tip (`trail_point("b", draw)`) and d's stem tip never falls below its value at `reach.end`.
  - `n1`:
    - wall-n1 is visible from `s`, with `sy` ≤ 0.4 and `skew` ≠ 0 at `s`, and opacity 0 at `e`;
    - letter-n1's pose equals wall-n1's whenever both are visible;
    - letter-n1's draw goes from 0 to 1, non-decreasing, and the capsule tracks `trail_point("n1", draw, pose)` with the current pose within 1.0;
    - the capsule's bounds lie wholly outside the view box at `s` and at `e`.
  - `U`:
    - letter-U's bounds lie wholly above the view box at `s`;
    - its x equals the final x throughout, and its y is non-decreasing over the beat;
    - its drop over [`s`, `s + d/4`] exceeds its drop over [`e − d/4`, `e`];
    - flame-0..4 have opacity > 0 only inside the beat, and are invisible at `e`;
    - while visible, each flame's pose points within 40° of straight down (`deg` within 90 ± 40), and the five `deg` values are pairwise distinct.
  - `shield`:
    - draw and opacity are 0 before `s`, non-decreasing over the beat, and 1 from `e`.
  - props: every prop's opacity is 0 from `shield.start` on.
- `glow_rgb`:
  - `GLOW` at 0, at `pulse.start` and at and after `pulse.end`;
  - at each `pulse_peaks()` time, exactly `faction_effect_rgb(<team_palette.hpp text>)[faction]`;
  - midway between two keys, the channel-wise rounded mean of the two keys (±1).
- `pulse_peaks()`: three entries in `FACTION_ORDER`, strictly increasing, all inside the pulse beat.
- `faction_effect_rgb`:
  - on the real header, three entries, pairwise distinct, each different from `GLOW`;
  - on a text with the colours reformatted over several lines, the same result;
  - on a text missing `case 2:`, ValueError.
- `actor_bounds`: for a letter at `final_pose` with draw 1, the `glyph_points` extent widened by `STROKE / 2` (within 0.6).
- `frame_svg`:
  - well-formed XML;
  - root `width`/`height` as passed, and `viewBox` from `view_box()`;
  - every id starts with "f-";
  - every `<filter>` has `filterUnits="userSpaceOnUse"`;
  - `background=None` gives no `f-bg`, and a colour gives `f-bg` first in the body;
  - at `DURATION_S`, each letter's mask holds a `<g>` whose transform is `pose_transform(final_pose(name))`, and there are no prop groups;
  - at `beat("o").start` there is no `f-letter-U` group;
  - at a time where letter-u's draw lies strictly between 0 and 1, its mask's paths carry `stroke-dasharray`.
- `still_times()`: sorted, unique, every beat's midpoint and end present.
- `frame_times`:
  - `frame_times(10, 0)` has 111 entries from 0 to 11.0;
  - `frame_times(60, 1000)` has 721;
  - fps 0 or a negative hold raises ValueError.
- `video_commands`:
  - one frame job per `frame_times` entry, with the documented paths and rsvg argv;
  - the encode argv contains the input pattern, `-framerate` = fps, `libx264`, `yuv420p` and the mp4 path, and all items are strings;
  - odd width, zero height or fps 0 raises ValueError.
- `main`: a bad flag returns 2. `--video` with `--dry-run` prints the commands and writes no PNG.
- Smoke scenario, skipped when `shutil.which` finds no `rsvg-convert` or `ffmpeg`: `main(["make_logo_anim.py", "--video", tmp, "--width", "320", "--height", "180", "--fps", "10", "--hold-ms", "0"])` returns 0. It leaves 111 PNG frames, the first fully transparent at its centre pixel and the last not, plus a non-empty `unbound_logo_anim.mp4`.
- Do not test:
  - beat lengths or fractions beyond the ones above;
  - prop sizes and stroke widths, easing shapes, flight curves, squash amounts, flame lengths;
  - the exact view-box numbers.
  These are tuning.

## Playtest steps

`P-VIS-11` Logo animation video. Run `python3 tools/logo/make_logo_anim.py --video generated/logo_anim` and play `generated/logo_anim/unbound_logo_anim.mp4` full screen at 1920x1080.

| beat | Correct | Wrong |
|---|---|---|
| o | A spinning disc hits dead centre and the o pops out as a ring with a brief overshoot. | The o appears without the hit. |
| u | The capsule visibly skis down into the bowl and up out of it, and the u is its glowing trail. | The trail lags or leads the capsule. |
| n (right) | One flight from the u: an arc over the right n, then in from the right. The grapple line snaps to the arch centre exactly while the capsule rounds it, and it leaves to the right. | A cut or teleport between u and n. |
| d | The d stands as a flag, the disc punts it, and it tumbles into place. | |
| b | The grenade lands, the rubber patch appears, and the b drops, squashes and trampolines into place. Then its stem reaches towards the d. | The stems touch. |
| n (left) | A faint wall leaning into the screen, the capsule riding it, then the wall folding flat into the logo. | |
| U | The U descends from the top on five flames and settles softly. | It overshoots upward. |
| end | The shield edge draws round, the black fills in, and the glow runs crimson → teal → yellow → green. The last second holds the static mark. | |

- Throughout, every element is in the logo's outline-and-glow style; nothing is solid-filled except the shield.
- Over-corrected:
  - motion so slow that a beat drags past about one second;
  - flames or flash so large that they cover other letters.
- Judge on sight whether each mechanic reads without explanation. Note the beats that need a second look.

## Sequencing

1. `src/unbound/world/BUILD.bazel`: add the `exports_files` entry. `bazel build //src/unbound/world:all` stays green.
2. `tools/logo/logo_anim.py`, data part:
   - constants, `Beat`, `Pose`, `Actor`;
   - `beats`, `beat`, `view_box`, `final_pose`, `pose_transform`, `trail_point`, `faction_effect_rgb`, `glow_rgb`, `pulse_peaks`;
   - `scene(t)` with every letter at its final pose and the props hidden.
   This is a runnable skeleton.
3. `frame_svg` and `actor_bounds`, then `tools/logo/make_logo_anim.py` with `--frame` and `--stills`. From here stills can be rendered.
4. The beats in order (o, u, n2, d, b, reach, n1, U, shield, pulse). Each beat is one commit, with stills re-rendered after each.
5. `frame_times`, `video_commands`, and `--video` with `--dry-run`. Render the full video once and note its run time in the commit message.

The plan runs in parallel with any plan that does not touch `tools/logo/` or `src/unbound/world/BUILD.bazel`. Part 2 waits for this one.

## Out of scope / follow-ups

- Part 2, `PLAN-logo-animation-page.md`:
  - the animated SVG (SMIL) generated from `scene(t)`;
  - `logo_anim_svg.hpp`;
  - the configure page's home mark replaced by the animation (replayed on each visit, click to skip, reduced motion shows the settled logo).
- The info page's home mark animated the same way.
- A word "Unbound" end card. The clip editor's titles can do this for now.
- A sound sting synced to the beats.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers. 721 = round(12 × 60) + 1; 111 = round(11 × 10) + 1; the circle share is 94.25 / 131.75; the arch share is [15, 62.12] / 77.12; the view box comes from `shield_geometry()`.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan, or from probes logo-anim-1/2.
- [x] The rendering premises carry probe results (logo-anim-1, logo-anim-2, BASE 040d190). Their sanity lines passed, except round 1's predicted image height (rsvg rounds 1187.08 up to 1188; it moved no number used here). Derived data: none.
- [x] P-VIS-11 is free; no issue IDs named; no scene shots; no "with tests" in coder steps.
- [x] No new C++ dependency edge.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants untouched (no sim code).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
