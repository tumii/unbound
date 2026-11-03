# PLAN-flag-events-2-wording: the log and feed say grabbed, picked up, threw and returned, the host included

Status: ready (after PLAN-flag-events-1-origin merges)
Pair: low (two header-only UI functions change their text per the `detail` byte part 1 defines; every line is given literally; no sim, wire or threading change)
Backlog source: docs/backlog/open-decisions-review.md, item 26-09-20-21 (a), developer's wording request (planning session): "a field pickup shall not read grab, but 'picked up'; … if a flag is thrown, not dropped, let it say 'threw'". Part 2 of three; see `PLAN-flag-events-1-origin.md`.
Concept sources: as part 1.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The event log and the flag feed read what happened:
- "grabbed" from the stand, "picked up" from the ground, "caught" in the air;
- "threw" for a throw;
- "returned" by a player or by the timer, "intercepted" for the own flag taken in the air.

The host's own drops, throws and returns show with its name instead of vanishing or reading as a timed return.

## Scope

- In:
  - `ui/event_log.hpp` `eventLogLineFor`: the `k_flag_taken`, `k_flag_returned` and `k_flag_dropped` cases.
  - `ui/flag_announcement.hpp` `flagAnnouncementFor`: the taken and returned cases.
  - Closes issue 26-09-20-21: (a) is done here, and (b) was decided in the open-decisions review (runway).
- Out:
  - Producing detail 2: the catching plan, part 3. This plan only words it, so the client is ready when catches start.
  - Sounds: `app/sound_feed.cpp` maps kinds, not details, and stays.
  - Centre banners (flags have none).
  - Any other subject-0 reader (the follow-up issue from part 1).

## Current state

- `src/unbound/ui/event_log.hpp` (`//src/unbound/ui:event_log`, 15 dependents):
  - `k_flag_taken`: "[subject] grabbed the " + tinted "flag" + " with {speed} {unit}".
  - `k_flag_returned`/`k_flag_captured`: "[subject] returned/captured the [flag]". With `subject_agent == 0` it reads "the [flag] returned" (no name).
  - `k_flag_dropped`: "[subject] dropped the [flag]" (detail 0) or "[subject] threw the [flag]" (detail 1); `nullopt` when `subject_agent == 0`.
  - Tones via `detail::flagTone`.
- `src/unbound/ui/flag_announcement.hpp` (`//src/unbound/ui:flag_announcement`, 12 dependents):
  - taken "the [flag] was taken by <name>";
  - returned "the [flag] was returned by <name>", or "the [flag] was returned" when `subject_agent == 0`;
  - captured "the [flag] was captured by <name>".
