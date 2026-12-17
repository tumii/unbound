# PLAN-female-voice-banks: callouts in the speaker's gender

Status: ready
Pair: normal (crosses the four session paths and the replay path)
Backlog source: none; the developer's request of 26-12-17 ("Also add female voices"), quoted in `docs/plans/PLAN-RUNWAY-female.md` (piece FB-2b)
Concept sources: `guidance/unbound - gameplay.csv` row "voicecommands (vgs)": "especially in order to make public play more enjoyable, use the tribes-typical voice-command system".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Base: branch `feature/female` (head `608112982`). Needs `PLAN-female-voice-packs` (FB-2a) merged first: this plan loads its packs.

## Goal

A voice line plays in its speaker's faction voice **and gender**: a female player's callouts use the female pack of the faction they are drawn as, on every receiver, in local play, as host, as joined client and in replays.
Bots follow the series' rule (odd agent id female).

## Scope

- In: six voice banks (faction × gender); `voiceBank(faction, gender)`; `voiceLineSound`, `playbackVoiceSounds` and `localVoiceOutcome` take the roster and pick the bank with `agentGender`; the four call sites pass the session view's roster; the female stand-ins load into banks 3-5 (`k_standin_voice_packs`, `voicePacksOf`).
- Out: config keys for the female packs (`PLAN-female-voice-keys`, FB-2c; until then the female banks always load their stand-ins); line texts; bots speaking (bots say no voice lines today, unchanged); the 2D/3D bodies.

## Current state

