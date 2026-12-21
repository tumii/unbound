# PLAN-spectating-hud-team-timers: offense and defense voice timers per team

Status: ready
Branch: feature/spectating
Pair: normal
Backlog source: docs/backlog/improve-spectating.md: "O and D timers PER TEAM below their team overlays"
Concept sources: guidance/unbound - spectating.csv row "in-game: connect with usual client, get server data like usual client, just fly around as \"ghost\"; e.g. for admins"; runway `PLAN-RUNWAY-spectating.md` decisions D6 (a team watcher receives no enemy team lines), D10 (`team=<n>|follow` on `voice_timers`).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

A spectator receives the timed voice calls of both teams: a team's lines reach that team and every spectator. Today the calls fold into one offense box and one defense box, so a caster cannot tell whose route call is whose.

With this plan:
- each timer remembers its speaker's team, and each team keeps its own two rows per box;
- the HUD gets per-team rows for H1's `voice_timers team=<n>` key;
- a timer box also draws in the spectator layout while free-flying, like the score.

H2 then places one O/D pair under each team list.

## Scope

- In:
  - `VoiceTimer::team`;
  - the `foldVoiceTimers` team source, with eviction per team;
  - the `voiceTimerRows` team filter;
  - `voiceSpeakerTeam`;
  - `HudState::team_offense_timers` and `team_defense_timers`, filled by `app/main.cpp`;
  - `voice_timers` with `team` 1..4 draws that team's rows in that team's colours;
  - the `voice_timers` gate widened to the spectator layout.
- Out:
  - Resolving `team=follow` (H1b resolves it before drawing).
  - The shipped layout lines (H2).
  - The team watcher's filters (K2, K3).

## Current state (read at a74a940bb on `feature/spectating`)

**`src/unbound/shell/voice_timers.hpp`** (`//src/unbound/shell:voice_timers`, 17 dependents):
- `k_voice_timer_rows = 2`.
- `VoiceTimer{speaker, call, start_ns, end_ns}`.
- `VoiceTimerState{offense, defense, last_ns, at_last}`.
- `foldVoiceTimers(VoiceTimerState*, std::vector<ChatLineTag> const&)` follows the admission rules (1) to (4) in its Doxygen; rule (3) evicts the oldest when `k_voice_timer_rows` timers remain on that side.
- `voiceTimerRows(state, side, now_ns, name_of, mark_of)` returns one row per timer still inside its fade.

**`ChatLineTag`** (`src/unbound/render/session_types.hpp:65`) carries `from_agent` but no team.

**`PlayerScore`** (`session_types.hpp:33`) carries `agent_id` and `team_id`; `team_id` "survives death, unlike the body's own". `ui::buildSpectatorRows` (`src/unbound/ui/spectator_rows.hpp:30`) resolves a row's team as "the stats row's `team_id`, else the agent's `team_id`".

**The fold and the fill:**
- `src/unbound/shell/shell.cpp:838` calls `foldVoiceTimers(&m_s.voice_timers, *m_view.chat)`. In scope there are `local_view` (`m_view.local`, with `has_body` and `state`), `bots = *m_view.others` (every other agent) and `*m_view.stats`.
- `src/unbound/app/main.cpp:2463-2475` fills `hud_state.offense_timers` and `defense_timers` with `voiceTimerRows(shell.voice_timers, side, frame.epoch_now_ns, name_for, timer_mark_for)`.

**`HudState`** (`src/unbound/render/view_state.hpp:253`, in `//src/unbound/render:api`, 305 dependents):
- `offense_timers` and `defense_timers` (`std::vector<HudVoiceTimer>`), lines 502 to 507;
- `local_team` (line 468);
- `spectator_layout`.

`view_state.hpp` includes `hud_layout.hpp`, so `render::k_hud_max_team` (= 4) is visible there.

**`src/unbound/render/hud.cpp`:**
- `drawVoiceTimersElement` (line 2250) reads `offense_timers` or `defense_timers` by `e.timers`, and colours its box with `bgColorU32(hud_state, palette, e)` and `borderColorU32(hud_state, palette, e)`, which follow `HudState::local_team`.
- `drawPlayerListElement` (line 2428) uses the team overloads `bgColorU32(palette, e, e.team)` and `borderColorU32(palette, e, e.team)`.
- `hudElementSceneGateOk` (line 2662) gates `voice_timers` on `gameplay_hud`.
- `score` is gated on `(gameplay_hud || (world_hud && spectator_layout)) && match shown`.
- `gameplay_hud` is `!overlays_hidden && playing && (ego_has_body || follow_active)` (`renderer3d_impl.cpp:662`), so a free-flying spectator draws no timer box today.

