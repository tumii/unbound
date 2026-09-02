# Plan: scoreboard visual pass + per-mode scoring

Requested by the user after the 2026-08-09 playtest. **This plan is a stub on
purpose**: the layout half is specified below, the scoring half is not, and the
user will detail it with the agent that picks this up. Do not start building the
scoring model from this document alone — ask first.

Status of what exists today is in [STATUS.md](../STATUS.md) (accumulation, the
`k_stats` broadcast and the Tab overlay are all landed); the smaller
scoreboard leftovers stay in [ISSUES.md](../ISSUES.md).

## 1. Layout — LANDED 2026-08-09

Built as specified (see STATUS.md). The original specification is kept below
only where §2 still depends on it; everything else moved to STATUS.

The kept part: the totals row is **derived** by summing the block's own player
rows, never a parallel tally, and colours come from `render/visuals.hpp`'s
`teamColor` alone. Any §2 column must preserve both properties.

## 1b. Original layout specification (for reference while §2 is designed)

Today's overlay is one flat table of players. Wanted instead: **one table per
team**, laid out so the columns still line up across teams.

- Keep a **single large table** underneath, so every team's columns share one
  set of widths and nothing drifts out of alignment.
- Draw the **frame only around each team's block**, so they read as standalone
  tables despite sharing the grid.
- Each team's block, top to bottom:
  1. the **team name** as a single cell spanning the full row width,
  2. a **category header** row,
  3. one **row per player**,
  4. a **team total** row summing the individual stats above it.

Constraint from [GUIDELINES.md](../GUIDELINES.md): the totals row is derived, so it
must be summed from the same rows it sits under — never a second tally
maintained beside them. Team names and colours come from the existing single
palette (`render/visuals.hpp`'s `teamColor`), not a new table.

## 2. Per-mode columns and score — NEEDS THE USER

The categories are **not fixed**: they depend on the game mode. `ctf` wants
flags grabbed / returned / captured; other modes want their own. On top of the
per-category counters there is a **total score** that is also mode-dependent —
each mode (and potentially each role within a mode) rewards different actions,
so the total is a per-mode calculation over the counters, not a fixed formula.

Open, and to be settled **with the user** before any code:

1. What is the column set per mode, for the modes that matter at v0?
2. How is the total computed per mode — a weight per counter, or something
   with more structure (roles, objectives, streaks)?
3. Does the score live server-side as authoritative state (like `m_stats`
   today), or is it derived client-side from counters the server broadcasts?
   The server owning it is the default given every other scoring rule is
   server-authoritative.
4. Do the per-mode columns need a wire change (`ScoreEntryData`/`PlayerScore`
   are fixed-shape today), or can a mode's counters ride the existing fields?

Only question 3 has an obvious default; the rest are genuinely the user's call.

### What building §1 revealed — read before answering the above

- **Not every column should sum — DECIDED for the first case** (user,
  2026-08-10): a team's **top speed is the MAX of its players' top speeds, not
  the sum**. The layout currently sums it literally, as §1 specified, which is
  right for kills/deaths/damage and meaningless here.
  Generalising the user's call: a column must carry **how it aggregates** — sum,
  max, average, or nothing — as a property of the column, not a rule applied
  uniformly to the row. Known assignments so far:
  | column | aggregate |
  |---|---|
  | kills, deaths, damage dealt, damage taken | sum |
  | top speed | **max** |
  | (mode-specific, e.g. ctf flags) | to be decided with the column |
  This is small enough to build ahead of the rest of §2 — it needs no wire
  change and no scoring model, only an aggregate tag per column and a totals
  pass that honours it.
- **Question 4 is answered: yes, it needs a wire/shape change.** `ScoreRow`
  (`render_api/view_state.hpp`) is a fixed six-field struct — name, team,
  kills, deaths, damage dealt, damage taken, top speed. There is no room for a
  mode-specific counter without extending it, so per-mode columns cannot be
  added behind the existing shape.
