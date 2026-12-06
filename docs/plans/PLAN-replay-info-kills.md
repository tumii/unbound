# PLAN-replay-info-kills: `replay_info --kills`, one line per kill

Status: ready
Pair: low
Backlog source: `docs/plans/PLAN-RUNWAY-advent-videos.md` piece T1 (listed in docs/reports/2026-12-06-debt-critic.md cluster A4; developer: "T1 is its own plan").
Concept sources: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Advent pieces V3-game ("Lance a friend") and V4-game ("Rail a friend") need a lance kill with a high closing speed and a long railgun kill from the recorded playtests.
`replay_info --highlights` lists midairs, captures, multi-kills and long passes but no plain kill with its weapon.
After this plan `replay_info --kills FILE` prints one line per kill with time, killer, victim, weapon token, distances and speeds, so the planner can pick scenes with `grep` and `sort`.

## Scope

- In: a pure kill lister in the replay package (`replay/kill_list.hpp`), its line format, and the `--kills` mode of `replay_info`.
- Out: highlights changes, timeline markers for kills, any HUD or capture use.

## Current state

- `src/unbound/replay/replay_info_main.cpp`: `replay_info FILE` prints the summary; `replay_info --highlights FILE` decodes the file into a `ReplayReader` and prints `formatHighlightLine` per `findHighlights` entry; usage text "usage: replay_info [--highlights] FILE", exit 2 on bad arguments, 1 on a read/decode error.
- `src/unbound/replay/highlights.hpp:67-98` `findHighlights`: reads every one-shot once (`oneShotsBetween` over the file), skips datagrams that fail to decode; a `k_kill` match event (`k_match_event` message) has `subject_agent` = victim, `other_agent` = killer, `detail` = weapon byte or `k_kill_detail_melee` (250), `_environment` (251), `_collision` (252), `_crater` (253) (`unbound/game/match_event.hpp:22-50`), `value == k_kill_value_midair` (1) for a midair, `distance_mm` the round's muzzle-to-victim flight for a midair (0 otherwise). Speeds of a kill come from `worldAt(time - 100 ms)` there ("relative speed from worldAt(time - 100 ms)").
- `weapon::name(WeaponType)` (`unbound/common/weapon/weapons.hpp:787`) is the lowercase token the scene trace already prints; `weapon::WeaponType::k_count` bounds the weapon bytes.
- Probe `a1-disc-1` found `worldAt`'s own `world.tick` 270 ms ahead of the reader's time axis in one file; this plan reads positions with `worldAt(t)` at reader time like `findHighlights` does, so it inherits the same convention.

## Design

- New `cc_library(name = "kill_list", srcs = ["kill_list.cpp"], hdrs = ["kill_list.hpp"], deps = [":playback", "//src/unbound/net:messages", "//unbound/common:weapon", "//unbound/game:match_event", ...])` in `src/unbound/replay/BUILD.bazel` (same decode deps `:highlights` uses; the coder copies them from `:highlights`).
- `replay_info`: `--kills FILE` mode beside `--highlights`; usage "usage: replay_info [--highlights|--kills] FILE".
- Line: `kill time_ms=<t> killer=<id> victim=<id> weapon=<token> midair=<yes|no> flight_mm=<f> gap_mm=<g> killer_mps=<k> victim_mps=<v> rel_mps=<r>`.

### Public API sketch