**`src/unbound/render/hud.hpp:178-190`** documents the `voice_timers` draw.

**After H1 merges**, `HudElement::team` is set on a `voice_timers` element by `team=<0..4>` (0 = the viewer's own side, today's box). After H1b, `team=follow` reaches `drawHudLayout` already resolved to a number.

## Design

1. **`shell/voice_timers`:**
   - `VoiceTimer` gains `std::uint8_t team = 0`.
   - `foldVoiceTimers` gains a defaulted last parameter `team_of`, called once per admitted timer.
     - Rule (2), the same speaker leaves, stays as it is, across teams.
     - Rule (3) counts and evicts only that side's timers of the new timer's team.

     An empty `team_of` gives team 0 to every timer, which is today's behaviour.
   - `voiceTimerRows` gains a defaulted last parameter `std::optional<std::uint8_t> team`.
     - nullopt: every team's timers, then only the first `k_voice_timer_rows` rows after sorting. This is the old box: a player receives only its own team's timed lines (team chat), so it keeps its two rows.
     - A value: only the timers of that team.
   - New `voiceSpeakerTeam` uses the spectator rows' team rule.
2. **`HudState`** gains `std::array<std::vector<HudVoiceTimer>, render::k_hud_max_team> team_offense_timers` and `team_defense_timers`, where index `t - 1` holds team `t`'s rows. This is one additive step for the 305 dependents.
3. **The fold** in `shell.cpp:838` passes `team_of`: `voiceSpeakerTeam(*m_view.stats, agents, id)`, with `agents` being `bots` plus `local_view.state` when `local_view.has_body`. Build that span once per frame.
4. **The fill** in `main.cpp`: for `t` in 1..`k_hud_max_team`, `team_offense_timers[t - 1] = voiceTimerRows(..., k_offense, ..., t)`, and the same for defense. `offense_timers` and `defense_timers` keep the nullopt call.
5. **The draw** (`render/hud.cpp`):
   - A `voice_timers` element with `team == 0` reads `offense_timers`/`defense_timers` and wears `local_team`'s colours, as today.
   - With `team` in 1..`k_hud_max_team` it reads `team_offense_timers[team - 1]` or `team_defense_timers[team - 1]` and wears that team's colours (`bgColorU32(palette, e, e.team)` and `borderColorU32(palette, e, e.team)`, as `player_list` does).
   - The gate becomes `gameplay_hud || (world_hud && spectator_layout)`, the same widening `score` has.
   - `hud.hpp`'s `voice_timers` paragraph says all three.
6. **Numbers:** `k_voice_timer_rows` (2) now applies per team and side. No new constant.

### Public API sketch

`src/unbound/shell/voice_timers.hpp`:

```cpp
struct VoiceTimer {
    std::uint64_t speaker = 0;
    VoiceCall call;
    std::int64_t start_ns = 0;
    std::int64_t end_ns = 0;
    std::uint8_t team = 0;  ///< the speaker's team when the timer was admitted (team_of)
    bool operator==(VoiceTimer const&) const = default;
};

/// \brief Folds the tags of `chat` not yet folded into `state`, in ring order. Pure on `state`.
/// \pre `state` is non-null; `chat` is in publish order (received_at_ns non-decreasing).
/// \detail (as today, with these changes) The admitted timer's `team` is `team_of(from_agent)`,
///   called once per admitted timer; an empty `team_of` gives 0. Admitting into a side's list at
///   s = received_at_ns: (1) every timer with end_ns + k_voice_timer_blink_ns +
///   k_voice_timer_fade_ns <= s leaves; (2) the timer of the same speaker leaves, whatever its
///   team; (3) if k_voice_timer_rows timers of the new timer's team remain on that side, the one
///   of them with the smallest start_ns leaves (the earlier admitted on a tie); timers of other
///   teams are not counted and never evicted here; (4) the new timer is appended.
void foldVoiceTimers(VoiceTimerState* state, std::vector<ChatLineTag> const& chat,
                     std::function<std::uint8_t(std::uint64_t)> const& team_of = {});

/// \brief The rows of `side` at `now_ns`, soonest end first (admission order on a tie). Pure.
/// \detail (as today, with these changes) With `team` set, only timers whose `team` equals it
///   give rows. With `team` nullopt, every timer gives its row and the result is cut to its first
///   k_voice_timer_rows rows.
/// \pre now_ns and the timers' stamps are on the same clock (the session's nowNs epoch).
[[nodiscard]] std::vector<HudVoiceTimer> voiceTimerRows(
    VoiceTimerState const& state, VoiceTimerSide side, std::int64_t now_ns,
    std::function<std::string(std::uint64_t)> const& name_of,
    std::function<VoiceTimerMark(std::uint64_t)> const& mark_of,
    std::optional<std::uint8_t> team = std::nullopt);

/// \brief The team a voice timer of `speaker` counts for: the `team_id` of the first entry of
///   `stats` whose agent_id is `speaker` (present or not); else the `spawn.team_id` of the first
///   entry of `agents` with that agent id; else 0. Pure.
/// \detail The spectator player list's rule (ui::buildSpectatorRows), so a timer sits under the
///   list that shows its speaker.
[[nodiscard]] std::uint8_t voiceSpeakerTeam(std::span<PlayerScore const> stats,
                                            std::span<PlayerState const> agents,
                                            std::uint64_t speaker);
```

