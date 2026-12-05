# PLAN-replay-highlights-scan: find a replay's highlights (midairs, captures, multi-kills, long passes)

Status: ready
Pair: normal
Backlog source: developer, while watching the 12-02 replays (not in a backlog file): "replay does not show the end score screen, shouldn' that be re-creatable? would help to find the highlights... => even better: give the highlights (longest midair etc.) marker on the timeline in the replay, so we can find good plays easier." Follow-up decisions:
- the marker kinds are "Midairs, caps, multi-kills, long passes";
- "Do a further probe to refine the parameters, then use the candidate markers if we are still under the mark";
- for the video, "extract all the midair candidates and take the most impressive ones (distance + relative movement speed score)".

Concept sources: none (tooling). Probes `generated/probe/replay-highlights-{1,2,3,4}/` (BASE `1b304de`, round 4 `cdc9c94`, a plans-only commit on top).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A replay file does not record damage events, so only midair kills are known exactly (from the kill feed); midair hits that do not kill have to be rebuilt.
This plan adds a scanner, `replay::findHighlights`, that lists a replay's highlights from what the file records:
- exact midair kills, captures, multi-kills and long passes;
- rebuilt midair hits marked as candidates;
- the scanner also scores midairs.

`replay_info --highlights FILE` prints that list. The advent video plans pick their midair clips from it, and `PLAN-replay-timeline-markers` draws it on the replay timeline.
This is part 1 of 2: the scanner and its CLI here; the timeline markers and jump keys follow in `PLAN-replay-timeline-markers`.

## Scope

- In:
  - new `src/unbound/replay/highlights.hpp/.cpp` (target `//src/unbound/replay:highlights`) with `Highlight`, `findHighlights`, `capsuleGapMm`, `midairScore` and `formatHighlightLine`;
  - `replay_info --highlights FILE`;
  - the dependency rule `replay -> game`.
- Out:
  - drawing markers and jump keys (part 2);
  - rebuilding the end-of-match summary or its awards (follow-up);
  - recording damage events into replays (a format change; follow-up);
  - any change to recording or playback.

## Current state

- What a replay records (`src/unbound/replay/stream_memory.cpp` `isRecordedMessage`):
  - `k_match_event`, `k_game_events`, `k_match_summary`, `k_chat_line` and `k_agent_loadouts`, plus the convergent types;
  - `k_hit_confirm` in client files only.
  - Damage events are not recorded.
- `ReplayReader` (`replay/reader.hpp`, target `:playback`):
  - `worldAt(t)` (interpolated, clamped to [start, end]), `oneShotsBetween(from, to)` (non-convergent messages, file order) and `viewerAt(t)`;
  - every time is recording ns (`Record::time`, "never the world tick").
- `NetGameEvent` (`net/game_events.hpp`, target `//src/unbound/net:game_events`):
  - `k_fire` carries tick, owner, projectile_id, weapon and muzzle `position`;
  - `k_explosion` and `k_despawn` carry tick, owner, projectile_id, weapon and `position`;
  - `decodeGameEvents(datagram)`.
- `MatchEventData` (`unbound/game/match_event.hpp`, target `//unbound/game:match_event`):
  - `k_kill`: subject = victim, other = killer (equal on a suicide), `value == k_kill_value_midair` for a midair, `distance_mm` muzzle to victim;
  - `k_flag_captured`: subject = capper;
  - `k_flag_taken` with `detail == 2`: caught in the air, `distance_mm` from the throw point, `winner_team` = the flag's own team;
  - `decodeMatchEvent` in `net/messages.hpp`.
- Midair rule: `weapon::countsMidair(weapon)` (`unbound/common/weapon/weapons.hpp:815`); airborne = `!grounded && !skiing && !ski_locked` (`physics/midair.hpp` `isAirborne`; `physics` is not a replay dep, so the scanner restates the three-flag test).
- Recording time vs world tick: not a constant offset.
  - In the rabbit replay, world tick − recording time jumps at 1 s and freezes from 714 s on (probe 2, 75 OFFSET_JUMP lines).
  - A round's event tick therefore maps to recording time by the offset taken at its own message's recording time: `rec = tick − (worldAt(msg_time).tick − msg_time)`. This passed every sanity line in probes 2–4.
