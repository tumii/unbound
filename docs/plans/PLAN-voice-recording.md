# PLAN-voice-recording: voice calls in recordings

Status: ready
Pair: normal
Backlog source: docs/backlog/ZZZ-housekeeping.md ("fix vgs NOT in recordings!")
Concept sources: none (recording completeness; the voice menu rows are untouched)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Voice (VGS) calls are missing from every recording, so replays, kill-cams and captured videos lose the team's calls and the voice timers. This plan records each said call as one `k_voice_line` message in server, client and local recordings, and plays it back as its chat line and its voice sample.
The replay file layout, the snapshot version and the kernel hash stay as they are: a voice line is one more `k_message` datagram. Old files still play (they have no voice), and an older build plays new files without their voice (its `applyViewMessage` and `playbackSoundEvents` skip the type). So this plan does not need to wait for the advent and playtest video captures.

## Scope

- In: a server-role recording (listen host, dedicated server, `scene_replay`) gets one `k_voice_line` per call `GameHost::routeVoiceCall` says (`k_said`), once, whatever its audience.
- In: local play's recording gets one `k_voice_line` per said ego call.
- In: a client-role recording keeps the `k_voice_line` datagrams the client receives.
- In: playback (replay file, capture, live spool and kill-cam, all through `SpoolPublisher`) shows each recorded voice line as its chat line (with its call tag, so the voice timers fold) and plays its sample while the tape runs forward.
- Out: reverse-playback voice (a reversed sample is noise; no voice while the tape runs backward or is paused).
- Out: `replay_info` output, highlights, `replay_enrich` changes.
- Out: voice lines from bots (none exist).

## Current state

- `replay::isRecordedMessage` (`src/unbound/replay/stream_memory.hpp/.cpp`, target `//src/unbound/replay:recorder`) lists the six convergent types plus `k_chat_line`, `k_match_event`, `k_match_summary`, `k_agent_loadouts` and `k_game_events` for both roles, and `k_hit_confirm` and `k_team_assigned` for clients. It does not list `k_voice_line` (`net/messages.hpp`: `k_voice_line = 43`, "server -> one recipient: one VoiceDelivery (reliable)"). `Recorder::recordServerTick` and `recordReceivedMessage` drop every datagram this rejects (`recorder.cpp:118`, `:136`).
- `GameHost::routeVoiceCall` (`src/unbound/server/game_host.hpp:742-755`, `.cpp:717-744`) sends `encodeVoiceLine(delivery)` to each joiner `voiceReaches` admits and queues the host's own copy. Its contract says "Never fed to the record feed". Chat goes to the feed through `GameHost::feedRecord(datagram)` (`game_host.cpp:2198`), which pushes only while the feed is on. `setRecordFeed`'s `\detail` (`game_host.hpp:1187-1212`) lists everything the feed gets.
- The joining client passes every received datagram to `replay.clientMessage` before its switch (`client_session.cpp:716-718`). Its own calls come back to it (`GameServer::voiceReaches`: the speaker is always reached). So adding the type to the filter is enough for client files.
- Local play: `runPhysicsThread` (`src/unbound/session/local_session.cpp:552-563`) admits the ego call through `server.admitVoiceCall` and `localVoiceOutcome`. Its recording (`:694-708`) passes `record_feed.afterTick(server, facts, recorded_chat)` (`LocalRecordFeed`, `src/unbound/session/local_record.hpp`), which has no voice input.
- Playback: `SpoolPublisher::publish` (`src/unbound/session/session_feed.hpp:131-192`, `.cpp`) rebuilds chat through `applyViewMessage` (`session_feed.hpp:91-103`; `k_chat_line` -> `publishChatLine`, other types ignored) over `convergentAt(p)` and `oneShotsBetween(p - k_one_shot_window_ns, p)`. It builds sounds through `playbackSoundEvents` (`session/sound_feed.hpp:264-281`; `k_game_events` and `k_match_event` only).
- What a live client does with a delivered line: `client_session.cpp:982-990`. It drops a line `voiceDeliveryShown` rejects; otherwise it calls `publishChatLine(voiceChatLine(delivery), now, ring, view, delivery.call)` and pushes `voiceLineSound(delivery, agents, *stats, now, epoch)` (`src/unbound/session/voice_feed.hpp`, target `//src/unbound/session:voice_feed`).
- The capture path already mixes voice samples (`app/capture_audio.hpp`: `CaptureAudio(sample_rate, VoiceBanks const&, ...)`, banks loaded in `app/main.cpp:1141`).
- Version facts (`docs/STATUS.md` "Current versions"): a replay from another game version or snapshot version fails to load. This plan changes neither.
- No issue file covers this (`grep -rli voice docs/issues`: only `low-26-08-03-06-chat-mute.md` and `nit-26-09-30-24-replay-session-feed-nits.md`, neither about recording voice).

