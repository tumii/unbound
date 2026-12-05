# PLAN-vgs-timer-data: voice timers from timed voice lines (data path)

Status: ready
Pair: normal
Backlog source: docs/backlog/add-full-vgs.md, follow-up "add on-screen timer: for offense or defense: own or spotted times, max two timers at the same time, time from same peson overwrites that ones timer."
Concept sources: none (no guidance CSV row covers voice commands)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Third plan after the VGS series (`PLAN-vgs-labels`, `PLAN-vgs-box-style`), first of two for the timer: this one carries each timed voice line to the main thread and folds it into the offense and defense timer rows; `PLAN-vgs-timer-boxes` draws them as two HUD boxes. Nothing is visible after this plan.

## Goal

A capper's "Grabbing, back to front, in 20s" and a defender's "Enemy capper incoming in 15 seconds!" are times the team plays against; today they scroll away in chat. This plan turns each such line into a countdown row in one of two boxes, O (the capper's grab times) and D (spotted incoming cappers), with the draft's limits, so the next plan only has to draw them.

## Scope

- In:
  - `ChatLineTag::voice_call`: the call of a published voice line; `publishChatLine` takes it; the three sessions pass `delivery.call`.
  - `HudVoiceTimer` (render, the row the HUD will draw) and `HudState::offense_timers` / `defense_timers` (left empty by this plan).
  - `shell/voice_timers`: `VoiceTimerState`, `foldVoiceTimers` (folds the chat ring's new voice lines in), `voiceTimerRows` (the rows of one box at a time); `ShellState::voice_timers` folded in each `stepShell`.
- Out:
  - Drawing, the `voice_timers` HUD element, shipped layout lines, the config page, scene-viewer staging, filling `HudState`'s rows in `main.cpp`: `PLAN-vgs-timer-boxes`.
  - Server, wire, sim: unchanged (timers are client presentation of lines the client already receives).
  - Scoring influence of timers (ZZZ-housekeeping note): not asked here.

## Decisions (with the developer)

- Triggers: every timed line with `time_step >= 1`: `k_grab_route` and `k_grab_exit` go to the offense box (O), `k_capper_incoming` to the defense box (D). A line with `time_step` 0 starts nothing and changes nothing.
- Viewers: whoever receives the line (the server already routes these team lines to the speaker's team and spectators); no role filter.
- Per box at most `k_voice_timer_rows` = 2 running rows (backlog: "max two timers at the same time", per box). A new time from a speaker who has a row replaces that row; a new speaker while two rows run replaces the row that started first ("replace oldest").
- A row counts down to 0, then fades over `k_voice_timer_fade_ns` = 1 s (engineering choice) and is gone; a box with no row draws nothing (next plan).

## Current state

- `src/unbound/render/session_types.hpp` (in `//src/unbound/render:api`, 228 rdeps): `ChatLineTag {from_agent, scope, text, received_at_ns, spotted_agent}`. `render:api` may depend on `game` (`scripts/dependency_rules.txt:89`); it has no `//unbound/game:voice_line` dep yet (`render/BUILD.bazel:68-95`).
- `src/unbound/render/view_state.hpp` (same target): `HudState` (`:230`) with `event_log`, `spot_pings` (filled by the app after `buildHudState`).
- `src/unbound/session/session_feed.hpp:46-52` (`//src/unbound/session:session_feed`, 41 rdeps): `publishChatLine(line, now_ns, ring, session_view)` appends a `ChatLineTag` stamped `now_ns`, drops the oldest beyond `k_max_chat_backlog` (16, `world/chat.hpp:27`) and republishes the ring as `SessionView::chat`.
- Voice deliveries publish through it at `client_session.cpp:811`, `host_session.cpp:421`, `local_session.cpp:521` as `publishChatLine(voiceChatLine(delivery), now, ...)`.
- Precedent: `shell/spot_pings.hpp` `spotPingsFrom` derives spot pings from the chat ring's `spotted_agent` each frame. The ring holds only 16 lines, so a 45 s timer derived from it alone could vanish in a busy chat; this plan therefore folds new lines into shell state as they arrive, and the ring only has to hold a line until the next frame.
- `src/unbound/shell/shell.hpp:42` `ShellState` (`//src/unbound/shell:shell`, 10 rdeps); `stepShell` reads the published view (`m_view`, `shell.cpp:755-771` builds `context.event_log` from it).
- `unbound/game/voice_line.hpp`: `VoiceCall`, `k_voice_time_step_s` = 5, `k_voice_time_steps` = 9; `unbound/game/voice_rules.hpp`: `voiceCallWellFormed`, `voiceDirectionWord`.
- The chat ring's `received_at_ns` and the frame's `epoch_now_ns` are the same clock (`spot_pings.hpp:23`).

## Design

- `ChatLineTag` gains `std::optional<VoiceCall> voice_call` (never on the wire; chat lines from the server never carry it). `render:api` gains the dep `//unbound/game:voice_line`.
- `publishChatLine` gains a trailing `std::optional<VoiceCall> voice_call = std::nullopt`, copied into the tag. The three voice call sites pass `delivery.call`; no other caller changes.
- `HudVoiceTimer` in `view_state.hpp`; `HudState` gains `std::vector<HudVoiceTimer> offense_timers, defense_timers` (empty until `PLAN-vgs-timer-boxes`).
- New `src/unbound/shell/voice_timers.{hpp,cpp}`, target `//src/unbound/shell:voice_timers` (deps `//src/unbound/render:api`, `//unbound/game:voice_line`, `//unbound/game:voice_rules`). Pure functions over a plain state struct.
- `ShellState` gains `VoiceTimerState voice_timers`; `stepShell` calls `foldVoiceTimers(&m_s.voice_timers, *m_view.chat)` once per frame, where the event log is built. The shell does not produce rows; the app calls `voiceTimerRows` (next plan).
- "New" lines: the ring is in publish order with non-decreasing `received_at_ns` (one steady clock). The state remembers the newest stamp folded (`last_ns`) and how many tags with exactly that stamp it folded (`at_last`); a later fold takes the tags after those. When the ring's newest tag is older than `last_ns` (a new session's ring on a fresh clock), the state resets first.

### Public API sketch

`src/unbound/render/session_types.hpp`, `ChatLineTag`:

```cpp
    /// \brief The call of a delivered voice line (publishChatLine's voice_call); unset on every
    ///   other line. Never on the wire.
    std::optional<VoiceCall> voice_call;
```

`src/unbound/render/view_state.hpp`:

```cpp
/// \brief One voice-timer row as the HUD draws it (shell::voiceTimerRows).
struct HudVoiceTimer {
    std::uint64_t speaker = 0;
    std::string speaker_name;  ///< the roster name; may be empty
    std::string what;          ///< "back to front", "exit west", "incoming"
    std::int64_t remaining_ns = 0;  ///< end - now: > 0 counting, <= 0 fading
    float alpha = 1.0f;             ///< 1 while counting, then down to 0 over the fade
    bool operator==(HudVoiceTimer const&) const = default;
};
// HudState:
    /// \brief This frame's offense (O) and defense (D) voice-timer rows (shell::voiceTimerRows),
    ///   soonest end first; empty: the box draws nothing. Filled by the app.
    std::vector<HudVoiceTimer> offense_timers;
    std::vector<HudVoiceTimer> defense_timers;
```

`src/unbound/session/session_feed.hpp`:

```cpp
/// \brief Appends `ChatLineTag{line.from_agent, line.scope, line.text, now_ns,
///   line.spotted_agent, voice_call}` to `ring` (dropping the oldest beyond k_max_chat_backlog)
///   and republishes the whole ring through `session_view->setChat`.
/// \pre `ring` and `session_view` are non-null.
void publishChatLine(ChatLine const& line, std::int64_t now_ns, std::deque<ChatLineTag>* ring,
                     SessionViewBuilder* session_view,
                     std::optional<VoiceCall> voice_call = std::nullopt);
```

`src/unbound/shell/voice_timers.hpp`:

```cpp
/// \brief The most rows one voice-timer box holds at once.
inline constexpr std::size_t k_voice_timer_rows = 2;
/// \brief How long a row fades after its time has run out, ns.
inline constexpr std::int64_t k_voice_timer_fade_ns = 1'000'000'000;

/// \brief Which box a timed line counts down in.
enum class VoiceTimerSide : std::uint8_t { k_offense, k_defense };

/// \brief The box of `line`: k_offense for k_grab_route and k_grab_exit, k_defense for
///   k_capper_incoming, nullopt for every other line. Pure.
[[nodiscard]] std::optional<VoiceTimerSide> voiceTimerSide(VoiceLineId line);

/// \brief One running or fading timer.
struct VoiceTimer {
    std::uint64_t speaker = 0;
    VoiceCall call;
    std::int64_t start_ns = 0;  ///< the line's received_at_ns
    std::int64_t end_ns = 0;    ///< start_ns + call.time_step * k_voice_time_step_s s
    bool operator==(VoiceTimer const&) const = default;
};

/// \brief Both boxes' timers and how far the chat ring has been folded.
struct VoiceTimerState {
    std::vector<VoiceTimer> offense;  ///< admission order
    std::vector<VoiceTimer> defense;  ///< admission order
    std::int64_t last_ns = 0;   ///< the newest received_at_ns folded
    std::size_t at_last = 0;    ///< how many folded tags carry exactly last_ns
    bool operator==(VoiceTimerState const&) const = default;
};

/// \brief Folds the tags of `chat` not yet folded into `state`, in ring order. Pure on `state`.
/// \pre `state` is non-null; `chat` is in publish order (received_at_ns non-decreasing).
/// \detail Not yet folded: the tags after the first `state->at_last` tags stamped `last_ns` and
///   every tag stamped later than `last_ns`. When `chat`'s last tag is stamped earlier than
///   `last_ns`, `state` is reset to `VoiceTimerState{}` first (a new session). A folded tag
///   admits a timer exactly when it has `voice_call`, voiceCallWellFormed(*voice_call),
///   voiceTimerSide(line) is set and time_step >= 1. Admitting into that side's list at s =
///   received_at_ns: (1) every timer with end_ns <= s leaves; (2) the timer of the same speaker
///   (from_agent) leaves; (3) if k_voice_timer_rows timers remain, the one with the smallest
///   start_ns leaves (the earlier admitted on a tie); (4) the new timer is appended. Every other
///   tag only advances last_ns / at_last. Folding the same ring again changes nothing.
void foldVoiceTimers(VoiceTimerState* state, std::vector<ChatLineTag> const& chat);

/// \brief The rows of `side` at `now_ns`, soonest end first (admission order on a tie). Pure.
/// \detail One row per timer with now_ns < end_ns + k_voice_timer_fade_ns: speaker; speaker_name
///   = name_of(speaker); what = "<voiceDirectionWord(direction2)> to <voiceDirectionWord
///   (direction)>" for k_grab_route ("back to front"), "exit <voiceDirectionWord(direction)>" for
///   k_grab_exit, "incoming" for k_capper_incoming; remaining_ns = end_ns - now_ns; alpha 1 when
///   remaining_ns > 0, else 1 - (now_ns - end_ns) / k_voice_timer_fade_ns (in (0, 1]). Timers
///   past their fade give no row (the state keeps them until the next admission removes them).
/// \pre now_ns and the timers' stamps are on the same clock (the session's nowNs epoch).
[[nodiscard]] std::vector<HudVoiceTimer> voiceTimerRows(
    VoiceTimerState const& state, VoiceTimerSide side, std::int64_t now_ns,
    std::function<std::string(std::uint64_t)> const& name_of);
```

`src/unbound/shell/shell.hpp`, `ShellState`:

```cpp
    /// The voice timers folded from the published chat ring; stepShell folds it every frame
    /// (foldVoiceTimers); the app reads it through voiceTimerRows.
    VoiceTimerState voice_timers;
```

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `render/session_types.hpp`, `render/view_state.hpp` | `//src/unbound/render:api` | 228 |
| `session/session_feed.hpp` | `//src/unbound/session:session_feed` | 41 |
| `shell/shell.hpp` | `//src/unbound/shell:shell` | 10 |
| `shell/voice_timers.hpp` | new | 0 |

The `render:api` edits (two data members, one struct) are step 1 alone. Files: `session_types.hpp`, `view_state.hpp`, `render/BUILD.bazel`, `session_feed.{hpp,cpp}`, `client_session.cpp`, `host_session.cpp`, `local_session.cpp`, `voice_timers.{hpp,cpp}`, `shell/BUILD.bazel`, `shell.hpp`, `shell.cpp`: 13 files, modules render, session, shell; each edit is a few lines. About 50-80 coder turns.

### Derived data

None: no wire, snapshot, replay or kernel hash change (`voice_call` is not on the wire and not in replays; replay chat comes from `k_chat_line`). `docs/status/network.md` voice bullet (orchestrator): timed lines feed voice timers (not yet drawn).

## Acceptance criteria

1. `ChatLineTag::voice_call` exists; `publishChatLine` copies its new argument into the tag; the three voice call sites pass `delivery.call`, every other caller compiles unchanged.
2. `HudVoiceTimer`, `HudState::offense_timers` / `defense_timers` exist as sketched.
3. `shell/voice_timers.hpp` declares the sketch with its Doxygen; `ShellState::voice_timers` is folded once per `stepShell` from the published chat ring.
4. For each side, after any fold no list holds two timers of one speaker, and at the moment of each admission at most `k_voice_timer_rows` timers with `end_ns` after it remain.
5. Build, `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

- `voiceTimerSide`: the three timed lines give their sides; every other `VoiceLineId` (loop over all) gives nullopt.
- `foldVoiceTimers` (build rings of `ChatLineTag`s by hand):
  - Admission: one timed grab route (time_step 4) -> one offense timer, end = start + 4·`k_voice_time_step_s` s; a `k_capper_incoming` -> defense. `time_step` 0, a non-timed voice line, a tag without `voice_call`, a malformed call (a `k_time` line with a direction) -> no timer.
  - Same speaker: a second time from A replaces A's row (one row, the new end).
  - Third speaker: A, B running, C arrives -> rows B, C. With B already ended before C arrives -> rows A, C (ended rows leave first). Ties on start: the earlier admitted leaves.
  - Sides are independent: two offense and two defense rows at once.
  - Incremental: folding a ring, then the same ring plus one tag, equals folding the longer ring at once; folding the same ring twice equals once; two tags with the same `received_at_ns`, the second appended in a later fold, are both admitted exactly once.
  - Ring trimmed: tags that dropped off the front between folds do not matter (state keeps the timers).
  - Reset: a ring whose last tag is older than `last_ns` resets and folds from scratch.
- `voiceTimerRows`: sort by end; `what` for route (relate to `voiceDirectionWord`, e.g. direction2 back and direction front -> "back to front" as documented), exit and incoming; `remaining_ns` = end − now at now = end − 1 ns (> 0, alpha 1), now = end (alpha 1 by the formula's boundary, remaining 0), mid-fade (alpha in (0,1)), now = end + fade − 1 (row present), now = end + fade (no row); `name_of` is called for the name.
- Session: in `//src/unbound/session:voice_lines_smoke_test` (or a new session test), a timed role line delivered to a teammate lands in the published `SessionView::chat` with `voice_call` equal to the call; a plain chat line has none.
- Smoke (shell): a shell test publishes a chat ring holding a timed grab route from agent 7 and steps the shell; `state.voice_timers.offense` holds one timer of speaker 7.
- Do not test: the fade length or row limit as numbers beyond their documented constants' names (use the constants), `last_ns` bookkeeping fields directly beyond the incremental-equivalence relations above.

## Playtest steps

None: nothing is drawn yet (`PLAN-vgs-timer-boxes` carries the playtest).

## Sequencing

1. `render/session_types.hpp` (`voice_call`), `render/view_state.hpp` (`HudVoiceTimer`, the two `HudState` vectors), `render/BUILD.bazel` (`:api` dep `//unbound/game:voice_line`). Build `//...`; commit.
2. `session/session_feed.{hpp,cpp}`: the parameter; `client_session.cpp`, `host_session.cpp`, `local_session.cpp`: pass `delivery.call`. Commit.
3. `shell/voice_timers.{hpp,cpp}` and its BUILD target. Commit.
4. `shell/shell.hpp` (`ShellState::voice_timers`, `//src/unbound/shell:shell` dep on `:voice_timers`), `shell.cpp` (fold per frame). Commit.

Runs after `PLAN-vgs-labels` (both touch the voice publish lines in `client_session.cpp`: there the call sits inside the `voiceDeliveryShown` branch). Independent of `PLAN-vgs-box-style`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (5 s step and 9 steps from `voice_line.hpp`; 2 rows from the backlog per box, developer; 1 s fade engineering choice; ring 16 from `chat.hpp`).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise; no probe needed.
- [x] No playtest step; issue IDs: none.
- [x] New edges: `render:api` -> `game:voice_line` (render:api -> game allowed), `shell:voice_timers` -> `render:api`, `game` (allowed for shell), `shell:shell` -> `shell:voice_timers`; no cycle.
- [x] Blast radius filled in; the shared header is step 1 alone; size fits.
- [x] Simulation invariants hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