- After part 1: `k_flag_taken` detail 0 = from the stand, 1 = from the ground. `k_flag_returned` detail 1 = by the timer (subject 0, meaningless), 0 = by the subject (any id, 0 = the host's ego). `k_flag_dropped` arrives for every subject, 0 included (`unbound/game/match_event.hpp`).
- Issue `docs/issues/low-26-09-20-21-flag-interaction-decisions.md` links `src/unbound/physics/flag_step.hpp:168` `/// \todo ISSUE 26-09-20-21 …`.

## Design

Both functions are pure and header-only; only their text rules change. Tones and segment structure are unchanged. No new target or dependency.

### Public API sketch

`src/unbound/ui/event_log.hpp`, the three flag bullets of `eventLogLineFor`'s Doxygen become:

```cpp
///   - k_flag_taken: "[subject] grabbed the " (detail 0, from the stand), "[subject] picked up
///     the " (detail 1, from the ground) or "[subject] caught the " (detail 2, in the air), then
///     tinted "flag" + " with {speed} {unit}", speed via render::speedInUnit(event.value,
///     speed_unit) rounded to the nearest integer; any other detail reads as 0. Tone as
///     detail::flagTone.
///   - k_flag_returned: "[subject] returned the " + tinted "flag" when detail == 0 and
///     "[subject] intercepted the " + tinted "flag" when detail == 2, for every subject id (0 is
///     the host's ego); "the " + tinted "flag" + " returned" when detail == 1 (the return timer),
///     no name segment; any other detail reads as 0. k_flag_captured: "[subject] captured the " +
///     tinted "flag" for every subject id.
///   - k_flag_dropped: "[subject] dropped the " + tinted "flag" (detail == 0) or "[subject] threw
///     the " + tinted "flag" (detail == 1), for every subject id. Tone as detail::flagTone.
```

`src/unbound/ui/flag_announcement.hpp`, `flagAnnouncementFor`'s Doxygen sentence on the text becomes:

```cpp
///   taken "the [flag] was taken by <name>" (detail 0), "the [flag] was picked up by <name>"
///   (detail 1) or "the [flag] was caught by <name>" (detail 2; any other detail reads as 0);
///   returned "the [flag] was returned by <name>" when detail == 0 and "the [flag] was
///   intercepted by <name>" when detail == 2, for every subject id (any other detail but 1 reads
///   as 0), or "the [flag] was returned" when detail == 1 (the timer; no name segment); captured
///   "the [flag] was captured by <name>". Taken, captured and every non-timer return carry the
///   name segment.
```

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `src/unbound/ui/event_log.hpp` | `//src/unbound/ui:event_log` | 15 |
| `src/unbound/ui/flag_announcement.hpp` | `//src/unbound/ui:flag_announcement` | 12 |
| `src/unbound/physics/flag_step.hpp` (link only) | `//src/unbound/physics:sim` | 182 |

Size: 3 files, one module plus one link line, about 15 coder turns.

### Derived data

None. Tests that pin "nullopt for a subject-0 drop" or "subject 0 = timed return" are rewritten to the detail rule.

## Acceptance criteria

1. Every combination of kind (taken, returned, dropped) × detail (0, 1, 2 where the kind defines it) × subject (0, non-0) produces the line and segments above, for each viewer tone class (own team, enemy team, no numbered team).
2. `rg -n 'ISSUE 26-09-20-21' src` is empty and the issue file is deleted.
3. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

`eventLogLineFor`:
- `k_flag_taken`: detail 0 -> "grabbed"; detail 1 -> "picked up"; detail 2 -> "caught"; detail 7 -> as 0. Speed text as before.
- `k_flag_returned`: detail 0 with subject 0 -> a name segment for agent 0 plus "returned the"; detail 0 with subject 5 -> the same with 5; detail 2 -> "intercepted the" with the name; detail 1 -> "the [flag] returned", no name segment; detail 7 -> as 0.
- `k_flag_dropped`: detail 0 and 1, subject 0 and non-0 -> a line every time, "dropped" and "threw".
- Tones unchanged per viewer class.

`flagAnnouncementFor`: taken detail 0/1/2, returned detail 0 (subject 0 and non-0), 1 and 2, captured. Assert the concatenated text and whether a name segment is present.

Smoke: none beyond these pure functions; part 1's smoke covers the server side.

Do not test: colours, the speed unit conversion (`render::speedInUnit` has its own tests).

## Playtest steps

- CTF as host: `./play --host` plus one `./play --connect 127.0.0.1`, `game_mode = ctf`, map `drop`. As the host:
  - Grab the enemy flag from its stand: "<you> grabbed the flag with …".
  - Throw it: "<you> threw the flag".
  - Pick it up from the ground: "<you> picked up the flag with …".
  - Let the joiner shock you while carrying (or drop it by overcharge): "<you> dropped the flag".
  - Return your own dropped flag: "<you> returned the flag", and your scoreboard returns column counts it.
  - Leave a dropped flag until its timer returns it: "the flag returned".
  - Check the same lines on the joiner's screen, at 1280x720 and 1920x1080.
  - Wrong: no line for your own drop or throw, a timed-return line for your own return, "grabbed" for a pickup from the ground.

## Sequencing

1. `event_log.hpp` and `flag_announcement.hpp` (text and Doxygen); remove the `\todo ISSUE 26-09-20-21` line in `physics/flag_step.hpp` and delete the issue file. Commit.

After `PLAN-flag-events-1-origin` merges (it defines the details). Disjoint from every other ready plan.

## Out of scope / follow-ups

- Catching itself: `PLAN-flag-events-3-catch.md`. The longest-pass highlight: part 4 (runway).

## Open questions

(none)

## Ready checklist (planner)

- [x] Both changed functions keep `\brief`; the text rules are complete per input class.
- [x] No numbers beyond the documented detail values.
- [x] Every "Current state" claim cited from the headers read for this plan.
- [x] No dependency change.
- [x] Blast radius filled in; 3 files.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