```cpp
// src/unbound/replay/kill_list.hpp  (namespace unbound::replay)

/// \brief One recorded kill. Times are recording ns (the reader's clock).
struct KillRecord {
    std::int64_t time_ns = 0;      ///< the k_kill message's recording time
    std::uint64_t killer = 0;      ///< MatchEventData::other_agent
    std::uint64_t victim = 0;      ///< MatchEventData::subject_agent
    std::uint8_t detail = 0;       ///< MatchEventData::detail
    bool midair = false;           ///< value == k_kill_value_midair
    std::int32_t flight_mm = 0;    ///< MatchEventData::distance_mm (0: none)
    std::optional<double> gap_mm;  ///< |killer feet - victim feet| in worldAt(time - 100 ms)
    std::optional<double> killer_mps;  ///< |killer velocity| in that world
    std::optional<double> victim_mps;  ///< |victim velocity| in that world
    std::optional<double> rel_mps;     ///< |v_victim - v_killer| in that world
};

/// \brief The token of a kill's `detail`: weapon::name(w) for a weapon byte (< WeaponType::
///   k_count, melee weapons included), "melee" (k_kill_detail_melee), "environment"
///   (k_kill_detail_environment), "collision" (k_kill_detail_collision), "crater"
///   (k_kill_detail_crater), else "unknown". Pure.
[[nodiscard]] std::string_view killWeaponToken(std::uint8_t detail);

/// \brief Every k_kill match event of the replay `reader` holds, in file order, self-kills
///   included (killer == victim).
/// \pre reader.hasWorld().
/// \detail Reads every one-shot message once (oneShotsBetween over [start, end]); a datagram
///   that fails to decode is skipped, as findHighlights does. Positions and velocities come from
///   worldAt(max(start, time - 100 ms)): gap_mm, killer_mps, victim_mps and rel_mps are nullopt
///   when the killer or the victim is not in that world (a self-kill has gap 0 and rel 0 when
///   present). m/s = mm/s / 1000. A file without k_kill messages gives an empty list.
[[nodiscard]] std::vector<KillRecord> findKills(ReplayReader& reader);

/// \brief One `replay_info --kills` line, no trailing newline: "kill time_ms=<t> killer=<id>
///   victim=<id> weapon=<token> midair=<yes|no> flight_mm=<f> gap_mm=<g> killer_mps=<k>
///   victim_mps=<v> rel_mps=<r>", one space between fields; t = time_ns / 1'000'000 truncated
///   toward zero; token killWeaponToken(detail); g rounded to whole mm; k, v, r with one decimal
///   (printf "%.1f"); an absent value prints "-". Pure.
[[nodiscard]] std::string formatKillLine(KillRecord const& kill);
```

### Blast radius

New leaf target only (0 dependents); `replay_info_main.cpp` and `src/unbound/replay/BUILD.bazel` edited. 4 files, module replay, about 25 coder turns.

### Derived data

None.

## Acceptance criteria

- `replay_info --kills replays/20261202-203218-ubd_rabbit_hole-client-low.ubreplay` prints one `kill` line per k_kill of the file; the coder pastes the lines between time_ms 520000 and 521000 into the commit message (probe `a1-disc-1` saw agent 1's disc kill agent 0 there; that kill is recorded as a candidate, `exact=no`, so its k_kill may lack the midair value).
- Wrong arguments print the new usage and exit 2; an unreadable file exits 1 with "replay_info: <path>: <reason>".
- `killWeaponToken`, `findKills`, `formatKillLine` behave as their Doxygen (unit tests).
- `PLAN-RUNWAY-advent-videos.md` T1 row: status "plan ready (`PLAN-replay-info-kills.md`)" (orchestrator).

## Test contract

`killWeaponToken`: a weapon byte (e.g. `k_railgun`) → `weapon::name` of it; 250, 251, 252, 253 → their words; `WeaponType::k_count` and 254 → "unknown".

`formatKillLine`: all values present; all optional values absent ("-"); time 1'999'999 ns → time_ms=1; negative-free rounding of gap (1234.5 → 1235 or 1234 per `std::lround`, assert lround); midair yes/no.

`findKills` (a replay built in the test with the recorder helpers `highlights_test.cc` uses): one kill with both agents present → speeds and gap from the world 100 ms before; a kill whose killer left the world → optional fields absent; a self-kill → killer == victim, gap 0; a kill in the first 100 ms of the file reads the world at start; a non-kill match event is ignored; file order kept.

Smoke: run `replay_info --kills` on a recorded smoke replay (the one `highlight_smoke_test` writes) and check the line count equals its kill count.

Do not test: exact speeds of real playtest files.

## Playtest steps

None (a developer tool; the planner uses it for V3/V4).

## Sequencing

1. `kill_list.{hpp,cpp}` and its `cc_library`.
2. `replay_info_main.cpp` `--kills` mode and usage; `:replay_info` dep on `:kill_list`.

## Open questions

None.

## Ready checklist (planner)

- [x] `\brief`/`\pre` on every API item; line format fully in the Doxygen.
- [x] Numbers sourced (100 ms as `findHighlights`).
- [x] Current state cited from code.
- [x] No geometric premise; derived data none.
- [x] No playtest; no "with tests" in coder steps.
- [x] No new package edge.
- [x] Fits the size limit; simulation untouched; open questions empty.
