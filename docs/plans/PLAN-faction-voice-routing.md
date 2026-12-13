# PLAN-faction-voice-routing: a voice line plays from its speaker's faction bank

Status: ready
Pair: normal
Backlog source: none (developer request in a planning session: a different voice per faction); fourth of the series voice-resample-sinc, faction-voice-standins, voice-banks, faction-voice-routing, faction-voice-keys
Concept sources: none (`docs/background/{deep,core,merc}.md` name the factions; the team-to-faction rule is `render/faction_style.hpp` `factionOfTeam`)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Every received voice line names the bank of the faction its speaker is drawn as: CORE for team 1, DEEP for team 2, MERC for every other team.
The faction comes from the same rule that picks the speaker's suit look, so voice and body always agree, and a dead speaker keeps their voice.
Until PLAN-faction-voice-keys loads a different pack per bank this changes nothing audible.

## Scope

- In: `voiceSpeakerTeam` and the bank in `voiceLineSound` (`session/voice_feed`); `localVoiceOutcome` passes the scores through; the three session call sites pass their published scoreboard rows; the `session -> render:faction_style` edge.
- Out: packs and config keys (PLAN-faction-voice-keys); any wire change (the team is resolved on the receiver; `k_voice_line` keeps its 6 call bytes); replays (they play no voice lines: no producer outside the three live sessions calls `voiceLineSound`).

## Current state

- `session/voice_feed.hpp` `voiceLineSound(delivery, agents, now_ns, epoch_ns)` (impl `voice_feed.cpp:24-45`): kind `k_voice_line`, line and placement from the call; when `agents` holds the speaker (`spawn.agent_id == delivery.speaker`), `source_id` and the body's position and velocity, otherwise none and zero vectors. Target `//src/unbound/session:voice_feed` (deps `:sound_feed`, `audio:sound_types`, `ui:voice_menu`, `world:chat`, `game:voice_line`, `game:voice_rules`, `state:agent`), 28 reverse deps.
- `session/local_voice.hpp:34-37` `localVoiceOutcome(admission, speaker, call, agents, now_ns, epoch_ns)`: for `k_said` its sound is `voiceLineSound(delivery, agents, now_ns, epoch_ns)`. Target `:local_voice`, 13 reverse deps.
- Call sites:
  - `session/client_session.cpp:987-989` `voiceLineSound(delivery, client ? client->state().agents : std::vector<PlayerState>{}, nowNs(), spool.live_epoch_ns)`.
  - `session/host_session.cpp:451-452` `voiceLineSound(delivery, host.state().agents, host_now_ns, spool.live_epoch_ns)`, right after `session_view.setStats(std::move(scores))` (line 444).
  - `session/local_session.cpp:523-525` `localVoiceOutcome(server.admitVoiceCall(...), k_ego_agent_id, voice_request->call, server.state().agents, now_ns, sound_epoch_ns)`.
- Each session holds a `SessionViewBuilder session_view` (`session/session_view.hpp`); `session_view.current().stats` is a `std::shared_ptr<std::vector<PlayerScore> const>`, never null (`shell/session_datums.hpp:375-376`), set by `setStats` from the server's rows: client `client_session.cpp:886-900` (`k_stats_batch`), host `host_session.cpp:441-444`, local `local_session.cpp:730` (`scoresFromServer`, `local_session.cpp:107-119`, every known id including the ego).
- `PlayerScore` (`render/session_types.hpp:33`, target `//src/unbound/render:api`) has `agent_id` and `team_id`, "0 = MERC; survives death, unlike the body's own" (line 46). `ScoreEntryData::team_id` (`net/messages.hpp:172-174`) says the same: the server's team for the agent, "so a team-grouped scoreboard groups dead players too, whose bodies carry no team_id".
- `render/faction_style.hpp` (target `//src/unbound/render:faction_style`, no deps, 97 reverse deps): `Faction { k_merc = 0, k_core = 1, k_deep = 2 }`, `k_faction_count = 3`, `factionIndex`, `factionOfTeam(team_id)` (1 to CORE, 2 to DEEP, every other value to MERC, including 0, 3, 4 and `k_spectator_team`).
- `scripts/dependency_rules.txt` lets `session` reach `render:api` and `render:timeline_marker` but not `render:faction_style`.
- After PLAN-voice-banks: `SoundEvent::voice_bank` and `k_voice_bank_count` (3) in `audio/sound_types.hpp`, bank numbering documented as `render::factionIndex`'s.