- `audio/sound_types.hpp:182` `k_voice_bank_count = 3` ("one per faction ..., numbered as render::factionIndex"); `VoiceBanks = std::array<VoiceSampleBank, k_voice_bank_count>`; `SoundEvent::voice_bank` (u8, "a value of k_voice_bank_count or more plays nothing"). `audio/sound_mixer.cpp:215` drops `voice_bank >= k_voice_bank_count`, else plays `m_voice_clips[voice_bank][line]`. Target `//src/unbound/audio:sound_types`, 132 dependents.
- `session/voice_feed.cpp:17` `static_assert(render::k_faction_count == k_voice_bank_count)`; `voiceLineSound(delivery, agents, scores, now_ns, epoch_ns)` sets `voice_bank = factionIndex(factionOfTeam(voiceSpeakerTeam(delivery.speaker, scores, agents)))` (`:58`); `playbackVoiceSounds(messages, from, to, agents, scores, tape, now_ns)` calls it per recorded `k_voice_line` (`:93`). Target `//src/unbound/session:voice_feed` (61 dependents), deps listed at `session/BUILD.bazel:205-215` (no `//unbound/state:agent_identity` yet).
- `session/local_voice.hpp` `localVoiceOutcome(admission, speaker, call, agents, scores, now_ns, epoch_ns)` calls `voiceLineSound` for a said call (14 dependents).
- Call sites, each with a session view whose `current().roster` is a non-null `shared_ptr<std::vector<AgentIdentity> const>` (`shell/session_datums.hpp:377`, default an empty vector):
  - `session/client_session.cpp:987` (`k_voice_line` from the host; the view's roster is set from the roster batches at `:866`);
  - `session/host_session.cpp:452` (the host's own drained lines; roster set from `host.roster()` at `:432`, earlier in the same pass);
  - `session/local_session.cpp:561` via `localVoiceOutcome` (roster = the ego's `toAgentIdentity` plus the tutorial's identities, `:162-168`);
  - `session/session_feed.cpp:400` replay playback via `playbackVoiceSounds` (roster from the recorded `k_roster`, `:262`; cleared at `:364`).
- `AgentIdentity::gender` and `agentGender(std::span<AgentIdentity const> roster, std::uint64_t agent_id)` (entry's gender, else `botGender`: odd id female) live in `unbound/state/agent_identity.hpp`; `Gender` (`k_male = 0`, `k_female = 1`, `k_gender_count = 2`) in `unbound/common/gender.hpp`. Recordings carry the gender in `k_roster` (snapshot format 87).
- `app/voice_samples.hpp`: `k_standin_voice_packs` (3, bank order MERC, CORE, DEEP), `voicePacksOf(config)` (the three `voice_pack_*` keys in bank order), `loadVoiceBanks(roots, requested)` (bank b = `loadVoicePack(roots, requested[b], k_standin_voice_packs[b])`); `voice_samples.cpp:23` the same static_assert. `app/main.cpp:1158` loads the banks once at start.
- After FB-2a, `sounds/voice/standin_{merc,core,deep}_female/` ship in `//sounds:voice_samples`.

## Design

- Bank numbering: `bank = factionIndex(faction) + k_faction_count × toUnderlying(gender)`: 0 MERC, 1 CORE, 2 DEEP male; 3 MERC, 4 CORE, 5 DEEP female. `k_voice_bank_count = 6`. `voiceBank` in `voice_feed.hpp` is the one place the formula lives; the two static_asserts become `render::k_faction_count * k_gender_count == k_voice_bank_count`.
- `voiceLineSound` gains `std::vector<AgentIdentity> const& roster` after `scores` (the same container type as its neighbours; `agentGender` reads it as a span). Faction from the team as today; gender `agentGender(roster, delivery.speaker)`. `playbackVoiceSounds` and `localVoiceOutcome` gain the same parameter after `scores` and pass it through.
- Call sites pass `*session_view.current().roster` (client, host, local) and `*view->current().roster` (replay). No other session code changes.
- `k_standin_voice_packs` gains `"standin_merc_female"`, `"standin_core_female"`, `"standin_deep_female"` at 3, 4, 5. `voicePacksOf` returns the three keys at 0-2 and the three female stand-in names at 3-5 (FB-2c replaces those with keys). `loadVoiceBanks` is unchanged; a female bank whose requested name equals its fallback prints nothing (`loadVoicePack`'s `requested == fallback` case).
- Cost: three more banks of 48 clips in the mixer, about 7 MB of PCM (the packs' size), loaded once at start.
- `session/BUILD.bazel` `:voice_feed` gains `//unbound/state:agent_identity` and `//unbound/common:gender`; `:local_voice` gains `//unbound/state:agent_identity`. No new package edge (`session -> state` exists for `:session_agent`; `* -> common`).

### Public API sketch

```cpp
// src/unbound/audio/sound_types.hpp
/// \brief How many voice banks the mixer holds: one per faction a speaker is drawn as and gender,
///   numbered `factionIndex + 3 × gender` (`voiceBank`, session/voice_feed.hpp): 0 MERC, 1 CORE,
///   2 DEEP male; 3 MERC, 4 CORE, 5 DEEP female.
inline constexpr std::size_t k_voice_bank_count = 6;
```

```cpp
// src/unbound/session/voice_feed.hpp

/// \brief The voice bank of a speaker drawn as `faction` with `gender`:
///   `factionIndex(faction) + k_faction_count * toUnderlying(gender)`, so 0..2 male MERC, CORE,
///   DEEP and 3..5 female MERC, CORE, DEEP; always below `k_voice_bank_count`. Pure.
/// \pre `faction` and `gender` are declared enumerators.
[[nodiscard]] constexpr std::uint8_t voiceBank(render::Faction faction, Gender gender);

/// \brief The one-shot a delivered voice line plays.
/// \detail kind k_voice_line, origin k_local, weapon k_none, voice_line = call.line,
///   voice_placement = call.placement, intensity 1, play_at now_ns, tape epoch epoch_ns,
///   reversed false, voice_bank = voiceBank(render::factionOfTeam(voiceSpeakerTeam(
///   delivery.speaker, scores, agents)), agentGender(roster, delivery.speaker)): the faction
///   from the speaker's team as before (CORE for team 1, DEEP for team 2, MERC for every other
///   team, 0 and k_spectator_team included), the gender from the speaker's roster entry, or
///   `botGender(delivery.speaker)` when the roster has none. When `agents` holds an agent with
///   spawn.agent_id == delivery.speaker: source_id = speaker, source_position and
///   source_velocity its body's; otherwise no source_id and zero vectors. Pure.
[[nodiscard]] SoundEvent voiceLineSound(VoiceDelivery const& delivery,
                                        std::vector<PlayerState> const& agents,
                                        std::vector<PlayerScore> const& scores,
                                        std::vector<AgentIdentity> const& roster,
                                        std::int64_t now_ns, std::int64_t epoch_ns);

/// \brief (existing text) ... one voiceLineSound(delivery, agents, scores, roster, play_at,
///   tape.epoch_ns) ... Pure.
[[nodiscard]] std::vector<SoundEvent> playbackVoiceSounds(
    std::vector<replay::TimedMessage> const& messages, NanosecondI64 from, NanosecondI64 to,
    std::vector<PlayerState> const& agents, std::vector<PlayerScore> const& scores,
    std::vector<AgentIdentity> const& roster, TapeState tape, std::int64_t now_ns);
```

```cpp
// src/unbound/session/local_voice.hpp
/// \detail k_said: ... sound = voiceLineSound(delivery, agents, scores, roster, now_ns,
///   epoch_ns) ... (rest unchanged)
[[nodiscard]] LocalVoiceOutcome localVoiceOutcome(GameServer::VoiceAdmission admission,
                                                  std::uint64_t speaker, VoiceCall const& call,
                                                  std::vector<PlayerState> const& agents,
                                                  std::vector<PlayerScore> const& scores,
                                                  std::vector<AgentIdentity> const& roster,
                                                  std::int64_t now_ns, std::int64_t epoch_ns);
```

```cpp
// src/unbound/app/voice_samples.hpp
/// \brief The generated stand-in pack of each voice bank, in bank order (`voiceBank`):
///   "standin_merc", "standin_core", "standin_deep", "standin_merc_female",
///   "standin_core_female", "standin_deep_female". Each is shipped under sounds/voice/ and is
///   both its bank's default and its fallback.
inline constexpr std::array<std::string_view, k_voice_bank_count> k_standin_voice_packs = {...};

/// \brief The pack each voice bank requests, in bank order: voice_pack_merc, voice_pack_core,
///   voice_pack_deep of `config`, then k_standin_voice_packs[3..5] (the female banks have no
///   config key). Pure.
[[nodiscard]] std::array<std::string, k_voice_bank_count> voicePacksOf(GameConfig const& config);
```

### Blast radius

| Changed header | Target | Dependents |
|---|---|---|
| `src/unbound/audio/sound_types.hpp` (one constant, doc) | `//src/unbound/audio:sound_types` | 132 |
| `src/unbound/session/voice_feed.hpp` | `//src/unbound/session:voice_feed` | 61 |
| `src/unbound/session/local_voice.hpp` | `//src/unbound/session:local_voice` | 14 |
| `src/unbound/app/voice_samples.hpp` | `//src/unbound/app:voice_samples` | 11 |

`sound_types.hpp` is step 1 alone (the constant and the two static_asserts it breaks, plus `voice_samples`' array that it sizes).
Size: 12 files (`sound_types.hpp`, `voice_feed.hpp/.cpp`, `session/BUILD.bazel`, `local_voice.hpp/.cpp`, `client_session.cpp`, `host_session.cpp`, `local_session.cpp`, `session_feed.cpp`, `voice_samples.hpp/.cpp`); packages audio, session, app; about 45 coder turns.

### Derived data

None: no wire, snapshot, recording-format, kernel-hash or map change (the gender is already in recordings). `docs/status/presentation.md` (audio bullets) and `sounds/voice/README.md`'s bank wording are the orchestrator's and FB-2a's.

## Acceptance criteria

- `k_voice_bank_count == 6`; `voiceBank` is the only implementation of the bank formula; both static_asserts read `k_faction_count * k_gender_count == k_voice_bank_count`.
- `voiceLineSound`, `playbackVoiceSounds` and `localVoiceOutcome` take the roster as sketched; the four call sites pass their session view's roster.
- `k_standin_voice_packs` and `voicePacksOf` have six entries in bank order as sketched.
- `tools/run_tests.sh` and the four gate scripts pass.

## Test contract

- `voiceBank`: all six (faction, gender) pairs give 0..5 as listed, pairwise distinct, each `< k_voice_bank_count`.
- `voiceLineSound` (speaker on team 2 unless stated):
  - roster entry female for the speaker → bank `voiceBank(k_deep, k_female)`; the same speaker with a male entry → `voiceBank(k_deep, k_male)`;
  - empty roster, speaker id odd → female bank; even → male bank;
  - an entry male at an odd id → male bank (the entry wins);
  - team 1 with a female entry → `voiceBank(k_core, k_female)`; team 0 and `k_spectator_team` with a female entry → `voiceBank(k_merc, k_female)`;
  - the score row's team still wins over the body's team (existing rule) with the gender from the roster;
  - source fields as before (with and without the speaker's body).
- `playbackVoiceSounds`: a recorded `k_voice_line` from a speaker whose roster entry is female yields one event with the female bank of its team's faction; the other existing classes (rate <= 0, `to <= from`, undecodable and rejected lines skipped) unchanged.
- `localVoiceOutcome`: k_said with a roster whose ego entry is female → `sound->voice_bank` is the female bank; k_rate_limited and k_refused unchanged.
- `k_standin_voice_packs` / `voicePacksOf`: six entries; 0-2 equal the three keys of a config whose keys are set to distinct names; 3-5 equal `standin_{merc,core,deep}_female` whatever the config holds.
- `loadVoiceBanks(runtime roots, voicePacksOf(default config))`: every bank 0-5 holds a clip for every line that has a sample file; for one such line the bank-2 and bank-5 clips differ (male and female DEEP are different recordings).
- `SoundMixer` with six banks: a `k_voice_line` event with `voice_bank` 5 renders non-silent output when only bank 5 holds that line's clip; `voice_bank` 6 renders silence.
- Smoke: a `PlayerIdentity` with gender female → `toAgentIdentity(·, k_ego_agent_id)` as the only roster entry; ego on team 2; `localVoiceOutcome(k_said, k_ego_agent_id, a Shazbot call, …)`; its sound fed to a `SoundMixer` built from `loadVoiceBanks(runtime roots, voicePacksOf(default config))`: the mixer renders non-silent samples, and the event's bank is `voiceBank(k_deep, k_female)`.
- Do not test: clip contents beyond "differ" and "non-silent", mixer gains, the number of lines per pack.

## Playtest steps

New step `P-VGS-18` (the next free VGS number); it supersedes nothing (`P-VGS-15` stays the male check).

- P-VGS-18 Female faction voices (`./play` from the repo root; fresh `UNBOUND_CONFIG_DIR`; default sound settings; headphones; in the config menu's player tab set `player_gender = female` before joining):
  1. Local play on any CTF map; pick team DEEP in the funnel. Say "Shazbot!", "Cover me!", "Defend our flag!" and "Good game!".
     - Correct: an American female voice, the same speaker for every line.
  2. Switch to team CORE and say the same four lines.
     - Correct: a British female voice, clearly a different speaker from step 1.
  3. `/mode ffa` and say the same four lines.
     - Correct: a third female voice (American), clearly different from step 1's.
  4. Set `player_gender = male` in the player tab without restarting and say "Shazbot!" on any team: the male voice of that faction (as in P-VGS-15).
  5. Listen host `./play --host` (ctf, team DEEP, `player_gender = female`) and `./play --connect 127.0.0.1` (team CORE, `player_gender = male`). From each side say a Global line: on both machines the host's line is the American female voice and the joiner's the British male voice.
  6. In local play as female on team DEEP: `/record start`, say two voice lines, `/record stop`, quit, then `./play --replay replays/<file>`: the lines play in the American female voice.
  - Wrong: a male voice for a female player or the reverse; a line in the listener's faction or gender; a silent line or a `[sound] voice line '...': missing` console line.

## Sequencing

1. `audio/sound_types.hpp` (`k_voice_bank_count = 6`, doc); `app/voice_samples.hpp/.cpp` (six stand-ins, `voicePacksOf`, static_assert); `session/voice_feed.cpp`'s static_assert. `bazel build //...`.
2. `session/voice_feed.hpp/.cpp`: `voiceBank`, the roster parameters, docs; `session/BUILD.bazel` deps. `bazel build //src/unbound/session:voice_feed`.
3. `session/local_voice.hpp/.cpp` and the four call sites; follow existing tests of `voice_feed`, `local_voice` and the sessions only where the new parameter is required. `tools/run_tests.sh` and the four gate scripts.

Needs FB-2a merged (the runtime packs); may be coded beside it but merges after. Not in parallel with a plan editing the session call sites above.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan (on `feature/female`).
- [x] No geometric premise; derived data is listed.
- [x] Playtest steps hold only what a human must hear, in absolute terms; supersede nothing.
- [x] P-VGS-18 is free (highest is P-VGS-17); no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md.
- [x] Blast radius filled in; the shared-header edit is a step of its own; the plan fits the size limit.
- [x] Simulation invariants untouched (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
