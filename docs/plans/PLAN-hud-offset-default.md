# PLAN-hud-offset-default: a HUD line without `offset=` sits on its anchor

Status: ready
Pair: low
Backlog source: docs/backlog/bugreports.md, line 5: "HUD: value without offset does not render (tried the fps top right corner without offsets, does not render, with 0 0, does render)"
Concept sources: none (HUD grammar; `guidance/unbound - hud.csv` does not speak of the line syntax)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A HUD element line such as `type=fps anchor=top-right` draws at its anchor. Today the parser rejects every line without `offset=`, the element is dropped, and the player sees nothing where a default of 0,0 is the obvious reading.

## Scope

- In: `parseHudElement` treats `offset=` as optional with the default 0,0, for HUD lines and crosshair-file lines alike (they share the parser).
- In: the browser panel's HUD preview keeps dragging an element whose line has no `offset=` token (it inserts the token).
- Out: `anchor=` stays required. `serializeHudElement` still always writes `offset=` (so `configs/default.hud.cfg` and the fit's fixed point do not change). No change to `resolveHudRect`, to the fit, or to `docs/backlog/update-hud.md`'s layout work.

## Current state

- `src/unbound/render/hud_layout.cpp:397` declares `seen_offset`, `:441-445` parses the token, `:614` returns `HudParseError{line_index, "missing required key: offset"}` when it is absent. `HudElement::offset_x`/`offset_y` default to `0.0f` (`hud_layout.hpp:109-110`).
- `src/unbound/render/hud_layout.hpp:180-181` (Doxygen of `parseHudElement`): "The first token must be `type=<type>`; `anchor=<ref>` and `offset=<dx>,<dy>` are required on every line".
- `serializeHudElement` (`hud_layout.cpp:676`) always emits ` offset=<x>,<y>`; its Doxygen promises `parseHudElement(serializeHudElement(e)) == e`.
- A line that fails to parse contributes an error and no element (`parseHudLayout`), which is why the fps readout vanished.
- `src/unbound/serve/config_page/config_page.html`: the preview already reads a missing offset as 0,0 (`(tokens.offset || '0,0')` at lines 401, 594, 833, 1171), but the drag handler (line 847-848) rewrites the line with `.replace(/offset=[^\s]+/, ...)`, which does nothing when the token is absent.
- `src/unbound/render/hud_layout_test.cc` has no case for the missing-offset error (`grep "required key"` lists size, stat, file, group, team only).
- No issue file covers this.

## Design

- Modules: `render` (`hud_layout.hpp` Doxygen, `hud_layout.cpp`) and `serve` (`config_page.html`). No new file, no new dependency edge, no config key.
- `hud_layout.cpp`: delete `seen_offset` (declaration, the assignment at the token and the check at line 614). A given `offset=` is parsed and validated as today.
- `config_page.html`, drag handler: when the element's line holds no `offset=` token, insert ` offset=<x>,<y>` directly after its `anchor=<ref>` token; otherwise replace as today. Use one small helper next to the handler:

```js
// The line with its offset token set to x,y: replaced where present, else inserted after anchor=.
function withHudOffset(line, x, y) {
  const token = 'offset=' + x + ',' + y;
  if (/(^|\s)offset=/.test(line)) return line.replace(/offset=[^\s]+/, token);
  return line.replace(/(anchor=[^\s]+)/, '$1 ' + token);
}
```

### Public API sketch

`src/unbound/render/hud_layout.hpp`, Doxygen of `parseHudElement`: replace the sentence quoted in "Current state" by

```cpp
///   is an error). The first token must be `type=<type>`; `anchor=<ref>` is required on every
///   line; `offset=<dx>,<dy>` is optional and defaults to `0,0` (the element's pivot sits on its
///   anchor's screen reference); every other generic token (...
```

The rest of the comment, the signature and the error for a malformed value ("offset must be two comma-separated numbers") are unchanged.

### Blast radius

- `src/unbound/render/hud_layout.hpp` -> `//src/unbound/render:hud_layout`: 201 dependent targets (`bazel query 'rdeps(//..., //src/unbound/render:hud_layout)' | wc -l`). The header edit is comment-only and is step 1 on its own; it still rebuilds those targets once.
- `config_page.html` is embedded by `//src/unbound/serve` (`:config_page_html.hpp`); only `serve` and the binaries relink.
- Expected size: 3 files, 2 modules, about 15 coder turns.

### Derived data

- `configs/default.hud.cfg` and `defaultHudLines()`: unchanged (every line carries `offset=`; the serializer still writes it). Checked against `config/default_config_files_test`'s premise: no descriptor or default changes.
- Personal `*.hud.cfg` and `*.crosshair.cfg` files: lines that were rejected for a missing offset now draw. Intended.
- No snapshot, hash, map or layout table is touched.

## Acceptance criteria

- `parseHudElement("type=fps anchor=top-right", 0)` returns a `HudElement` with `offset_x == 0` and `offset_y == 0`.
- For every `HudElementType`, a line that parses with `offset=0,0` parses to an equal `HudElement` with the `offset=0,0` token removed.
- `parseHudElement("type=fps offset=4,4", 0)` still returns the error "missing required key: anchor".
- `parseHudElement("type=fps anchor=top-right offset=4", 0)` still returns the error "offset must be two comma-separated numbers".
- `serializeHudElement` output is unchanged for every element (it still contains ` offset=`).
- `configs/default.hud.cfg` is unchanged in the diff.
- `config_page.html` contains `withHudOffset` and the drag handler calls it.

## Test contract

`parseHudElement`:
- Classes: offset given and well-formed; offset given and malformed; offset absent.
- Absent: the element equals the one parsed from the same line with `offset=0,0`, for at least one type of each family (a content-sized type such as `fps` or `text`, a sized type such as `panel` or `bar`, `crosshair`, a crosshair-file `line`).
- Malformed (`offset=4`, `offset=a,b`, `offset=1,2,3`): the documented error, unchanged.
- `anchor=` absent: "missing required key: anchor", with and without an offset.
- Round trip: `parseHudElement(serializeHudElement(e)) == e` for an element parsed from an offset-less line.
- Smoke: `parseHudLayout` over 64 lines of which one is `type=fps name=fps anchor=top-right` yields that element and no error for its line; `resolveHudRect` of it at 1280x720 and at 1920x1080 with a content size `w x h` has its top-right corner at (`viewport_w`, 0).
- Do not test: the page's JavaScript; the pixel values of the shipped layout.

## Playtest steps

P-HUD-42, at 1280x720 and 1920x1080:
1. In the personal `*.hud.cfg` set the fps line to `type=fps name=fps anchor=top-right` (no offset), start `./play`. Correct: the fps readout sits in the top-right corner, flush with both edges. Wrong: no readout.
2. `./play --configure`, HUD tab, same line: drag the fps box in the preview. Correct: the box follows and the line gains `offset=<x>,<y>` after `anchor=top-right`. Wrong: the box snaps back or the line does not change.

## Sequencing

1. `hud_layout.hpp`: the Doxygen sentence (comment-only; builds on its own).
2. `hud_layout.cpp`: remove `seen_offset` and its check; `bazel test //src/unbound/render:hud_layout_test`.
3. `config_page.html`: `withHudOffset` and its call in the drag handler; `bazel build //src/unbound/serve/...`.

Can run in parallel with every open plan that does not edit `hud_layout.hpp`, `hud_layout.cpp` or `config_page.html` (`PLAN-configure-page` and `PLAN-config-bool-fields` edit the page: land after them or let the orchestrator order the merge).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (comment change only; the existing `\brief` stays).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none in this plan.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (not touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
