# PLAN-ctf-overtime: overtime for a tied or still-open CTF match

Status: ready
High pair: no
Backlog source: docs/backlog/misc-smaller-improvements.md, item 1: "extend time in ctf for N minutes if draw at the end (if N = 0, don't extend; during extension, first cap decides; if -1 extend until one has won)"
Concept sources: csvs/unbound - gametypes.csv rows ",general,core mechanics as usual. overtime when current play might still change result (i.e. one deciding flag is held) and if draw" and ",time,\"a maps should not take longer than half an hour, give or take \"\"overtime\"\"\""
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A CTF match whose clock runs out on a tied score, or while a capture in progress could still change the result, no longer just stops. It goes into overtime: sudden death on a tie (first capture decides), or play continues while a deciding flag is carried. This is the gametypes CSV's CTF rule, and it is the first time any continuous mode's live phase can outlast its `time_limit_s`.

## Scope

- In:
  1. Server key `ctf_overtime_min` (server section): `-1` = sudden death without a clock, `0` = no overtime of any kind, `N > 0` = sudden death of N minutes. Default 5 (developer 2026-09-28).
  2. Sudden death. When the regular clock runs out on a tied score, the live phase continues. The first capture that breaks the tie ends the match. A timed sudden death that runs out still tied ends the match as a draw, unless item 3 applies.
  3. Deciding-flag extension (the CSV row; developer 2026-09-28: include it, off when `ctf_overtime_min = 0`). If a clock runs out, regular or timed sudden death, while a *deciding* flag is carried, the live phase continues without a clock until no deciding flag is carried. The match is then decided again: a capture that tied the score starts sudden death (unless sudden death already ran once), otherwise the match ends.
  4. A new one-shot `MatchEventKind::k_overtime` whenever overtime starts or changes kind, shown as an "OVERTIME" banner.
  5. `MatchStateData` carries the current overtime kind. The HUD score element's phase text reads `overtime m:ss` (timed sudden death) or `overtime` (no clock), for local play, the listen host and joined clients alike.
  6. The HUD phase text moves into a pure leaf, so it can be tested.
- Out (non-goals and follow-ups):
  - A `k_match_end` event or banner at the end of a continuous-mode match. No continuous mode emits one today; the scoreboard shows the result. Follow-up.
  - Overtime for any mode other than `k_ctf`. `ModeRules::overtime_min` is generic, but only the CTF preset and the CTF config key set it. Roughball, tdm and control stay 0.
  - Flag-return changes during overtime, base protection, and a cap on how long a deciding-flag extension may last.
  - Any change to `MatchPhase` (the sim never learns about overtime; it stays `k_live`).

## Current state