- `replay_info` (`replay/replay_info_main.cpp`, target `:replay_info`, deps `:summary`): `replay_info FILE` prints `formatSummary`; any other argument count gives usage and exit 2.
- `scripts/dependency_rules.txt`: `replay -> sync|net|kinematics|state`; no `replay -> game`.

## Probe results (the rebuilt midair rule)

Five client-low replays of 12-02: rabbit, arx_novena_ta, and three ubd_drop files. They were checked against the 15 recorded midair kills (with distance) and the 68 recorded midair hit confirms (the recorder's own).

Round 3 swept these parameters:
- candidate radius 200–5000 mm;
- airborne test at the hit, before it, either, or both;
- damage evidence required or not;
- first end event per round, or explosion preferred.

The bar was ≥ 90 % kills, ≥ 90 % confirms and ≤ 10 % unconfirmed. No combination reaches it.

The best is a radius of 700 mm, airborne at the hit, no evidence: kills 11/15 (73 %), confirms 57/68 (84 %), unconfirmed 8/66 (12 %).
- Damage evidence drops kills to 5/15, because the public agent form rarely shows the drop.
- Explosion-preferred changes nothing.

Following the developer's decision, these rebuilt hits become **candidates** next to the exact kill-feed midairs.
Source: `generated/probe/replay-highlights-3/output.txt`, COMBO line `gate=700 air=at evid=0 prefer_expl=0`; round 4 re-confirms it (`generated/probe/replay-highlights-4/`).

## Design

New target `//src/unbound/replay:highlights` (`highlights.hpp`, `highlights.cpp`), deps:
- `:playback`;
- `//src/unbound/net:game_events`, `//src/unbound/net:messages`;
- `//unbound/common:suit`, `//unbound/common:units`, `//unbound/common:weapon`;
- `//unbound/game:match_event`;
- `//unbound/state:world`.

New dependency rule line in `scripts/dependency_rules.txt`, under the replay block: `replay -> game`, with the comment "`replay:highlights` reads the match-event taxonomy (`//unbound/game:match_event`) of the recorded kill feed."

Constants (engineering choices, in `highlights.hpp`):
- `k_midair_candidate_radius_mm = 700.0` (probe 3's best);
- `k_multi_kill_window_ns = 5'000'000'000` (5 s between consecutive kills of one chain);
- `k_long_pass_min_mm = 20'000` (20 m, the developer's midair bar);
- `k_midair_kill_match_before_ns = 1'500'000'000` and `k_midair_kill_match_after_ns = 200'000'000` (the probes' window: a candidate within [kill − 1.5 s, kill + 0.2 s]);
- `k_midair_kill_match_mm = 1000` (the same candidate when its distance is within 1 m of the kill's);
- `k_midair_speed_weight = 0.5` (score metres per m/s of relative speed).

The scan (`findHighlights`):
1. Collect, in file order, every one-shot message of the whole file:
   - each `k_game_events` batch: fires by projectile id; ends, meaning the first `k_explosion` or `k_despawn` per projectile id;
   - each `k_match_event`.
   - A datagram that does not decode is skipped.
2. Map every event tick to recording time with the local offset of its message (Current state).
3. **Midair candidates.** For each end whose weapon `countsMidair` and whose fire was collected, at T = mapped end time:
   - world W = `worldAt(T)`; the shooter's team from W, else from `worldAt(T − 60 ms)`, else 0;
   - the hostile agent of W (not the shooter; hostile = either team 0 or the teams differ) with the smallest `capsuleGapMm` to the end position;
   - kept when that gap ≤ `k_midair_candidate_radius_mm` and the target is airborne in W.
   - Fields:
     - time = T, start = the mapped fire time;
     - subject = shooter, other = target;
     - distance = |end position − fire position| (mm, rounded);
     - relative speed = |v_target − v_shooter| in m/s from W (0 when the shooter is not in W);
     - `exact = false`.
4. **Midair kills.** Each `k_kill` with `value == k_kill_value_midair` and killer ≠ victim:
   - time = message time; subject = killer (`other_agent`), other = victim; distance = `distance_mm`; `exact = true`.
   - When a candidate of step 3 has the same subject and other, a time in [time − 1.5 s, time + 0.2 s] and a distance within 1000 mm of `distance_mm` (if `distance_mm` > 0), the kill takes that candidate's start and relative speed, and the candidate is removed (one marker per hit).
   - Otherwise start = max(reader start, time − 2 s), and the relative speed comes from `worldAt(time − 100 ms)` when both agents are in it, else 0.
5. **Captures.** Each `k_flag_captured`: time = start = message time, subject = capper, `exact = true`.
6. **Multi-kills.** Over the `k_kill` events with killer ≠ victim, in file order, per killer:
   - a chain is a maximal run of kills, each within `k_multi_kill_window_ns` of the previous one;
   - a chain of n ≥ 2 kills is one highlight: time = the last kill's message time, start = the first's, subject = killer, count = n, `exact = true`.
7. **Long passes.** Each `k_flag_taken` with `detail == 2`, `distance_mm ≥ k_long_pass_min_mm`, whose catcher (subject) is, in `worldAt(time)`, on a team other than the flag's (`winner_team`) or on team 0:
   - time = start = message time, subject = catcher, distance = `distance_mm`, `exact = true`.
   - A catcher on the flag's own team is an interception, not a pass.
8. **Score.** For the two midair kinds, `midairScore(distance_mm, rel_mps)` = distance_mm / 1000 + `k_midair_speed_weight` × rel_mps; other kinds score 0.
9. **Order.** By time, then by kind in enum order.

`replay_info --highlights FILE`:
- prints `formatHighlightLine(h)` for each highlight in order, one per line;
- exit codes as today (1 on an unreadable or invalid file, `replay_info: <file>: <reason>`);
- usage becomes `usage: replay_info [--highlights] FILE`, printed with exit 2 for any other argument shape.
- `replay_info FILE` is unchanged.

Run time: probe 3 scanned all five files in under 1 s.

### Public API sketch

```cpp
// src/unbound/replay/highlights.hpp
namespace unbound::replay {

/// \brief Rebuilt midair: the largest gap (mm) between a round's end position and the
///   target's capsule surface (engineering, probe replay-highlights-3).
inline constexpr double k_midair_candidate_radius_mm = 700.0;
/// \brief Most time between two consecutive kills of one multi-kill chain.
inline constexpr std::int64_t k_multi_kill_window_ns = 5'000'000'000;
/// \brief Shortest flag catch that counts as a long pass, mm.
inline constexpr std::int32_t k_long_pass_min_mm = 20'000;
/// \brief A midair kill absorbs a candidate of the same shooter and target that lies within
///   [kill time - before, kill time + after] and within this distance difference.
inline constexpr std::int64_t k_midair_kill_match_before_ns = 1'500'000'000;
inline constexpr std::int64_t k_midair_kill_match_after_ns = 200'000'000;
inline constexpr std::int32_t k_midair_kill_match_mm = 1000;
/// \brief Score metres added per m/s of relative speed between target and shooter.
inline constexpr double k_midair_speed_weight = 0.5;

/// \brief What a highlight marks.
enum class HighlightKind : std::uint8_t {
    k_midair_kill,       ///< a midair kill from the kill feed (exact)
    k_midair_candidate,  ///< a rebuilt midair hit that did not kill (approximate)
    k_capture,           ///< a flag capture (exact)
    k_multi_kill,        ///< two or more kills by one agent, each within the window (exact)
    k_long_pass,         ///< a flag caught in the air from a throw >= k_long_pass_min_mm (exact)
};

/// \brief One highlight. Times are recording ns (the ReplayReader's clock, the clock of
///   camera tracks and --capture-from).
struct Highlight {
    HighlightKind kind = HighlightKind::k_capture;
    NanosecondI64 time{};   ///< the moment: hit, kill, capture, last kill, catch
    NanosecondI64 start{};  ///< where watching starts: the fire (midairs), first kill, else time
    std::uint64_t subject = 0;  ///< shooter, killer, capper or catcher
    std::uint64_t other = 0;    ///< target or victim (midairs), else 0
    std::int32_t distance_mm = 0;  ///< midairs and long passes, else 0
    std::int32_t count = 1;        ///< kills in a multi-kill, else 1
    double relative_speed_mps = 0.0;  ///< midairs: |v_target - v_shooter| at the hit, else 0
    double score = 0.0;               ///< midairs: midairScore, else 0
    bool exact = true;                ///< false only for k_midair_candidate
    bool operator==(Highlight const&) const = default;
};

/// \brief The gap from `point_mm` to `agent`'s capsule surface, mm: the distance to the
///   segment from feet + radius to feet + height - radius (vertical, at the feet's x, y) minus
///   the suit's radius (`suit::describe(agent.spawn.suit_type)`); negative inside. Pure.
[[nodiscard]] double capsuleGapMm(PlayerState const& agent, Vec3d const& point_mm);

/// \brief distance_mm / 1000 + k_midair_speed_weight * relative_speed_mps. Pure.
[[nodiscard]] double midairScore(std::int32_t distance_mm, double relative_speed_mps);

/// \brief Every highlight of the replay `reader` holds, ordered by time, then kind.
/// \pre reader.hasWorld().
/// \detail Reads every one-shot message of the file once (`oneShotsBetween` over the whole
///   file); a datagram that fails to decode is skipped. A round's event tick maps to recording
///   time as tick - (worldAt(m).tick - m), m = its message's recording time. Kinds:
///   - k_midair_candidate: per projectile id the first k_explosion/k_despawn whose weapon
///     `weapon::countsMidair` and whose k_fire is in the file; the hostile agent (not the
///     shooter; team 0 on either side or different teams) of worldAt(T) nearest by
///     capsuleGapMm to the end position, kept when the gap <= k_midair_candidate_radius_mm
///     and that agent has none of grounded, skiing, ski_locked in worldAt(T); time T, start the
///     mapped fire tick, distance |end - muzzle|, relative speed from worldAt(T), exact false.
///   - k_midair_kill: each k_kill with value k_kill_value_midair and other_agent !=
///     subject_agent; time the message's; subject the killer, other the victim, distance
///     distance_mm; a candidate of the same pair within [time - k_midair_kill_match_before_ns,
///     time + k_midair_kill_match_after_ns] whose distance differs by <= k_midair_kill_match_mm
///     (any distance when distance_mm is 0) is removed and gives its start and relative speed;
///     else start = max(reader.start(), time - 2 s) and relative speed from worldAt(time - 100 ms)
///     (0 when either agent is missing).
///   - k_capture: each k_flag_captured; time = start = the message's; subject the capper.
///   - k_multi_kill: per killer (kills with other_agent != subject_agent, in file order),
///     each maximal chain whose consecutive kills are <= k_multi_kill_window_ns apart, with
///     n >= 2 kills: time the last kill's, start the first's, count n.
///   - k_long_pass: each k_flag_taken with detail 2 and distance_mm >= k_long_pass_min_mm
///     whose catcher in worldAt(time) is on team 0 or a team other than winner_team (a catcher
///     absent from that world is skipped); time = start = the message's.
///   Score: midairScore for both midair kinds, 0 otherwise. A file without such messages
///   gives an empty list.
[[nodiscard]] std::vector<Highlight> findHighlights(ReplayReader& reader);

/// \brief The kind's token: "midair_kill", "midair_candidate", "capture", "multi_kill",
///   "long_pass". Pure.
[[nodiscard]] std::string_view highlightKindToken(HighlightKind kind);

/// \brief One `replay_info --highlights` line, no trailing newline:
///   "highlight kind=<token> time_ms=<t> start_ms=<s> subject=<id> other=<id>
///   distance_mm=<d> count=<n> rel_mps=<r> score=<x> exact=<yes|no>", one space between
///   fields; t and s are recording ms (ns / 1'000'000, truncated toward zero); r and x with one
///   decimal (printf "%.1f"). Pure.
[[nodiscard]] std::string formatHighlightLine(Highlight const& highlight);

}  // namespace unbound::replay
```

### Blast radius

- New `highlights.hpp`: new target, rdeps 1 (`:replay_info`) plus its test.
- `replay_info_main.cpp` (binary only).
- `src/unbound/replay/BUILD.bazel`: new library and test; `:replay_info` gains `:highlights`.
- `scripts/dependency_rules.txt`: one edge.
- No shared header changes.
- Files: 5 (2 new); 1 module (replay) plus the rules file. About 70 coder turns.

### Derived data

None: no format, wire or state change. `docs/MAP.md` replay line gains `highlights.hpp` and `docs/status/network.md` the CLI; both are the orchestrator's on merge.

## Acceptance criteria

- `findHighlights` follows its Doxygen per kind (pinned by `//src/unbound/replay:highlights_test` on synthetic replays).
- `bazel run //src/unbound/replay:replay_info -- --highlights $PWD/replays/20261202-211148-ubd_drop-client-low.ubreplay` prints exactly 5 `kind=midair_kill` lines.
  - Their `distance_mm` values are those probe 3 printed for that file's kills: 89924, 48136, 21511, 26583, 14501.
  - All 5 matched a candidate within 1000 mm in probes 2–4 (per-file `[5/5 ...]`), so each carries a `start_ms` that is a fire time: below `time_ms` by less than 2000 ms, not the 2 s fallback.
- The same command on the rabbit replay prints `kind=midair_candidate` lines at `time_ms` 504520 and 520450 (±60), with `distance_mm` 41638 and 46836 (±100) (probe 3 CAND20, passing the 700 mm rule).
- `replay_info FILE` output is byte-identical to before (the existing `//src/unbound/replay:summary_test` and a manual diff on one file).
- `scripts/dependency-graph.sh --check` passes with the new edge.

## Test contract

- `capsuleGapMm`:
  - classes: a point on the axis above the head (gap = distance above head top), level with the mid-segment off to the side (gap = horizontal distance − radius), below the feet, inside (negative);
  - boundaries: a point exactly radius away from the segment gives 0 (± 1e-9).
  - For each suit, the values derive from `suit::describe` (relations, not literals).
- `midairScore`: (0, 0) → 0; monotone in each argument; (d, 0) = d / 1000.
- `findHighlights` on synthetic replays built in the test (records `k_world_key` from `serializeWorldState(world, k_full | k_loadouts | k_presentation, &presentation)`, `k_message` datagrams from `encodeGameEvents` / the match-event encoder in `net/messages.hpp`), with world tick = recording time:
  - an airborne target and an end event 1 radius − 1 mm outside its capsule → one candidate; radius + 1 mm → none;
  - a grounded target → none;
  - a teammate as the nearest agent → it is skipped, the next hostile agent is considered;
  - a weapon whose `countsMidair` is false → none;
  - an end with no fire in the file → none;
  - a midair kill with a matching candidate → one `k_midair_kill` carrying the candidate's start; without one → start = time − 2 s (clamped to the reader's start);
  - kills by one killer 5 s apart → one multi-kill of 2; 5 s + 1 ms → none; three kills chained → count 3;
  - a suicide never counts as a kill or chain link;
  - a flag catch of `k_long_pass_min_mm − 1` → none, `k_long_pass_min_mm` by an enemy-team catcher → one, by the flag's own team → none;
  - a capture → one;
  - ordering by time, then kind.
  - Tick mapping: a world whose tick is recording time + a constant offset still maps an end event onto the right world (the offset is taken locally).
- `formatHighlightLine`: one line per kind with the exact field order and the one-decimal floats.
- Smoke: `replay_info --highlights` on a scene_replay-made file is out of reach for the tester (no real files in tests); the acceptance runs above are the reviewer's.
- Do not test: the probe's rates, the constants' values, rabbit-file contents.

## Playtest steps

None: part 2's markers carry the playtest (P-REP-33).

## Sequencing

1. `highlights.hpp` and `.cpp` with `capsuleGapMm`, `midairScore`, `highlightKindToken`, `formatHighlightLine` and `findHighlights`; the BUILD target; the dependency rule line. Builds alone.
2. `replay_info_main.cpp`: `--highlights`, and `:highlights` in the binary's deps.

Disjoint from `PLAN-spectator-flyto-speed` and `PLAN-follow-first-person-viewmodel`. `PLAN-replay-timeline-markers` and `PLAN-advent-02-gameplay-midairs` start after this merges.

## Out of scope / follow-ups

- Recording `DamageEvent`s (or a per-tick "midair hit" event) in replays would make midairs exact; a format bump, for the developer to decide.
- Rebuilding the end-of-match summary from a replay that ended before the match did.
- Agent names in the CLI output (ids only; the HUD resolves names from the roster).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (probes 1–4, BASE 1b304de) with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle (the new edge `replay -> game` is declared).
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (offline tool, no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
