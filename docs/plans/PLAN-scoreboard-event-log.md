# PLAN-scoreboard-event-log: SCORE column per mode, player-coloured names, and an event log

Status: ready
Backlog source: docs/backlog/misc-fixes-pre-twoplayer-test.md ("feature: scoreboard/hud")
Concept sources: csvs/unbound - gameplay.csv rows "score / general: scoring in game should teach score-affine players to fullfill their respective role rather than only reflect k/d ratio", "game-mode dependent: of course, in duelling, done damage and made kills matter, in objective-based ctf, e.g. dying means nothing."
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Sequence position: plan 3 of 7. Independent of plans 1–2 and 4–6 (touches `world/score_rules`, `world/match_event.hpp`, `physics/events.hpp`, `net/messages`, `server/game_server`, `server/game_host`, `app/session`, `ui/`, `render/hud*`, `app/main.cpp`'s HUD composition).

## Goal

The Tab scoreboard gets a right-most SCORE column whose formula depends on the mode (tdm: 100 per kill + 1 per 100 damage; ctf: 1000 per capture + 100 per return + 10 per kill), and flag columns only appear in ctf, so a beta tester sees what the mode rewards. Player names in every feed line are drawn in the player's own primary colour, and a new event log on the right mirrors the chat log with kills ("Y killed X with WEAPON"), knock-outs, flag grabs with speed, connects, disconnects and team joins — all derived from the sim/host event stream, never tallied in the render path.

## Scope

- In:
  - `world/score_rules.hpp` (`:score_rules`, pure leaf): `ScoreWeights`, `scoreWeightsFor(ScoringKind)`, `scoreFor(...)`.
  - `ScoreEntryData` / `PlayerScore` / `ScoreRow` gain `score`; `encodeStats`/`decodeStats` carry it; the host computes it per row from `modeRules().scoring`.
  - `ui/scoreboard_layout.hpp`: a column table with ids and a per-mode visibility rule (`visibleScoreboardColumns(ModeKind)`), score aggregated `k_sum`; `render/hud_common.hpp` `drawScoreboard(rows, mode, w, h)` draws only the visible columns, SCORE right-most.
  - Event stream: `DamageEvent`/`DeathEvent` gain a cause (`DamageSource` + `ProjectileKind`); `MatchEventKind` gains `k_kill`, `k_player_joined`, `k_player_left`, `k_team_joined`; `MatchEventData` gains `detail` (u8) and `value` (i32); `k_match_event` wire updated; server emits `k_kill` (with weapon) and fills `value` = grab speed for `k_flag_taken`; host emits joined/left; every `assignTeam` success emits `k_team_joined`.
  - `ui/event_log.hpp`: `TextSegment`, `eventLogLineFor(...)`; `ui/flag_announcement.hpp` returns segments too (name segment marked).
  - HUD: new `HudElementType::k_eventlog` (default line top-right, mirror of `chat`), `HudState::event_log`, `HudAnnouncement` carries segments; `drawEventLogElement`, `drawAnnounceElement` colour name segments in the player's roster colour.
  - main.cpp composes `event_log` from `MatchViewState::events` + roster (as it already composes announcements); the session's event ring holds enough for a kill feed.
- Out (non-goals and follow-ups):
  - The richer score function (damage weighting per role, high-speed grabs/returns) — the draft says later; `scoreWeightsFor` is the one seam.
  - Server-browser summary; stats persistence; pruning `m_stats`.
  - Kill/death *sounds* (ISSUES "Kill/death sounds") — the new `DeathEvent` cause enables it; not wired here.
  - Chat overlay itself (unchanged except that the sender-name colouring already exists).
  - HUD editor (browser) support for the new element beyond what the grammar gives for free.

## Current state

- `physics/events.hpp`: `DamageEvent{source_owner, target_agent, amount, position, velocity, impactor_mass}`, `DeathEvent{killer, victim}` (killer = source of the last damage this tick, == victim for self/environment; `physics/world_step.cpp:565–577`), `FlagEvent{kind, agent, flag_team, agent_team}`.
- `server/game_server.hpp`: `PlayerStats{kills, deaths, damage_dealt, damage_taken, top_speed_mm_s, captures, returns}`; `matchEvents()` (`game_server.cpp:264–740`, flag events at 624–636); `teamScores()`; `modeRules()`.
- `server/game_host.hpp/.cpp`: `scores()` builds `ScoreEntryData`; roster dirty on identity attach (`:372`), `k_player_info` (`:414`), `releaseJoiner` (`:546–605`); team requests `:445/:459`; `postLocalChat`, `matchEvents()` forwarded; `k_match_event` sent reliably per joiner.
- `net/messages.hpp`: `ScoreEntryData`, `MatchEventData` (`world/match_event.hpp`, kinds 0–7), `encodeMatchEvent`/`decodeMatchEvent` (rejects unknown kind).
- `app/session.hpp`: `PlayerScore`, `MatchViewState{..., events (MatchEventTag: event + received_at_ns), local_agent_id, local_team}`; `PlayerTag{agent_id, name, color_r/g/b, ...}`.
- `render/view_state.hpp`: `ScoreRow` (name, team_id, 7 stats), `HudAnnouncement{text, tone, alpha}`, `HudState::announcements`, `HudState::local_team`. `ui/scoreboard_layout.hpp`: `k_scoreboard_columns` (7 columns with aggregate), `layoutScoreboard`. `render/hud_common.cpp:101–200` `drawScoreboardStatCells`/`drawScoreboard`. `ui/flag_announcement.hpp`: `flagAnnouncementFor` (texts pinned), `announcementAlpha`. `render/hud_layout.hpp`: `HudElementType` (incl. `k_chat`, `k_announce`), `defaultHudLines()` (`hud_layout.cpp:1033–1146`: chat top-left (16, 212) 520×240; announce top 200 px, font 20).
- `app/main.cpp`: chat overlay `:2252–2300` (roster lookups `name_for`, `team_of_sender`, sender colour), scoreboard join `:2889`, announcements built from `match_buffer` events via `flagAnnouncementFor`.
- ISSUES "Per-mode scoreboard columns and total score" (this plan closes it); "CTF HUD leftovers" (a) colour word — untouched; debt-critic 2026-09-15 (e) captures/returns in every mode — closed by this plan.

## Design

### Score rules (`world/score_rules.hpp`, deps `world:game_mode` only)

```cpp
struct ScoreWeights { std::int64_t per_kill; std::int64_t per_100_damage; std::int64_t per_capture; std::int64_t per_return; };
```
- `scoreWeightsFor(ScoringKind::k_captures)` = {10, 0, 1000, 100}; every other `ScoringKind` = {100, 1, 0, 0} (developer decision 2026-09-15: the tdm formula everywhere that is not ctf).
- `scoreFor(kills, damage_dealt, captures, returns, w)` = `w.per_kill*kills + w.per_100_damage*(damage_dealt/100) + w.per_capture*captures + w.per_return*returns` (integer division; damage is hitpoints).
- The host fills `ScoreEntryData::score = scoreFor(stats..., scoreWeightsFor(m_server.modeRules().scoring))` in `GameHost::scores()`; local play's `runPhysicsThread` does the same where it builds `PlayerScore`s. The client never recomputes.

### Scoreboard columns

- `ui/scoreboard_layout.hpp`: `enum class ScoreboardColumnId { k_kills, k_deaths, k_damage_dealt, k_damage_taken, k_top_speed, k_captures, k_returns, k_score }`; `ScoreboardColumn` gains `id` and `bool ctf_only`; `k_scoreboard_columns` has 8 entries, `k_score` last, `k_sum`; `captures`/`returns` are `ctf_only`. `visibleScoreboardColumns(ModeKind mode)` → the columns with `!ctf_only || mode == k_ctf`, table order. `ScoreboardTotals` gains `score`.
- `drawScoreboard(rows, ModeKind mode, w, h)`: header labels per id ("K", "D", "DMG", "TAKEN", "TOP", "CAP", "RET", "SCORE"); one ImGui column per visible column; the totals row uses `ScoreboardTotals` by id. Both backends pass `scene.match ? scene.match->mode : ModeKind::k_roam` (the `FrameScene`/`MatchHudView` already carries the mode — coder confirms the field; if absent, add `ModeKind mode` to `MatchHudView`).
- Rows sorted by `score` desc, then kills, then damage (replaces kills-then-damage).

### Event stream causes

- `physics/events.hpp`: `enum class DamageSource : uint8_t { k_projectile, k_explosion, k_melee, k_environment }`; `DamageEvent` gains `DamageSource source` and `ProjectileKind kind` (meaningful for projectile/explosion; every emitter sets it — `resolveProjectileCollisions`, `applyExplosionForce`, `resolveMeleeHits` (k_melee), any out-of-bounds/fall damage (k_environment; coder greps `applyDamage(` callers). `DeathEvent` gains `DamageSource cause; ProjectileKind kind;` copied from the attributed last damage; a death with no damage event this tick (cannot happen per the block's own comment, but keep the default) → `k_environment`.
- `world/match_event.hpp`: kinds `k_kill = 8` (subject = victim, other = killer, `winner_team` = killer's team, `detail` = `k_kill_detail_melee` (250) / `k_kill_detail_environment` (251) / the raw `ProjectileKind` byte; `value` unused), `k_player_joined = 9` (subject = the agent id; `value` unused), `k_player_left = 10`, `k_team_joined = 11` (subject = agent, `winner_team` = the team, 255 for spectate). `MatchEventData` gains `std::uint8_t detail = 0; std::int32_t value = 0;`. `k_flag_taken` fills `value` = the grabber's speed at the event tick (`|velocity|` mm/s, from `state().agents` by id, 0 if not found).
- `GameServer::tick` → `advanceMatchPhase` (or the flag block at `game_server.cpp:624`) emits `k_kill` for every `DeathEvent` (self-kill: `other == subject`, `detail = 251`). `assignTeam`/`assignAutoTeam`/`assignSpectator` success emits `k_team_joined` into `m_match_events` (they run between ticks; push into the vector the *next* `tick()` publishes — coder: `m_match_events` is cleared at the top of `tick()`; add a `m_pending_match_events` appended after the clear).
- `GameHost`: emits `k_player_joined` the tick a joiner's roster entry first has both an id and an identity (`:372` / `:414`), `k_player_left` in `releaseJoiner`; these go through the same `k_match_event` reliable send and the host's own local list (`matchEvents()` of the host returns server events + host events of this tick).
- Wire: `encodeMatchEvent` appends `u8 detail`, `i32 value`; decode rejects `kind > 11`.

### Event-log text (`ui/event_log.hpp`, deps `render:api` (for `AnnouncementTone`), `world:match_event`, `world:game_mode`, `physics:types` for `ProjectileKind` names)

```cpp
struct TextSegment { std::string text; std::uint64_t agent = 0; };  // agent != 0 → draw in that player's colour
struct EventLogLine { std::vector<TextSegment> segments; AnnouncementTone tone; };
```
- `eventLogLineFor(event, viewer_team, name_of(subject), name_of(other), team_of(subject), team_of(other), flag_team_name, speed_unit)` → optional. Texts (exact):
  - `k_kill`, killer ≠ victim: `[{killer}] killed [{victim}] with {weapon}`; tone `k_good` if killer's team == viewer_team (numbered) or killer == viewer, `k_bad` if victim's team == viewer_team, else neutral. `weapon` = `killWeaponName(detail)`: 250 → "melee", 251 → "the world", else `projectileKindName(kind)` (add `projectileKindName` to `physics/projectile_kind.hpp` if no name table exists: "chaingun", "disc", "grenade", "mortar", "rail slug", "pistol", "mine", "ball" — one source; the HUD's existing weapon names are per `WeaponType`, not per kind, so this is a new leaf, not a duplicate).
  - `k_kill`, killer == victim or detail 251: `[{victim}] k.o.'d out` (the draft's "k-ed out"), tone `k_bad` if victim on viewer's team, else neutral.
  - `k_flag_taken`: `[{name}] grabbed the {your|enemy|<colour>} flag with {speed}` where speed is formatted through `render::SpeedUnit` (km/h default, integer); tone as `flagAnnouncementFor`.
  - `k_flag_returned` / `k_flag_captured`: `[{name}] returned/captured the {your|enemy|<colour>} flag` (timed return: `the {..} flag returned`), tones as `flagAnnouncementFor`.
  - `k_player_joined`: `[{name}] connected`; `k_player_left`: `[{name}] disconnected`; `k_team_joined`: `[{name}] joined {team name}` (spectate: `[{name}] is spectating`); all neutral.
  - Round kinds (0–4) → nullopt (the banner shows them).
- `flagAnnouncementFor` returns `FlagAnnouncement{ std::vector<TextSegment> segments; tone }` with the name as its own segment (`agent = event.subject_agent`); the concatenated text stays exactly what the current tests pin.
- Constants: `k_event_log_max_visible = 8`, hold/fade reuse `render::k_chat_line_hold_s` (12 s) / `k_chat_line_fade_s` (3 s) via `announcementAlpha`-style helper `eventLogAlpha(age_s)`.

### HUD

- `render/hud_layout.hpp`: `HudElementType::k_eventlog` ("eventlog"); default line: anchor `k_top_right`, offset (16, 212), width 520, height 240, font 16 — the mirror of `chat`. Parser/serializer/tests updated.
- `render/view_state.hpp`: `struct HudTextSegment { std::string text; std::optional<RenderColor> color; }` (or the existing colour type used by `ScoreRow` consumers — coder picks `RenderColor` from `renderer_api.hpp` if `view_state` may name it; otherwise three `uint8_t`s); `HudAnnouncement` becomes `{ std::vector<HudTextSegment> segments; tone; alpha }`; `HudState::event_log` (`std::vector<HudAnnouncement>`, newest first). `HudStateInput` mirrors it.
- `render/hud.cpp`: `drawEventLogElement` (gated like `chat` would be: `gameplay_hud || world_hud` — a spectator sees the log), lines newest at the top inside the rect, each segment drawn left-to-right, name segments in their colour, other segments in the tone colour, 1 px halo, alpha from the line; `drawAnnounceElement` uses the same segment drawer, centred.
- `app/main.cpp`: where announcements are built, also build `event_log` lines: for each `MatchEventTag` in `match.events` (oldest→newest), `eventLogLineFor(...)` with `name_for`/`team_of_sender`-style roster lookups, colour = the roster `PlayerTag` colour (bots: the bot's team colour; unknown: white), alpha by age; keep the newest 8 with alpha > 0.
- `app/session.cpp`: the match-event ring published on `MatchViewState::events` retains the last `k_match_event_ring = 32` events (coder checks the current cap and raises it if lower).

### Numbers

| Constant | Value | Source |
|---|---|---|
| tdm weights | 100 / kill, 1 / 100 dmg | draft |
| ctf weights | 1000 / capture, 100 / return, 10 / kill | draft |
| non-ctf modes | tdm weights | developer 2026-09-15 |
| `k_event_log_max_visible` | 8 | engineering |
| eventlog default rect | top-right (16, 212) 520×240, font 16 | mirror of `chat` (draft "mirror to chat log") |
| `k_kill_detail_melee/_environment` | 250 / 251 | engineering (above every `ProjectileKind`) |
| `k_match_event_ring` | 32 | engineering |

### Public API sketch

```cpp
// world/score_rules.hpp
/// \brief The per-mode score weights; `per_100_damage` applies to `damage_dealt / 100`.
struct ScoreWeights { std::int64_t per_kill; std::int64_t per_100_damage; std::int64_t per_capture; std::int64_t per_return; };
/// \brief `k_captures` → {10, 0, 1000, 100}; every other kind → {100, 1, 0, 0}. Pure.
[[nodiscard]] constexpr ScoreWeights scoreWeightsFor(ScoringKind scoring);
/// \brief `w.per_kill*kills + w.per_100_damage*(damage_dealt/100) + w.per_capture*captures +
///   w.per_return*returns`, integer arithmetic. Pure; negative inputs are a programming error.
[[nodiscard]] constexpr std::int64_t scoreFor(std::int64_t kills, std::int64_t damage_dealt,
                                              std::int64_t captures, std::int64_t returns,
                                              ScoreWeights w);

// ui/scoreboard_layout.hpp
enum class ScoreboardColumnId : std::uint8_t { k_kills, k_deaths, k_damage_dealt, k_damage_taken, k_top_speed, k_captures, k_returns, k_score };
struct ScoreboardColumn { ScoreboardColumnId id; field ptr; total ptr; ScoreboardAggregate aggregate; bool ctf_only; };
/// \brief The columns to draw for `mode`, in table order: all eight for `k_ctf`, the six
///   non-`ctf_only` ones otherwise; `k_score` is always last. Pure.
[[nodiscard]] std::vector<ScoreboardColumn> visibleScoreboardColumns(ModeKind mode);
/// \brief Sort key for the board: score desc, then kills desc, then damage_dealt desc, then name.
[[nodiscard]] bool scoreRowBefore(ScoreRow const& a, ScoreRow const& b);

// ui/event_log.hpp
struct TextSegment { std::string text; std::uint64_t agent = 0; };
struct EventLogLine { std::vector<TextSegment> segments; AnnouncementTone tone = AnnouncementTone::k_neutral; };
/// \brief Names/teams the line builder needs, resolved by the caller from the roster.
struct EventActors { std::string_view subject_name; std::string_view other_name; std::uint8_t subject_team; std::uint8_t other_team; std::string_view flag_team_name; };
/// \brief The event-log line for `event` seen by `viewer` (id + team), or nullopt for round
///   kinds 0–4. Texts and tones per Design "Event-log text"; the acting player names are
///   their own segments carrying the agent id. Pure.
[[nodiscard]] std::optional<EventLogLine> eventLogLineFor(MatchEventData const& event,
    std::uint64_t viewer_agent, std::uint8_t viewer_team, EventActors const& actors,
    render::SpeedUnit speed_unit);
/// \brief "melee" for 250, "the world" for 251, else `projectileKindName(kind)`. Pure.
[[nodiscard]] std::string_view killWeaponName(std::uint8_t detail);
/// \brief 1 until `k_chat_line_hold_s`, linear to 0 over `k_chat_line_fade_s`, negative age = 0.
[[nodiscard]] constexpr double eventLogAlpha(double age_s);
```

`GameServer`: no new public function; `matchEvents()` doc lists the new kinds. `GameHost::matchEvents()` doc: server + host-level events. `drawScoreboard(std::vector<ScoreRow> const&, ModeKind, int, int)`.

## Acceptance criteria

- `ScoreRow::score` is authoritative (host/local session computes; client never recomputes); the board shows SCORE right-most in every mode; CAP/RET only in ctf.
- tdm: a kill shows +100, 250 damage shows +2; ctf: a capture +1000, a return +100, a kill +10 — visible on the Tab board within the stats cadence.
- Event log element exists in `defaultHudLines()`, top-right, and draws the lines from `HudState::event_log` newest first, names in player colour.
- `k_kill` lines name the weapon; a self-kill or environment death reads "k.o.'d out"; grabs show the speed in the configured unit; connect/disconnect/team-join lines appear on every client including the host.
- Announce feed names are player-coloured; the concatenated announce texts are unchanged.
- `k_match_event` decode rejects kind > 11; round-trips `detail`/`value`.
- `bazel test //...` green; `replay_test` unchanged (events are a side channel; `DamageEvent` growth changes no state).

## Test contract

- `scoreWeightsFor`/`scoreFor`: the two weight sets; damage 99 → 0, 100 → 1, 250 → 2; all-zero → 0; ctf: 1 cap + 1 ret + 1 kill = 1110.
- `visibleScoreboardColumns`: ctf → 8 ids in order ending `k_score`; roam/tdm/duel/slice_wars → 6 ids, no captures/returns, ending `k_score`. `layoutScoreboard` totals include `score` as a sum. `scoreRowBefore` ordering on ties.
- `eventLogLineFor`: one case per kind × viewer relation (own team / enemy / teamless viewer): assert the concatenated text and the tone and that the name segments carry the right agent ids; round kinds → nullopt; `k_flag_taken` value 22 222 mm/s → "80 km/h" (km/h) and the mph text for `k_mph`; detail 250/251 and a projectile kind → `killWeaponName`.
- `flagAnnouncementFor`: existing text expectations unchanged after concatenation; the name segment has `agent == subject_agent`.
- Serialization: `encodeMatchEvent`/`decodeMatchEvent` round-trip for kinds 8–11 with detail/value; `encodeStats` round-trips `score`.
- `GameServer`: a scripted kill produces exactly one `k_kill` with the victim as subject, the killer's team, and the weapon detail of the projectile kind used; a suicide → `other == subject`, detail 251; `assignTeam` success → one `k_team_joined` on the next tick; a flag grab's `value` equals the grabber's speed that tick.
- `GameHost` (net_session_test): a joiner's identity + spawn → one `k_player_joined` reaches the other client; disconnect → `k_player_left`.
- HUD: `parseHudLayout`/`serialize` round-trip of an `eventlog` line; `defaultHudLines` contains one.
- Smoke: `net_session_test` — host + client in tdm; the client kills a bot; the client's decoded stats show `score == 100 + damage/100` for it and the client receives the `k_kill` event.
- Must not be tested: pixel positions, colours, the ring size, exact fade timing.

## Playtest steps

1. `./play --host` + a second machine `--connect`, tdm, 2 bots. Tab: columns K D DMG TAKEN TOP SCORE; a kill adds 100 plus damage/100. No CAP/RET columns.
2. Switch to ctf (`dangerous_crossing_t2`): CAP and RET appear left of SCORE; a capture adds 1000.
3. Right side, mirrored to chat: "You killed bot_medium with disc", the names in the players' own colours even when the line is green/red; a grab line shows "… with 143 km/h".
4. The joiner connecting shows "<name> connected" on the host; picking a team shows "<name> joined blue"; closing the client shows "<name> disconnected" within a few seconds.
5. Wrong: names in the tone colour; a kill line without a weapon; the log covering the minimap (it must sit under the top-right elements like chat sits under the minimap).

## Sequencing

1. `world/score_rules.hpp` + test; `ScoreEntryData/PlayerScore/ScoreRow::score`; `encodeStats`; host/local session fill it. Green.
2. `ui/scoreboard_layout.hpp` columns + `drawScoreboard(mode)` + both backends' call sites; row sort. Green.
3. `physics/events.hpp` causes + every emitter; `world/match_event.hpp` new kinds/fields + wire; `GameServer` kill/team events + grab speed; `GameHost` joined/left. Tests. Green.
4. `ui/event_log.hpp` + `flag_announcement` segments + tests; `HudTextSegment`/`HudAnnouncement`/`HudState::event_log`; `k_eventlog` element + default line; drawers; main.cpp composition; session ring size.

Disjoint from plans 1, 2, 5, 6. Shares `server/game_host.cpp` chat paths with plan 4 only at different functions — run 3 before 4.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md (`ui` → `render:api`, `world`, `physics:types` are allowed today; `world:score_rules` → `world:game_mode`).
- [x] Simulation invariants hold: events are a side channel; no state change; score computed server-side from stats.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