`src/unbound/render/view_state.hpp`, `HudState`:

```cpp
    /// \brief This frame's offense voice-timer rows per team: index t - 1 holds team t's rows
    ///   (shell::voiceTimerRows with that team), soonest end first; read by a `voice_timers`
    ///   element whose team is t. Filled by the app; empty draws nothing.
    std::array<std::vector<HudVoiceTimer>, render::k_hud_max_team> team_offense_timers;
    /// \brief As team_offense_timers, for the defense box.
    std::array<std::vector<HudVoiceTimer>, render::k_hud_max_team> team_defense_timers;
```

`src/unbound/render/hud.hpp`, the `voice_timers` paragraph of `drawHudLayout` becomes:

```text
///   `voice_timers` (gated on `gameplay_hud || (world_hud && spectator_layout)`) draws, for
///   `team == 0`, the rows of `hud_state.offense_timers` or `defense_timers` (by `timers`) with
///   `team_bg`/`team_border` in `local_team`'s colours; for `team` in 1..k_hud_max_team, the rows
///   of `hud_state.team_offense_timers[team - 1]` or `team_defense_timers[team - 1]` with
///   `team_bg`/`team_border` in that team's colours. Rows as one-line rows ... (rest unchanged)
```

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` on `feature/spectating` at a74a940bb:

| Changed header | Target | Dependents |
|---|---|---|
| `render/view_state.hpp` | `//src/unbound/render:api` | 305 |
| `render/hud.hpp` | `//src/unbound/render:hud` | 22 |
| `shell/voice_timers.hpp` | `//src/unbound/shell:voice_timers` | 17 |

The `view_state.hpp` edit is additive (two members) and is its own first step.
`voice_timers.hpp` changes two signatures by adding defaulted last parameters, so every existing call compiles unchanged. It gains a `//unbound/state:agent` dep for `PlayerState`; `PlayerScore` comes through `//src/unbound/render:api`, a dep it already has.
Files:
- `render/view_state.hpp`, `render/hud.hpp` and `render/hud.cpp`;
- `shell/voice_timers.hpp` and `.cpp`;
- `shell/BUILD.bazel`;
- `shell/shell.cpp`;
- `app/main.cpp`.

That is 8 files in three modules, but every edit is short. About 50 to 70 coder turns.

### Derived data

None. No hud file changes: shipped `voice_timers` lines have no `team=`, so they read team 0 and draw as today, now also in the free-flying spectator layout if a layout has them. The shipped spectator layout has no `voice_timers` line until H2. No sim, wire or format change.

## Acceptance criteria

1. With `team_of` empty, `foldVoiceTimers` and `voiceTimerRows` (team nullopt) give the same states and rows as before for every existing `voice_timers_test` case.
2. Two speakers of team 1 and two of team 2, each calling a route within one window, leave four offense timers: two per team.
   - `voiceTimerRows(..., 1)` returns team 1's two rows.
   - `voiceTimerRows(..., 2)` returns team 2's two.
   - `voiceTimerRows(...)` with team nullopt returns the two soonest-ending of the four.