## Design

Modules: `replay` (filter), `server` (host feed), `session` (local feed, playback). No new module edge. Inside `session`, `:session_feed` gains a dep on `:voice_feed`. `:voice_feed` depends on `:sound_feed`, `render`, `ui`, `world` and `game`, never on `:session_feed`, so this adds no cycle. `:voice_feed` gains `//src/unbound/replay:playback` (for `replay::TimedMessage`) and `//src/unbound/net:messages` (for `decodeVoiceLine` and `messageType`), both edges `:sound_feed` already has.

1. Filter: `isRecordedMessage(role, k_voice_line)` is true for both roles.
2. Host: in `routeVoiceCall`'s `k_said` path, after the recipients loop, call `feedRecord(encodeVoiceLine(delivery))`. It is fed once per said call, whether or not anyone receives it. A muted, refused or rate-limited call feeds nothing. The order in the feed is the call order: calls are routed between ticks (handleDatagram, `postLocalVoiceCall`), like chat.
3. Local: `LocalRecordFeed::afterTick` takes `std::span<VoiceDelivery const> voice` after `chat` and writes one `encodeVoiceLine` per entry right after the chat lines. In `runPhysicsThread`, keep the admission in a local. When it is `k_said` and `recording` is set, append `VoiceDelivery{k_ego_agent_id, call}` to a `recorded_voice` vector, pass it to `afterTick` beside `recorded_chat`, and clear it after the tick, as `recorded_chat` is.
4. Playback chat: `applyViewMessage` handles `k_voice_line`. It decodes the delivery and, when `voiceDeliveryShown`, calls `publishChatLine(voiceChatLine(delivery), stamp_ns, &state->chat_ring, view, delivery.call)`. It ignores the line otherwise. This is the live client's rule, so chat text, tag and voice timers match live play.
5. Playback sound: a new pure `playbackVoiceSounds` in `voice_feed.hpp`. `SpoolPublisher::publish` step 3 calls it with the same messages, `from`, `to`, `tape` and `now_ns` it gives `playbackSoundEvents`. The scores come from the stats the view holds after step 2 (`view->current().stats`, an empty list when null), the agents from `world.agents`. The events go to `sound_queue` after `playbackSoundEvents`' events. Timing forward is `playbackSoundEvents`' forward rule. Reverse and paused tapes give nothing.
6. Spool and kill-cam replay their window through the same publisher, so a call heard live plays again in a kill-cam, as gunfire does. This is intended.