- `src/unbound/world/game_mode.hpp`: `ModeRules` (flat option struct), `rulesFor(kind)` presets. CTF: `time_limit_s = 1800`, `score_limit = 5`, `ScoringKind::k_captures`, `LifeKind::k_continuous`, `team_count = 2`.
- `src/unbound/server/game_server.cpp` `advanceMatchPhase`: for non-round-based modes, `score_reached || time_reached` sets `m_world.phase = k_intermission`, `m_phase_ticks = 0`, `++m_round_index`, and nothing else (no event). Captures bank into `m_team_scores[e.agent_team]` from `FlagEventKind::k_captured` in the same function, *before* the phase switch, so a capture on the tick the clock expires counts. `phaseEndsNs()` returns `tick + (duration − m_phase_ticks)` for the live phase's `time_limit_s`, else 0. The intermission → warmup transition resets scores.
- Flags: `WorldState::flags` (`FlagState`, `src/unbound/physics/flag.hpp`): `team_id`, `phase` (`FlagPhase::k_carried` while held), `holder` (agent id; 0 is valid, the host's ego). `GameServer::teamOf(id)` gives the holder's team.
- Config: `src/unbound/config/game_config.hpp` / `game_config_fields.cpp` (`time_limit_s` etc. in `ConfigSection::k_server`); `modeRulesFromConfig` in `game_config.cpp` applies non-zero overrides. `app/session.cpp` `rulesForCommandedMode(kind, configured)` builds the `/mode` rules (keeps `friendly_fire`, `flag_return_s`).
- Wire: `src/unbound/net/messages.hpp` `MatchStateData` (last field `mode_changes`, u32); `encodeMatchState`/`decodeMatchState` in `messages.cpp`. The match-event decoder rejects kinds past `k_flag_dropped` (`messages.cpp` ~735), and `sync/serialization.hpp` ~60 documents `k_flag_dropped (12)` as the last kind.
- View: `app/session.cpp` `matchStateFromServer`, `makeMatchView` → `render/session_types.hpp` `MatchViewState`; `app/main.cpp` ~2780 fills `MatchHudView` (`render/renderer_api.hpp`: `phase_name`, `phase_remaining_s`); `render/hud.cpp` `scoreClockText`/`scorePhaseText` (file-local, untestable) draw the phase row. Banners: `render/visuals.hpp` `matchBannerFor` (switch over `MatchEventKind`, `k_banner_alert_color`). Feed: `ui/event_log.hpp` (returns `std::nullopt` for non-feed kinds such as `k_round_start`).
- ISSUES: "Flag leftovers" lists "ctf overtime/base protection" in the plan's Out list (this plan closes the overtime half); "Slice-wars leftovers" Out list "time limit/overtime" (not touched: slice wars is round-based).

## Design

### Data

- `src/unbound/world/game_mode.hpp` (data leaf):
  - `enum class OvertimeKind : std::uint8_t { k_none, k_sudden_death, k_flag_held };` plus `inline constexpr std::size_t k_overtime_kind_count = 3;`
  - `ModeRules::std::int32_t overtime_min = 0;` (−1 unlimited sudden death, 0 none, N minutes). Preset: `k_ctf` 5 (developer 2026-09-28); every other preset 0.
- `src/unbound/world/match_event.hpp`: `MatchEventKind::k_overtime = 13`. Fields: `winner_team = 0`, `detail` = `static_cast<uint8_t>(OvertimeKind)` of the kind being entered (1 sudden death, 2 flag held), `round_index` = current round index, subjects 0. Update the doc table.

### Pure rules: new `src/unbound/server/overtime.hpp` / `.cpp`, target `//src/unbound/server:overtime`

Deps: `//src/unbound/world:game_mode` only (no physics; the server converts flags to `CarriedFlag`). Both the scores and the carried flags are plain spans.

### Server

`GameServer` gains `m_overtime` (`OvertimeKind`), `m_sudden_death_spent` (bool), `m_overtime_started_ticks` (the `m_phase_ticks` value when the current sudden death began), a public `[[nodiscard]] OvertimeKind overtime() const`, and a private `carriedFlags()` that builds `std::vector<CarriedFlag>` from `m_world.flags` (`phase == k_carried`, `carrier_team = teamOf(holder)`).

In the non-round-based branch of `advanceMatchPhase`, replace the `time_reached` handling:

```
score_reached → end (as today), whatever m_overtime is.
m_overtime == k_none:
  time_reached → v = overtimeVerdict({scores, team_count, carried, rules.overtime_min, spent=false})
     k_none → end; else enterOvertime(v)
m_overtime == k_sudden_death:
  !scoresTied → end                                   (first capture decided)
  overtime_min > 0 && m_phase_ticks − m_overtime_started_ticks >= overtime_min·60 s in ticks:
     m_sudden_death_spent = true; v = overtimeVerdict({..., spent=true}); k_none → end; else enterOvertime(v)
m_overtime == k_flag_held:
  !decidingFlagHeld → v = overtimeVerdict({..., spent=m_sudden_death_spent}); k_none → end; else enterOvertime(v)
```

- `enterOvertime(v)` sets `m_overtime = v`. For `k_sudden_death` it also sets `m_overtime_started_ticks = m_phase_ticks`. It pushes `MatchEventData{k_overtime, m_round_index, 0, 0, 0, uint8(v)}`.
- "end" is today's transition (intermission, `m_phase_ticks = 0`, `++m_round_index`) plus `m_overtime = k_none`.
- `m_sudden_death_spent = false` whenever a new live phase starts and on `setModeRules`.
- The capture banking above this block is unchanged, so a capture on the expiry tick already counts in the verdict.
- `phaseEndsNs()` for `k_live`:
  - `k_none` → as today.
  - `k_sudden_death` with `overtime_min > 0` → `tick + (m_overtime_started_ticks + overtime_ticks − m_phase_ticks)` clamped ≥ 0.
  - `k_sudden_death` with −1, or `k_flag_held` → 0.

### Config

- `GameConfig::int ctf_overtime_min = 5;`
- Field `{"ctf_overtime_min", ConfigSection::k_server, IntField{&GameConfig::ctf_overtime_min, -1, 600}}` (600 = 10 h, engineering cap).
- `modeRulesFromConfig`: `if (kind == ModeKind::k_ctf) rules.overtime_min = config.ctf_overtime_min;`. There is no "0 keeps the preset" idiom here, because 0 is meaningful.
- `rulesForCommandedMode` gains the same line (reading the configured value from `configured.overtime_min` when `configured.kind == k_ctf`). It is simpler to pass the config value: change its signature to `rulesForCommandedMode(ModeKind kind, ModeRules const& configured, std::int32_t ctf_overtime_min)` and update the one caller.
- Add `ctf_overtime_min = 5` to `configs/default.server.cfg`. The browser server tab is generated from the field table; add nothing by hand.

### Wire

- `MatchStateData::OvertimeKind overtime = OvertimeKind::k_none;` is encoded as one byte after `mode_changes`. The decoder throws `"net message: invalid overtime kind"` for a byte `>= k_overtime_kind_count`.
- The match-event decoder's upper bound becomes `k_overtime`. Update every other range check or doc that names `k_flag_dropped` as the last kind (`grep -rn k_flag_dropped src`).
- If the match-state or event codec is covered by `k_snapshot_format_version`, bump it by one relative to main at merge time. Otherwise no version change (net messages are unversioned in dev, GUIDELINES "On-disk formats").
- `GameHost::matchState()` and `session.cpp` `matchStateFromServer` set `overtime = server.overtime()`.

### View and HUD

- `MatchViewState::OvertimeKind overtime` (copied in `makeMatchView`); `MatchHudView::bool overtime` (set in `main.cpp` to `match.overtime != k_none && match.phase == k_live`).
- New pure leaf `src/unbound/render/score_clock.hpp` / `.cpp`, target `//src/unbound/render:score_clock`, no deps. It holds `scoreClockText` and `scorePhaseText`, moved out of `hud.cpp` (which now calls them). `render:hud` gets the dep.
- `matchBannerFor`: `k_overtime` → `MatchBanner{<new MatchBannerKind::k_overtime>, k_banner_alert_color, "OVERTIME"}` for every viewer.
- `ui/event_log.hpp`: `k_overtime` → `std::nullopt` (no feed line).

### Numbers

| Constant | Value | Source |
|---|---|---|
| `rulesFor(k_ctf).overtime_min`, `GameConfig::ctf_overtime_min` default | 5 | developer 2026-09-28 |
| `ctf_overtime_min` range | −1 … 600 | draft (−1, 0, N); 600 engineering cap |
| banner text / colour | "OVERTIME", `k_banner_alert_color` | engineering choice (the alert tone of "ROUND DRAW") |

### Public API sketch

```cpp
// src/unbound/world/game_mode.hpp
/// \brief Which overtime a continuous match's live phase is in: none, sudden death (a tied score
///   after the clock ran out; the first score that breaks the tie ends the match), or a
///   deciding-flag extension (a carried flag whose capture would tie or win; no clock).
enum class OvertimeKind : std::uint8_t { k_none, k_sudden_death, k_flag_held };
/// \brief Number of OvertimeKind values (the wire decoder rejects bytes at or past it).
inline constexpr std::size_t k_overtime_kind_count = 3;

// ModeRules
/// Overtime after the live clock: -1 sudden death without a clock, 0 no overtime of any kind
/// (neither sudden death nor the deciding-flag extension), N > 0 minutes of sudden death.
/// Presets: 5 for k_ctf (developer 2026-09-28), 0 for every other mode.
std::int32_t overtime_min = 0;

// src/unbound/server/overtime.hpp
/// \brief One carried flag, reduced to what the overtime rules read.
struct CarriedFlag {
    std::uint8_t flag_team = 0;     ///< FlagState::team_id
    std::uint8_t carrier_team = 0;  ///< the holder's team id
};

/// \brief Whether the highest score among teams 1..team_count is held by two or more teams.
/// \pre team_scores.size() > team_count (index = team id, index 0 is the FFA bucket and ignored).
/// \detail team_count < 2 → false. Pure.
[[nodiscard]] bool scoresTied(std::span<std::int64_t const> team_scores, std::uint8_t team_count);

/// \brief Whether some carried flag is deciding: its capture would tie the carrier's team with, or
///   put it ahead of, every other team.
/// \pre team_scores.size() > team_count.
/// \detail A flag is deciding iff carrier_team is in [1, team_count], flag_team != carrier_team,
///   and, with `best_other` the highest score among the teams in [1, team_count] other than
///   carrier_team: best_other - 1 <= score(carrier_team) <= best_other. So in a 2-team match, the
///   trailing team one behind carrying, or either team carrying on a tie, decides. The leading
///   team carrying, or a team two or more behind carrying, does not. An empty span → false;
///   team_count < 2 → false. Pure.
[[nodiscard]] bool decidingFlagHeld(std::span<std::int64_t const> team_scores,
                                    std::uint8_t team_count, std::span<CarriedFlag const> carried);

/// \brief What a match does when a clock has run out (the regular live clock, or a timed sudden
///   death) or a deciding-flag extension ended.
struct OvertimeInputs {
    std::span<std::int64_t const> team_scores;
    std::uint8_t team_count = 0;
    std::span<CarriedFlag const> carried;
    std::int32_t overtime_min = 0;     ///< ModeRules::overtime_min
    bool sudden_death_spent = false;   ///< a sudden death already ran in this live phase
};
/// \brief k_none (the match ends now), k_sudden_death or k_flag_held.
/// \pre inputs.team_scores.size() > inputs.team_count.
/// \detail In this order: overtime_min == 0 → k_none; scoresTied && !sudden_death_spent →
///   k_sudden_death; decidingFlagHeld → k_flag_held; else k_none. So a spent sudden death never
///   restarts, and the tie check wins over a held flag (a capture during sudden death decides
///   anyway). Pure.
[[nodiscard]] OvertimeKind overtimeVerdict(OvertimeInputs const& inputs);

// src/unbound/server/game_server.hpp
/// \brief The overtime the live phase is in; k_none outside the live phase, in round-based modes
///   and whenever ModeRules::overtime_min == 0.
/// \detail Entered only when the live clock (time_limit_s > 0) runs out, as overtimeVerdict
///   decides from the tick's scores (captures of that tick included) and its carried flags.
///   k_sudden_death ends the match (live → intermission, the same transition as a time-out) on the
///   first tick the scores are not tied, and, with overtime_min > 0, after overtime_min minutes of
///   sudden death, when overtimeVerdict (sudden_death_spent = true) is asked again. k_flag_held
///   holds until no deciding flag is carried, then asks overtimeVerdict again. Reaching
///   score_limit ends the match in any overtime. Each entry into (or change of) a non-none kind
///   pushes one k_overtime MatchEventData (detail = the new kind as a byte, winner_team 0).
///   phaseEndsNs() is the sudden death's own end for a timed sudden death, 0 for an untimed one or
///   k_flag_held.
[[nodiscard]] OvertimeKind overtime() const;

// src/unbound/net/messages.hpp -- MatchStateData
/// GameServer::overtime(); one byte after mode_changes; decode throws on a byte >=
/// k_overtime_kind_count.
OvertimeKind overtime = OvertimeKind::k_none;

// src/unbound/config/game_config.hpp
/// Minutes of CTF overtime (ModeRules::overtime_min for k_ctf only; every other mode keeps 0):
/// -1 unlimited sudden death, 0 none (the match always ends at the time limit), N > 0 minutes.
/// Always applied for ctf (no "0 keeps the preset": 0 is meaningful). Range -1..600.
int ctf_overtime_min = 5;

// src/unbound/render/score_clock.hpp
/// \brief "m:ss" of `remaining_s` truncated to whole seconds (minutes unpadded, seconds two
///   digits); "--:--" for remaining_s <= 0. Pure.
[[nodiscard]] std::string scoreClockText(double remaining_s);

/// \brief What the score element's phase row shows.
struct ScorePhase {
    std::string_view phase_name;  ///< "warmup" / "live" / "intermission"
    double remaining_s = 0.0;     ///< 0 = no clock running
    bool round_based = false;
    std::uint32_t round_index = 0;
    bool overtime = false;        ///< only meaningful with phase_name "live"
};
/// \brief The phase row: "warmup"; "intermission " + scoreClockText(remaining_s); for "live":
///   scoreClockText(remaining_s), or with `overtime` "overtime " + scoreClockText(remaining_s)
///   when remaining_s > 0 and "overtime" when not; round-based modes prefix
///   "round " + (round_index + 1) + " ". Pure.
[[nodiscard]] std::string scorePhaseText(ScorePhase const& phase);
```

## Acceptance criteria

1. With `game_mode = ctf`, `time_limit_s` elapsing on 0:0 (or any tie), and `ctf_overtime_min` = 5, the phase stays `k_live`, `overtime() == k_sudden_death`, one `k_overtime` event (detail 1) is emitted, and `phaseEndsNs()` is 5 min after the expiry tick.
2. In sudden death, the tick a capture breaks the tie moves the phase to `k_intermission` with that capture counted.
3. A timed sudden death that runs out still tied, with no flag carried, ends the match (intermission, scores unchanged).
4. `ctf_overtime_min = -1`: sudden death never times out (`phaseEndsNs() == 0`) and ends only on a tie-breaking capture or the score limit.
5. `ctf_overtime_min = 0`: at the time limit the match ends in every case, tied or with any flag carried; `overtime()` is never non-none.
6. The clock runs out 1:2 while a team-1 agent carries team 2's flag → `k_flag_held` (event detail 2), no clock. The carrier captures → tie → `k_sudden_death` starts. The carrier is killed and the flag drops instead → the match ends.
7. The clock runs out 2:1 while the leader carries the trailer's flag, or 0:2 while the team two behind carries → the match ends (not deciding).
8. A timed sudden death that runs out while a flag is carried (tie) → `k_flag_held`. When that ends: tie-breaking capture → end; flag dropped → end (sudden death never restarts).
9. Reaching `score_limit` ends the match in any overtime kind.
10. `overtime()` returns to `k_none` at the end of the match, after `/restart`, `/map` and `/mode`, and is always `k_none` in round-based modes and in every non-CTF preset.
11. Local play, the listen host and a joined client show `overtime m:ss` or `overtime` in the score element during overtime, and the "OVERTIME" banner when it starts or changes kind. A client that joins during overtime shows the phase text (from `k_match_state`).
12. `ctf_overtime_min` appears in `configs/default.server.cfg`, round-trips through the config text form, and shows in the browser server tab.
13. The `/mode ctf` command applies the configured `ctf_overtime_min`.
14. No new red edge in `scripts/dependency-graph.sh` output; `bazel test //...` green.

## Test contract

- `scoresTied`: classes: team_count 0/1 (false), 2 teams equal (true), unequal (false), 3 teams with two sharing the top (true) or the top alone (false); bucket 0's value never matters.
- `decidingFlagHeld`: for 2 teams, all of: trailing by 1 and carrying (true), tied and carrying (true, either team), leading and carrying (false), trailing by ≥ 2 (false), `flag_team == carrier_team` (false), carrier_team 0 or > team_count (false), empty span (false), several carried flags where only one is deciding (true). One 3-team case where best_other is the maximum of the two others.
- `overtimeVerdict`: the precedence order in its `\detail`, with one case per rung, plus: overtime_min 0 with a tie and a deciding flag → k_none; spent with a tie and no deciding flag → k_none; spent with a tie and a deciding flag → k_flag_held; −1 behaves like N > 0 here (the clock difference lives in the server).
- `GameServer` (drive it the way the existing `CaptureEventBanksAScoreUnderScoringKindCaptures` and time-limit tests in `game_server_test.cc` do; `rules.time_limit_s = 1` for speed; set `rules.overtime_min` directly on `ModeRules`): criteria 1–10. Assert through `overtime()`, `state().phase`, `teamScores()`, `phaseEndsNs()` (relative to the tick, never an absolute literal) and `matchEvents()` (one `k_overtime` per entry, with the documented detail). Use `rules.overtime_min` values (e.g. 1 minute), never the default 5 as a literal.
- `modeRulesFromConfig`: ctf takes `ctf_overtime_min` for −1, 0 and N; tdm, roughball and duel stay 0 whatever the key says. The field parses and serializes, and values outside −1..600 are rejected like every `IntField`.
- `encodeMatchState`/`decodeMatchState`: round-trip of each `OvertimeKind`; a byte ≥ `k_overtime_kind_count` throws. Match-event codec: `k_overtime` round-trips, and a kind byte past it throws.
- `makeMatchView` passes `overtime` through (if its declaration is reachable from a header; otherwise covered by the session smoke below).
- `scoreClockText` / `scorePhaseText`: every branch in the `\brief`s (0 and negative → "--:--", 59.9 s → "0:59", 61 s → "1:01", live with and without overtime, overtime without a clock, round-based prefix, warmup, intermission).
- `matchBannerFor(k_overtime)`: "OVERTIME" in the alert colour for an own-team, an enemy-team and a teamless viewer. `event_log`: no line for `k_overtime`.
- Smoke: a GameServer CTF match with `time_limit_s = 1`, `overtime_min = 1` that ties, enters sudden death, then gets a capture from the existing flag fixtures and lands in intermission with the capturer's team one ahead. The `k_overtime` event is observed on a `GameHost`'s `matchState()` (or through `net_session_test`'s client) as `overtime == k_sudden_death` before the capture.
- Must not be tested: the default 5 or the 600 cap as literals, the banner hold/fade timings, pixel output of the HUD.

## Playtest steps

Local, `configs/<you>.server.cfg`: `game_mode = ctf`, `time_limit_s = 60`, `ctf_overtime_min = 1`, `bots = 0`, a CTF map (`dangerous_crossing_t2`). `./play`, join team 1.

1. Do nothing for 60 s. The score row goes `0:59` … `0:00`, then the "OVERTIME" banner appears and the row reads `overtime 0:59` counting down. After it, intermission. Wrong: intermission straight at 0:00, or the banner without the row change.
2. Restart. Grab the enemy flag and hold it when the clock hits 0:00 at 0:0. Sudden death starts (clock). Capture: intermission at once, score 1:0.
3. `ctf_overtime_min = -1`: at 0:0 the row reads `overtime` with no clock, and stays until a capture.
4. Two clients (`--host` + `--connect`): score 1:0 for team 1, the team-2 player carries team 1's flag when the clock ends. Both screens show "OVERTIME" and `overtime` (no clock). The capture leads to sudden death with a clock. A kill on the carrier instead ends the match.
5. `ctf_overtime_min = 0`: a tie at 0:00 goes straight to intermission.
Over-corrected: overtime in tdm, or overtime started while the leading team carries a flag.

## Sequencing

1. Data: `OvertimeKind`, `k_overtime_kind_count`, `ModeRules::overtime_min` (+ CTF preset), `MatchEventKind::k_overtime` and its doc; every `switch` over `MatchEventKind` handles it (`visuals.hpp` banner, `event_log.hpp` nullopt) so the tree builds. Builds alone.
2. `server:overtime` target (header + cpp + BUILD). Builds alone.
3. Server wiring (`GameServer::overtime()`, the state machine, `phaseEndsNs`, resets). Builds alone.
4. Config key, `modeRulesFromConfig`, `rulesForCommandedMode` signature + caller, `configs/default.server.cfg`.
5. Wire: `MatchStateData::overtime` codec, event-kind range, `GameHost::matchState`/`matchStateFromServer`.
6. `render:score_clock` leaf, `hud.cpp` switched to it; `MatchViewState`/`MatchHudView::overtime`, `main.cpp`.
Each step builds on its own. Parallel with PLAN-ego-view-polish (shared files: `app/main.cpp` in a different block, `config/game_config*.{hpp,cpp}` in different rows; merge, never rebase). Parallel with PLAN-arm-aim-aids except for `config/game_config_fields.cpp` rows and `net/messages.cpp` (different functions).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`server:overtime → world`, `render:hud → render:score_clock`, both downward).
- [x] Simulation invariants in GUIDELINES.md hold (the sim is untouched; overtime is server match state on the tick clock).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