3. A third team-1 route call evicts the older team-1 timer and leaves both team-2 timers.
4. `voiceSpeakerTeam` returns:
   - the stats row's team when there is a row, even with a different body team;
   - the body's team without a row;
   - 0 for an unknown id.
5. `HudState` has `team_offense_timers` and `team_defense_timers` as sketched, and `main.cpp` fills them for teams 1 to 4 (reviewer reads the diff).
6. `drawVoiceTimersElement` reads `team_*_timers[e.team - 1]` for `team` in 1..4 and the team-colour overloads (reviewer reads the diff). `hudElementSceneGateOk` passes a `voice_timers` element in the spectator layout while free-flying (`gameplay_hud` false, `world_hud` and `spectator_layout` true), and fails it while `world_hud` is false.
7. `bazel test //...` is green.

## Test contract

- **`foldVoiceTimers` with `team_of`:**
  - Classes:
    - one team;
    - two teams interleaved;
    - the same speaker calling twice, including after a team change between the two calls (the second replaces the first);
    - a timer past its fade (rule 1, any team);
    - an empty `team_of` (team 0 everywhere).
  - Assert the side lists' membership and order, and each timer's `team`.
  - Boundaries:
    - exactly `k_voice_timer_rows` timers of one team, then one more of the same team (one eviction) and one more of another team (no eviction);
    - an eviction tie on `start_ns` (the earlier admitted leaves).
- **`voiceTimerRows` with `team`:**
  - team set to a team with no timers gives an empty result;
  - team set gives only that team's rows, in soonest-end order;
  - nullopt with more than `k_voice_timer_rows` live timers gives exactly `k_voice_timer_rows` rows, the soonest-ending;
  - nullopt with at most that many gives all of them.

  `mark_of` is called once per returned offense row only.
- **`voiceSpeakerTeam`:**
  - a stats row present;
  - a stats row not present (still its team);
  - no row but a body;
  - neither;
  - two stats rows for one id (the first wins).
- **Draw gate:** `hudElementSceneGateOk` for `voice_timers` is true with `gameplay_hud`, true with `world_hud && spectator_layout`, and false with only `world_hud` or only `spectator_layout`.
- **Smoke** (no render test calls `drawHudLayout`, so it stops at the HUD state and the gate):
  - Fold a chat ring of route and capper calls from players of teams 1 and 2, with `voiceSpeakerTeam` over a stats vector.
  - Fill a `HudState`'s `team_offense_timers` and `team_defense_timers` for teams 1 to 4 as `main.cpp` does.
  - Index 0 holds team 1's rows, index 1 team 2's, and indices 2 and 3 are empty.
  - With a parsed spectator layout line `type=voice_timers name=t2o anchor=top pivot=top offset=0,80 size=220,40 timers=offense team=2` and `gameplay_hud` false, `world_hud` true and `spectator_layout` true, `hudElementSceneGateOk` is true for that element.
- **Must not be tested:**
  - the rows' pixel positions and colours beyond "that team's palette entry";
  - the timer durations and blink constants.

## Playtest steps

None. Nothing visible changes until H2 places per-team boxes: shipped lines have no `team=`. H2 carries the visual check.

## Sequencing

1. `render/view_state.hpp`: the two `HudState` members. Build `//src/unbound/render:api`.
2. `shell/voice_timers.hpp/.cpp`: `VoiceTimer::team`, the defaulted parameters, `voiceSpeakerTeam`, and the `//unbound/state:agent` dep. Build and test `//src/unbound/shell:voice_timers_test`.
3. `render/hud.cpp` and `hud.hpp`: per-team rows, colours and the gate. Build `//src/unbound/render/...`.
4. `shell/shell.cpp` (the fold's `team_of`) and `app/main.cpp` (the team fills). `bazel build //...`, then `bazel test //...`.

Each step builds on its own. Run this after H1b, not in parallel: both edit `shell.cpp` and `main.cpp`. It needs H1 merged (`team=` on `voice_timers`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where real (kept from today's).
- [x] No new number; `k_voice_timer_rows` keeps its value and gains "per team".
- [x] Every "Current state" claim is cited from code read at a74a940bb.
- [x] No geometric premise.
- [x] No playtest step; no IDs.
- [x] New edge `shell:voice_timers -> //unbound/state:agent` (state is a leaf below shell).
- [x] Blast radius filled; the 305-dependent header is an additive first step.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
