# PLAN-flag-alarm: a double siren when your flag leaves its stand

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-sound-effects.md (series `docs/plans/PLAN-RUNWAY-musical-sound-effects.md`, piece MS-4; branch `feature/musical-sound-effects`), the line "add short double alarm sirene sound if own flag is taken (uiu uiu)"
Concept sources: none (`guidance/` has no sound rows).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

When an enemy takes your team's flag from its stand, you hear a short double siren ("uiu uiu") instead of the grab swoosh, so you know without reading the feed that the base needs defence.
Decided with the developer (26-12-17): only a take from the stand (`k_flag_taken` detail 0) sounds the alarm, and it replaces the swoosh for the flag's team; a pick-up from the ground (detail 1) or a catch (detail 2) keeps the swoosh; enemies, spectators and a free replay camera always hear the swoosh.

## Scope

- In: `SoundKind::k_flag_alarm` and its recipe; a team-aware `flagCueFor`; one shared team rule `agentTeam` (the rule `voiceSpeakerTeam` already uses); the listener's team on the local, host, joiner and replay paths.
- Out: any change to the swoosh, drop or fanfare recipes; an alarm for a returned, dropped or captured flag; a volume key; HUD changes; the wire (the receiver decides, the event already carries the flag's team).

## Current state

- `src/unbound/audio/sound_types.hpp` (`//src/unbound/audio:sound_types`, 132 dependents): `enum class SoundKind` ends `…, k_voice_line, k_buckler_block, k_hit_blocked`.
- `src/unbound/audio/sound_cues.{hpp,cpp}`: `cueRecipe` switches over every kind (`k_flag_grab` a 300 → 3000 Hz noise swoosh, `k_flag_capture` a four-note fanfare); `isPositional` returns false for the flag cues and true in its `default`; `voiceClass` maps flag cues and `k_voice_line` to `VoiceClass::k_announcer`. `sound_mixer.cpp` scales only hit, kill, hurt and voice kinds by `SoundKindVolumes`; `spatial.cpp` and `voice_budget.cpp` do not switch over flag kinds.
- `src/unbound/session/sound_feed.{hpp,cpp}` (`:sound_feed`, 70 dependents): `flagCueFor(MatchEventData const&)`: `k_flag_taken` → `k_flag_grab`, `k_flag_dropped` → `k_flag_drop`, `k_flag_captured` → `k_flag_capture`, else nullopt. Callers: `session_sounds.cpp:167` (`pushAuthoritativeFeedback`, local play and the listen host), `client_session.cpp:944` (the joiner), `sound_feed.cpp:435` (`recordedSounds`, inside `playbackSoundEvents`, replays).
- `unbound/game/match_event.hpp`: `k_flag_taken`: `winner_team` = the flag's own team, `detail` 0 from the stand, 1 picked up from the ground, 2 caught in the air.
- `src/unbound/session/voice_feed.{hpp,cpp}` (depends on `:sound_feed`): `voiceSpeakerTeam(speaker, scores, agents)`: the `team_id` of the first `PlayerScore` row with that `agent_id`, else the `spawn.team_id` of the first agent with that id, else 0 (a dead player keeps the row's team). `PlayerScore` is `src/unbound/render/session_types.hpp` (`//src/unbound/render:api`); `team_id` 0 is MERC.
- `src/unbound/world/team_palette.hpp` (`//src/unbound/world:team_palette`): `isNumberedTeam(t)` = `1 <= t <= k_max_teams`; `unbound/game/game_mode.hpp` `k_spectator_team` = 255. The UI's own-flag rule (`ui/event_log.hpp` `detail::flagTone`) is "viewer on a numbered team equal to the flag's team".
- Scores at the callers: `host_session.cpp:452` and `local_session.cpp:563` already pass `*session_view.current().stats` to `voiceLineSound`; `client_session.cpp:987` too; `session_feed.cpp:394-396` reads `view->current().stats` (empty when null) after `playbackSoundEvents` for `playbackVoiceSounds`.
- Joiner identity: `joiner_link.local_id` (`k_unspawned_agent_id` before spawning); replay viewer: `reader.viewerAt(position)` (nullopt for a free camera).
- Playtest: P-AUD-09 "Flags (ctf, map with stands): grab, drop (die carrying), throw, capture. Rising swoosh, falling swoosh (also for a throw), fanfare, all centred." stays true (it is the grabber's view). Next free ID P-AUD-22.

## Design

Two modules: audio (the kind and its recipe) and session (who hears it). No new dependency edge between modules (`session -> render:api`, `session -> world` exist in `scripts/dependency_rules.txt`); new target deps of `:sound_feed`: `//src/unbound/render:api`, `//src/unbound/world:team_palette`; of `:session_sounds`: `//src/unbound/render:api` (its header names `PlayerScore`).

**Audio.** `SoundKind::k_flag_alarm` appended after `k_hit_blocked`. `cueRecipe`: fixed (weapon, intensity, origin ignored). `isPositional` false. `voiceClass` `k_announcer`. Plays at volume 1 (no `SoundKindVolumes` field).
Recipe (tuning values, not contract): two calls, each a rise and a fall; a call is a square wave through a 3000 Hz low-pass, rising 600 → 1200 Hz over 120 ms (attack 5 ms, hold 115 ms, decay 30 ms), then a second layer delayed 120 ms falling 1200 → 600 Hz over 120 ms (attack 5, hold 115, decay 40); the second call is the same two layers delayed 330 ms more. Recipe gain 0.22, `nominal_hz` 600. Four layers, length 330 + 120 + 5 + 115 + 40 = 610 ms.

**Session.**
- `agentTeam(agent, scores, agents)` in `sound_feed.hpp`: exactly `voiceSpeakerTeam`'s rule, which becomes a one-line call to it (its contract text unchanged).
- `flagCueFor(event, listener_team)`: `k_flag_alarm` when `event.kind == k_flag_taken`, `event.detail == 0`, `isNumberedTeam(listener_team)` and `listener_team == event.winner_team`; otherwise today's mapping. One predicate, used by every path (the client mirrors nothing the server decides; all three paths call this one function).
- Listener team per path:
  - `pushAuthoritativeFeedback` gains `std::vector<PlayerScore> const& scores` (after `match_events`); team `agentTeam(k_ego_agent_id, scores, world.agents)`. Callers `local_session.cpp:824` and `host_session.cpp:490` pass `*session_view.current().stats`.
  - Joiner (`client_session.cpp:944`): `agentTeam(joiner_link.local_id, *session_view.current().stats, client ? client->state().agents : std::vector<PlayerState>{})`.
  - Replay: `playbackSoundEvents` gains `std::vector<PlayerScore> const& scores` after `agents`; team `viewer ? agentTeam(*viewer, scores, agents) : 0`. `session_feed.cpp` moves its `stats`/`no_scores`/`scores` lines above the call and passes `scores`; the `SessionFeed` Doxygen in `session_feed.hpp` (step 3, the `playbackSoundEvents(` sentence) names the new argument ("the view's stats after step 2 (empty when null)").
- If `PLAN-cue-board.md` has landed: `tools/cue_board/board.cpp` file set 4 gains `cue_flag_alarm.wav` (after `cue_hit_blocked.wav`).

### Public API sketch

```cpp
// src/unbound/audio/sound_types.hpp, enum class SoundKind, after k_hit_blocked:
    k_flag_alarm,  ///< the listener's own flag was taken from its stand: plays instead of
                   ///< k_flag_grab for the flag's team (session/sound_feed.hpp flagCueFor)

// src/unbound/audio/sound_cues.hpp, cueRecipe's \detail gains:
///   - k_flag_alarm: fixed (weapon, intensity and origin ignored); differs from every other
///     kind's recipe; at least two layers rising (end_hz > start_hz) and at least two falling
///     (end_hz < start_hz); two rising layers whose delay_ms differ by at least 250 (the second
///     call); 500 ms < recipeDurationNs <= 1000 ms.
// isPositional's \detail: k_flag_alarm joins the kinds that are never placed (false).
// voiceClass's \brief: k_flag_alarm -> k_announcer, with the flag cues.

// src/unbound/session/sound_feed.hpp
/// \brief The team `agent` is counted on: the team_id of the first row of `scores` whose
///   agent_id == agent; else the spawn.team_id of the first agent of `agents` whose
///   spawn.agent_id == agent; else 0. Pure.
/// \detail The row wins over the body, so a dead player (whose body carries no team) and a
///   player whose body disagrees with the server's row both take the row's team. The one home of
///   this rule: voiceSpeakerTeam and the flag alarm's listener read it.
[[nodiscard]] std::uint8_t agentTeam(std::uint64_t agent, std::vector<PlayerScore> const& scores,
                                     std::vector<PlayerState> const& agents);

/// \brief The flag cue of `event` for a listener on `listener_team`: k_flag_taken ->
///   k_flag_alarm when event.detail == 0 (taken from the stand), listener_team is a numbered
///   team (1..k_max_teams, world/team_palette.hpp isNumberedTeam) and listener_team ==
///   event.winner_team (the flag's own team); every other k_flag_taken -> k_flag_grab;
///   k_flag_dropped -> k_flag_drop (dropped or thrown); k_flag_captured -> k_flag_capture; every
///   other kind -> nullopt. Pure.
/// \detail MERC (0), the spectator sentinel and any team above k_max_teams never hear the alarm.
[[nodiscard]] std::optional<SoundKind> flagCueFor(MatchEventData const& event,
                                                  std::uint8_t listener_team);

/// playbackSoundEvents: new parameter `std::vector<PlayerScore> const& scores` after `agents`;
///   its \detail: "each k_match_event datagram's flagCueFor(event, listener team) cue, the
///   listener team being agentTeam(*viewer, scores, agents) when viewer is set, else 0".

// src/unbound/session/session_sounds.hpp
/// pushAuthoritativeFeedback: new parameter `std::vector<PlayerScore> const& scores` after
///   `match_events`; its \brief: "per match event, its flagCueFor(event,
///   agentTeam(k_ego_agent_id, scores, world.agents)) cue".
```

### Blast radius

- `sound_types.hpp` (`//src/unbound/audio:sound_types`): 132 dependents. One enumerator, in step 1 with the audio switches only (the enum, `cueRecipe`, `isPositional`, `voiceClass`), so the large rebuild happens once.
- `sound_feed.hpp` (`//src/unbound/session:sound_feed`): 70 dependents; `session_sounds.hpp` (`:session_sounds`): 28; `voice_feed.cpp` and `session_feed.hpp` (doc only).
- Files: `sound_types.hpp`, `sound_cues.hpp`, `sound_cues.cpp`, `sound_feed.hpp`, `sound_feed.cpp`, `session/BUILD.bazel`, `session_sounds.hpp`, `session_sounds.cpp`, `local_session.cpp`, `host_session.cpp`, `client_session.cpp`, `session_feed.hpp`, `session_feed.cpp`, `voice_feed.cpp` (14, most a one-line change; `tools/cue_board/board.cpp` as a 15th when MS-0 is in). Two modules, about 60 coder turns.

### Derived data

None: no wire, record format, snapshot or kernel change. Replays recorded before play the alarm too (the receiver decides from the recorded event).

## Acceptance criteria

- `SoundKind::k_flag_alarm` exists after `k_hit_blocked`; `cueRecipe`, `isPositional` and `voiceClass` document and handle it as in the sketch.
- `flagCueFor` takes the listener team and every call site in `src/` passes one computed by `agentTeam` (or 0 for a replay without viewer); `git grep -n 'flagCueFor(' src` shows no one-argument call.
- `voiceSpeakerTeam`'s body is a call to `agentTeam`; its Doxygen is unchanged.
- `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

`cueRecipe` (k_flag_alarm): the sketch's relations (two rising and two falling layers, the 250 ms call gap, duration in (500, 1000] ms, differs from every other kind's recipe at default fields); equal recipe for every weapon, intensity −1/0.5/2 and both origins; layers ≤ `k_max_synth_layers`.
`isPositional(k_flag_alarm, any listener)`: false. `voiceClass(k_flag_alarm)`: `k_announcer`.
`agentTeam`: row present → its team (also when a body with another team exists); no row, body present → body's team; neither → 0; two rows for one id → the first; empty inputs → 0.
`voiceSpeakerTeam`: the existing cases pass unchanged.
`flagCueFor(event, team)`:
- `k_flag_taken`, detail 0: team equal to `winner_team` for each numbered team 1..k_max_teams → `k_flag_alarm`; a different numbered team → `k_flag_grab`; listener 0 with `winner_team` 0 → `k_flag_grab`; listener `k_spectator_team` with `winner_team` 255 → `k_flag_grab`; listener k_max_teams + 1 equal to `winner_team` → `k_flag_grab`.
- `k_flag_taken`, detail 1 and 2, own team → `k_flag_grab`.
- `k_flag_dropped` and `k_flag_captured`, own team and other team → `k_flag_drop` / `k_flag_capture`.
- `k_flag_returned`, `k_kill`, `k_round_start` → nullopt.
`pushAuthoritativeFeedback`: a world whose ego (k_ego_agent_id) is on team 1 (by its score row, body absent) and a `k_flag_taken` detail 0 with `winner_team` 1 queues `k_flag_alarm` and no `k_flag_grab`; `winner_team` 2 queues `k_flag_grab`.
`playbackSoundEvents`: a recorded `k_match_event` `k_flag_taken` detail 0 of team 2 inside the tape window: viewer with a score row on team 2 → `k_flag_alarm`; viewer on team 1 → `k_flag_grab`; viewer nullopt → `k_flag_grab`.
Do not test: the recipe's frequencies, gains and exact timings beyond the sketch's relations.
Smoke: `pushAuthoritativeFeedback` as above into a `SoundQueue`, then the queued event through a `SoundMixer` renders non-silent output.

## Playtest steps

- P-AUD-22 Own-flag alarm: headphones, default volumes, `./play --host`, `game_mode = ctf`, `bots = 6`, a map with flag stands, 3D first person. Stay near your own stand until a bot takes your flag from it: a short double "uiu uiu" siren (two rising-and-falling calls, under 1 s in all), centred, and no rising swoosh with it. Then take the enemy flag from its stand yourself: the rising swoosh, no siren. Kill the bot carrying your flag and let another bot pick it up from the ground: the swoosh, no siren. Repeat the first case as a joiner (`./play --connect 127.0.0.1` on the defending team) and in a replay of the match from your own view (`./play --replay replays/<file>`): the siren where it played live. Wrong: a siren when you take the enemy flag, or on a ground pick-up, or no siren on a stand take. Over-corrected: a siren that masks gunfire and blasts at 10 m, or lasts longer than a second.

Supersedes none (P-AUD-09 stays: it is the grabber's swoosh).

## Sequencing

1. Audio: `sound_types.hpp` enumerator; `sound_cues.hpp` Doxygen; `sound_cues.cpp` recipe and the `isPositional`/`voiceClass` cases. `bazel build //src/unbound/audio:all`.
2. Session: `agentTeam` in `sound_feed.{hpp,cpp}` and its BUILD deps; `voiceSpeakerTeam` delegating; `flagCueFor` with the team; `playbackSoundEvents` and `pushAuthoritativeFeedback` signatures; the five call sites; `session_feed.hpp` Doxygen. `bazel build //...`.
3. If `tools/cue_board` exists on the branch: its `cue_flag_alarm.wav` entry.
May run beside `PLAN-synth-instruments.md` and `PLAN-cue-board.md` (step 3 aside, disjoint files). Not beside MS-2 (both edit `sound_cues.cpp`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim code).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