## Design

- Module `session` only, plus one rule line. New deps of `:voice_feed`: `//src/unbound/render:api` (for `PlayerScore`; `session -> render:api` is allowed) and `//src/unbound/render:faction_style` (new rule line `session -> render:faction_style` in `scripts/dependency_rules.txt`, beside the other `session -> render:*` lines).
- Team rule (`voiceSpeakerTeam`): the scoreboard row first, since it is the server's team and survives death; the body's `spawn.team_id` when no row names the speaker yet (a joiner's first stats batch can lag their first line); 0 otherwise. The bank is `render::factionIndex(render::factionOfTeam(team))`, the rule that draws the speaker's suit; there is no second team-to-faction table.
- `voice_feed.cpp` holds `static_assert(render::k_faction_count == k_voice_bank_count)`.
- Call sites pass `*session_view.current().stats`; the client keeps its `agents` argument as today.
- No wire, snapshot or replay change.

### Public API sketch

```cpp
// session/voice_feed.hpp

/// \brief The team `speaker`'s voice lines are voiced as: the team_id of the row of `scores`
///   whose agent_id == speaker; else the spawn.team_id of the agent of `agents` whose
///   spawn.agent_id == speaker; else 0. Pure.
/// \detail The row wins over the body, so a dead speaker (whose body carries no team) and a
///   speaker whose body disagrees with the server's row both take the row's team. With several
///   rows or agents for one id the first in order counts.
[[nodiscard]] std::uint8_t voiceSpeakerTeam(std::uint64_t speaker,
                                            std::vector<PlayerScore> const& scores,
                                            std::vector<PlayerState> const& agents);

/// \brief The one-shot a delivered voice line plays.
/// \detail kind k_voice_line, origin k_local, weapon k_none, voice_line = call.line,
///   voice_placement = call.placement, intensity 1, play_at now_ns, tape epoch epoch_ns,
///   reversed false, voice_bank = render::factionIndex(render::factionOfTeam(
///   voiceSpeakerTeam(delivery.speaker, scores, agents))): 1 (CORE) for team 1, 2 (DEEP) for
///   team 2, 0 (MERC) for every other team, including 0 and k_spectator_team. When `agents`
///   holds an agent with spawn.agent_id == delivery.speaker: source_id = speaker,
///   source_position and source_velocity its body's (toSoundVec3, toSoundVelocity); otherwise
///   no source_id and zero vectors (so it plays centred). Pure.
[[nodiscard]] SoundEvent voiceLineSound(VoiceDelivery const& delivery,
                                        std::vector<PlayerState> const& agents,
                                        std::vector<PlayerScore> const& scores,
                                        std::int64_t now_ns, std::int64_t epoch_ns);
```

```cpp
// session/local_voice.hpp

/// \brief What local play shows for `speaker`'s `call` given the server's `admission`. Pure.
/// \detail k_said: chat_line = voiceChatLine(delivery), chat_call = `call` and sound =
///   voiceLineSound(delivery, agents, scores, now_ns, epoch_ns), with delivery = {speaker, call}.
///   k_rate_limited and k_refused: unchanged.
[[nodiscard]] LocalVoiceOutcome localVoiceOutcome(GameServer::VoiceAdmission admission,
                                                  std::uint64_t speaker, VoiceCall const& call,
                                                  std::vector<PlayerState> const& agents,
                                                  std::vector<PlayerScore> const& scores,
                                                  std::int64_t now_ns, std::int64_t epoch_ns);
```

### Blast radius

- `//src/unbound/session:voice_feed`: 28 reverse deps; `:local_voice`: 13; `:client_session`, `:host_session`: 19 each; `:local_session`: 11. `render:faction_style` is read, not changed.
- Size: 9 files (`voice_feed.hpp/.cpp`, `local_voice.hpp/.cpp`, `client_session.cpp`, `host_session.cpp`, `local_session.cpp`, `session/BUILD.bazel`, `scripts/dependency_rules.txt`), 1 module, about 40 coder turns. The existing `voice_feed_test.cc` and `local_voice_test.cc` calls gain the scores argument (retargeted, listed).

### Derived data

None: no wire byte, snapshot version, replay format or map changes; MAP's `session` line names `voice_feed.hpp`'s new function (the orchestrator's edit).

## Acceptance criteria

- `session/voice_feed.hpp` declares `voiceSpeakerTeam` and the new `voiceLineSound` with the Doxygen of the sketch; `voice_feed.cpp` has the `static_assert` tying `render::k_faction_count` to `k_voice_bank_count`.
- `voiceLineSound` reaches the faction through `render::factionOfTeam` and `render::factionIndex`; no other team-to-bank table exists (outside `*_test.cc`, `grep -rn voice_bank src/unbound/session` shows one assignment).
- `localVoiceOutcome` takes `scores` and passes it on.
- `client_session.cpp`, `host_session.cpp` and `local_session.cpp` pass `*session_view.current().stats`.
- `scripts/dependency_rules.txt` has `session -> render:faction_style`; `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.
- `tools/run_tests.sh` is green.

## Test contract

`voiceSpeakerTeam` (tester, `session/voice_feed_test.cc`):
- Row only (no body): the row's team.
- Body only (no row): the body's `spawn.team_id`.
- Both, disagreeing: the row's team.
- Neither: 0.
- A row for another id and a body for another id: 0.
- Teams 0, 1, 2, 3 and `k_spectator_team` each come back unchanged from a row.

`voiceLineSound`:
- `voice_bank` per team: 1 gives the CORE bank (`render::factionIndex(render::Faction::k_core)`), 2 the DEEP bank, 0, 3 and `k_spectator_team` the MERC bank; state these through `render::factionIndex`, not as bare numbers.
- A dead speaker: no body in `agents`, a row with team 2: DEEP bank, no `source_id`, centred.
- The existing source, position, placement and timing cases still hold with an empty `scores`.

`localVoiceOutcome`: `k_said` with the ego's row on team 1 gives a sound with the CORE bank; `k_rate_limited` and `k_refused` still give no sound.

Smoke (extend `VoiceFeedSmokeTest`): the mixer holds the shazbot clip at three distinct levels in banks MERC, CORE and DEEP; a delivery from a speaker whose row says team 2 renders at the DEEP bank's level, and the same delivery with the row on team 1 renders at the CORE bank's level.

Do not test: the bank numbers as literals beyond `factionIndex`, the order of the call sites' arguments, the stats lag on a real client.

## Playtest steps

None in this plan: banks hold the same pack until PLAN-faction-voice-keys, whose step checks the voices per faction.

## Sequencing

1. `scripts/dependency_rules.txt` line; `:voice_feed` deps; `voiceSpeakerTeam` and the new `voiceLineSound` with the `static_assert`; `localVoiceOutcome`; the three call sites; existing voice-feed and local-voice tests retargeted to the new signatures. One commit; the tree builds and the gates pass.

Runs after PLAN-voice-banks merges (needs `SoundEvent::voice_bank`). Parallel with PLAN-faction-voice-keys (disjoint: that plan touches `config`, `app` and data, this one `session` and the rule file).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none new).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise; derived data listed.
- [x] Playtest steps: none (no audible change until the keys plan).
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] The new edge `session -> render:faction_style` is named and added to the rule file; `render:faction_style` has no deps, so no cycle.
- [x] Blast radius filled in; no shared header edited; fits the size limit.
- [x] Simulation invariants untouched (receiver-side presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