No config keys, no key bindings, no wire change (`k_voice_line`'s codec is unchanged), no version bump.

### Public API sketch

`src/unbound/replay/stream_memory.hpp` (doc only):

```cpp
/// \brief Whether a received or fed datagram of `type` is written to a `role` recording.
/// \detail Both roles: the six convergent types, k_chat_line, k_match_event, k_match_summary,
///   k_agent_loadouts, k_game_events, k_voice_line. k_client only, in addition: k_hit_confirm,
///   k_team_assigned. False for every other type (including k_welcome, k_snapshot, which becomes a
///   world record, and k_actions, which a client records only through
///   Recorder::recordOwnActions).
[[nodiscard]] bool isRecordedMessage(Role role, MessageType type);
```

`src/unbound/server/game_host.hpp`:
- `routeVoiceCall`'s `\detail`: replace "Never fed to the record feed, never kept for a later joiner's Hello." with: "k_said also feeds one encodeVoiceLine(VoiceDelivery{speaker, call}) to the record feed (see setRecordFeed), once, whatever the call's audience and whether or not any recipient exists. Never kept for a later joiner's Hello."
- `setRecordFeed`'s `\detail` list gains, after the chat bullet: "- one k_voice_line per call routeVoiceCall says (k_said), in call order, whatever its audience or recipients; never a muted, refused or rate-limited call;"

`src/unbound/session/local_record.hpp`:

```cpp
/// \brief The datagrams of the tick `server` just ran, in this order: k_agent_loadouts of
///   loadoutChanges() (at most 255 rows each, none when it is empty); one k_match_event per
///   matchEvents(); one k_match_summary per matchSummaries(); recordedGameEventDatagrams(
///   events(), 0); one k_chat_line per `chat` entry; one k_voice_line (encodeVoiceLine) per
///   `voice` entry, in order; then convergent messages.
/// \detail (convergent group text unchanged)
/// \pre `server.tick()` has run at least once.
[[nodiscard]] std::vector<std::vector<std::byte>> afterTick(GameServer const& server,
                                                            LocalRecordFacts const& facts,
                                                            std::span<ChatLine const> chat,
                                                            std::span<VoiceDelivery const> voice);
```

`src/unbound/session/session_feed.hpp`, `applyViewMessage` `\detail`: after the k_chat_line clause, add "k_voice_line -> when voiceDeliveryShown(decoded), publishChatLine(voiceChatLine(decoded), stamp_ns, &state->chat_ring, view, decoded.call) (the live client's rule); a line that is not shown changes nothing;". `SpoolPublisher::publish` step 3: after the `playbackSoundEvents` sentence, add "then every event of `playbackVoiceSounds(the same messages, previous position, p, world.agents, the view's stats after step 2 (empty when null), tape, now_ns)` is pushed, after them".

`src/unbound/session/voice_feed.hpp` (new declaration):

```cpp
/// \brief The voice samples due while the tape moved forward from `from` to `to` (recording ns).
/// \detail Empty when tape.rate <= 0 (reverse or paused: voice never plays backward) or when
///   to <= from. Otherwise, for each datagram of `messages` in order whose type is k_voice_line,
///   whose time t satisfies from < t <= to, and whose decoded delivery is voiceDeliveryShown:
///   one voiceLineSound(delivery, agents, scores, play_at, tape.epoch_ns) with play_at =
///   now_ns + (t - from) / tape.rate (the forward timing of playbackSoundEvents), reversed false.
///   Datagrams of other types, undecodable ones (messageType or decodeVoiceLine throws) and lines
///   voiceDeliveryShown rejects are skipped. Pure.
[[nodiscard]] std::vector<SoundEvent> playbackVoiceSounds(
    std::vector<replay::TimedMessage> const& messages, NanosecondI64 from, NanosecondI64 to,
    std::vector<PlayerState> const& agents, std::vector<PlayerScore> const& scores, TapeState tape,
    std::int64_t now_ns);
```

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `replay/stream_memory.hpp` (doc) | `//src/unbound/replay:recorder` | 109 |
| `server/game_host.hpp` (doc) | `//src/unbound/server:game_host` | 87 |
| `session/session_feed.hpp` (doc) | `//src/unbound/session:session_feed` | 55 |
| `session/voice_feed.hpp` (new decl) | `//src/unbound/session:voice_feed` | 29 |
| `session/local_record.hpp` (signature) | `//src/unbound/session:local_record` | 14 |

No header that most of the tree includes. 11 files (5 headers, 5 `.cpp`, `session/BUILD.bazel`), 3 modules (replay, server, session), each edit a few lines. Roughly 40 to 60 coder turns.

### Derived data

None. No snapshot version, kernel hash, game version or map change. Old replay files stay valid. The test files that pin `isRecordedMessage`'s list, `setRecordFeed`'s contents and `afterTick`'s order are the tester's to update.

## Acceptance criteria

- `isRecordedMessage(Role::k_server, MessageType::k_voice_line)` and `isRecordedMessage(Role::k_client, MessageType::k_voice_line)` are true; every other type's answer is unchanged.
- With the record feed on, one said call (`routeVoiceCall` with `k_said`) adds exactly one `k_voice_line` to `takeRecordFeed()`, decoding to `{speaker, call}`, also when no joiner is connected and the local player is not playing. A muted, refused or rate-limited call adds none. With the feed off, nothing is queued.
- `LocalRecordFeed::afterTick` writes one `k_voice_line` per `voice` entry, after the chat lines and before the convergent messages.
- `applyViewMessage` with a shown `k_voice_line` adds one chat line whose text is `ui::voiceChatText(call)`, whose speaker is the delivery's and whose tag carries the call. With a not-shown or undecodable one it changes nothing and does not throw.
- `playbackVoiceSounds` follows its contract (empty for rate <= 0 and for `to <= from`; window `(from, to]`; play_at forward rule).
- `local_session.cpp` passes said ego calls to `afterTick`'s `voice`; `game_host.hpp`'s `routeVoiceCall` doc no longer says "Never fed to the record feed".
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- `isRecordedMessage`: `k_voice_line` true for both roles. The existing per-type table for every other type is unchanged (one parametrised case per type if the existing test is table-driven).
- `GameHost` record feed (`game_host_record_feed_test.cc` style), with the feed on:
  - one said call from a joiner -> one `k_voice_line` equal to `encodeVoiceLine({joiner id, call})`;
  - the host's own `postLocalVoiceCall` with `local_player_is_playing` false -> still one;
  - a team-audience call with no team-mate connected -> still one;
  - a muted speaker, a refused call (a spectator speaker, or a call `voiceCallAllowed` rejects), a rate-limited second call -> none from that call;
  - with the feed off, then turned on -> no voice line from before;
  - two calls in one inter-tick window -> two lines, in call order.
- `LocalRecordFeed::afterTick`: empty `voice` -> output identical to the output for the same call before this plan (chat then convergent); two entries -> two `k_voice_line` right after the last `k_chat_line`, before the first convergent datagram, decoding to the entries in order.
- `applyViewMessage`: well-formed line -> one chat line (text `ui::voiceChatText(call)`, `from_agent` the speaker, scope `k_team` for a team audience, else `k_all`; tag call equal to the call). A line that fails `voiceDeliveryShown` (a role line whose shape is wrong, built with `encodeVoiceLine` directly) -> no change. Truncated payload -> no change, no throw.
- `playbackVoiceSounds`, classes:
  - rate > 0 with t inside `(from, to]` -> one event;
  - t == from -> none; t == to -> one;
  - rate == 0 -> empty; rate < 0 -> empty; from == to -> empty; to < from -> empty;
  - a `k_game_events` datagram in the list -> no event from it;
  - an undecodable `k_voice_line` -> skipped;
  - speaker found in `agents` -> `source_id` set (the `voiceLineSound` rule);
  - `voice_bank` follows `voiceSpeakerTeam` (row first, then body);
  - `play_at == now_ns + (t - from) / rate` at rate 2.0 (a relation, not a literal).
- Smoke (through the entry points the app uses): a `GameHost` with the record feed on and one joiner. The joiner's `k_voice_call` is routed, the host ticks, and the feed goes into a server-role `replay::RecordingSession` file. A `ReplayReader` over the saved file and a `SpoolPublisher` publish from before the call to after it at 100 %. The published view's chat holds the voice line with its call tag, and the sound queue holds exactly one `SoundKind::k_voice_line` event whose `voice_line` equals the call's line. The same file published backward over the same span pushes no voice event.
- Do not test: the mixer's gain, the sample content, `k_one_shot_window_ns`'s value, the voice bank's file names.

## Playtest steps

- P-REP-105 Voice in recordings: `./play --host`, ctf, one bot per team, F9 to start a file recording. Pick the capper role in the spawn funnel. From the voice menu (V), say three calls: a Basics line, a Flag line, and on the role page (R) the timed grab call with a digit ("Grabbing in Ns"). F9 again, then open the file from the config page's replays tab.
  - Correct: at each call's moment the chat shows "[<path>] <text>" and the call's voice sample plays once, in the speaking faction's voice. The timed grab call shows its offense timer counting down as it did live. Rewinding past a call and playing forward again plays it again. Scrubbing backward over it plays no voice.
  - Wrong: no chat line or no voice; a call plays twice at once; voice plays while the tape runs backward.
  - Repeat with a joined client (`./play --connect 127.0.0.1`) recording with F9 on its side: its file holds its own calls and the team calls it heard.
- Supersedes: none.

## Sequencing

1. `stream_memory.hpp/.cpp`: add `k_voice_line` to the both-roles list and update the doc. Builds alone.
2. `game_host.hpp/.cpp`: `feedRecord(encodeVoiceLine(delivery))` in `routeVoiceCall`'s `k_said` path, plus the two doc edits. Builds alone.
3. `local_record.hpp/.cpp` (new `voice` parameter) and `local_session.cpp` (keep the admission, collect `recorded_voice`, pass it, clear it). These go in one step: the signature and its only production caller.
4. `voice_feed.hpp/.cpp` (`playbackVoiceSounds`; BUILD deps `//src/unbound/replay:playback`, `//src/unbound/net:messages`), then `session_feed.hpp/.cpp` (the `applyViewMessage` case and the publish call; BUILD dep `:voice_feed`).

Each step leaves the tree green. The steps share no files with `PLAN-flag-throw-reach`, so that plan can run in parallel.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here (no geometry).
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
