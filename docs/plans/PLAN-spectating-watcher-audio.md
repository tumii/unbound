# PLAN-spectating-watcher-audio: a team watcher hears only what its team knows

Status: ready
Branch: feature/spectating
Pair: normal
Backlog source: docs/backlog/improve-spectating.md: "spectator: ... only see the things your team knows of"
Concept sources: runway `PLAN-RUNWAY-spectating.md` decisions D5 (known enemy, known round), D6 (sounds of an undetected enemy, of unknown rounds and explosions are not played for a team watcher; the same knowledge decides as for the picture), D7 (kill-cam and highlights stay see-all), D12 (deployables).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

In a frame with `FrameAssembly::watcher` (K2e: the death cam, the shootout wait, the spawn map without a live body) the client plays no sound that tells the player of an enemy, round or deployable its side does not know of.
Everything else sounds as before: the own team, own rounds, flag cues, the own hurt, hit and kill feedback, radio voice lines.

## Scope

- In: the id of the round or deployable on `SoundEvent`; a pure filter in `audio`; the app's per-frame list of what may be heard; the sound thread applying it.
- Out:
  - A sound that already plays when the watching starts plays to its end.
  - Kill-cam, highlights, replays and replay captures (never a watcher frame).
  - The living player, who hears everything as before.

## Current state (read at 402cd6c05 on `feature/spectating`)

- **One place plays.** The session threads push `SoundEvent`s into one `SoundQueue` and publish one `SoundScene` of loops. `runSoundThread` (`audio/sound_player.cpp`) is the only live consumer: each poll of about 5 ms it drains the queue, reads the scene and calls `applySoundPoll`. It reapplies the scene when its pointer changed or a newcomer waits for a voice. `app/capture_audio.cpp` drains the queue only in a replay capture, where no sound thread runs.
- **What an event names.** `SoundEvent::source_id` is the agent. It is missing on mine cues (`pushMineSoundCues`), on the led explosions of `produceAuthoritativeSounds` and on the explosions of `SoundDiffer::emit`. No event names its round.
- The producers have the round's id at hand: `FireEvent`, `ExplosionEvent`, `BounceEvent`, `NetGameEvent` and `PredictedExplosion` carry `projectile_id`, `ProjectileState::spawn.id` and `Explosion::projectile_id` (K2a) in `SoundDiffer::emit`, `MineSoundCueOut::id` is the deployable's.
- **Loops** (`collectSoundScene`, `beamHumLoops`, `session/sound_feed.cpp`): `source_id` is the agent for agent loops, the round for `k_flyby` and `k_beam_hum`, whose `owner` is the shooter.
- `deployableProjectileId(id, counter)` (`unbound/game/deployable.hpp`) is `k_deployable_projectile_id_flag | (id << 32) | counter`: a mine's blast is its id with counter 0, a turret's rounds count up from it.
- `visibility::detectionSpheres` (`visibility/knowledge.hpp`) gives the side's spheres; `segmentMeetsDetection` tests them against `sphere.sparse_range`.
- After K2e, `main.cpp`'s `local_round_knowledge.knowledge` is this frame's round knowledge whenever `FrameAssembly::watcher` is true, and `out.frame.scene.knowledge` the agent knowledge.

## Design

1. **Ids.** `SoundEvent` gains `object_id`. Every producer of `k_fire`, `k_explosion` and `k_bounce` sets it to the round's id; `pushMineSoundCues` sets `deployableProjectileId(cue.id, 0)`. The led explosions of `produceAuthoritativeSounds` and those of `SoundDiffer::emit` keep having no `source_id`: the round's id decides for them. Nothing else about any event changes.
   The producers are `session_sounds.cpp` (`SoundDiffer::emit`, `pushMineSoundCues`, `produceAuthoritativeSounds`), `sound_feed.cpp` (`authoritativeEventSounds`, `ownStepCues`, `liveNetEventSounds`, `bounceSoundEvents`, `recordedSounds`) and `client_session.cpp` (`lead_detonations`).
2. **The list.** The new `app/watcher_sounds.hpp` builds `SoundKnowledge` each watcher frame from the view and the side's knowledge. Agents that vanished from the world stay on it for `visibility::k_round_knowledge_retention` when they were shown last, so the death of a known enemy is heard.
3. **The filter.** The new `audio/sound_knowledge.hpp` decides per event and per loop. It fails closed: a sound that cannot be told to be known is not played.
4. **The thread.** `runSoundThread` gets a `SnapshotBuffer<SoundKnowledge>*` (nullable). With an active list it erases the events that are not audible before `applySoundPoll`, and passes a filtered copy of the scene. The scene is reapplied also when the list's pointer (`readShared`) changed.
5. **`main.cpp`** publishes the list right after `stepShell`: with `out.frame.watcher` the frame's list; on the first frame without it one default `SoundKnowledge` and a reset of the state; otherwise nothing.

### Public API sketch

`src/unbound/audio/sound_types.hpp`, `SoundEvent`, right after `source_id`:

```cpp
    /// The round the sound belongs to (`ProjectileSpawn::id`, an explosion's `projectile_id`) for
    /// k_fire, k_explosion and k_bounce; `deployableProjectileId(id, 0)` of the mine for k_mine_armed
    /// and k_mine_alert; nullopt for every other kind.
    std::optional<std::uint64_t> object_id;
```

`src/unbound/audio/sound_knowledge.hpp/.cpp` (new, target `//src/unbound/audio:sound_knowledge`, deps `:sound_types` and the library of `unbound/game/deployable.hpp`):

```cpp
/// \brief A sphere in which the listener's side detects: world mm.
struct SoundSphere {
    SoundVec3 centre;
    double radius_mm = 0.0;
};

/// \brief What a listener may hear. Not `active`: everything.
struct SoundKnowledge {
    bool active = false;
    std::vector<std::uint64_t> agents;   ///< sorted
    /// Known rounds, blasts and deployables (as `SoundEvent::object_id` names them), sorted.
    std::vector<std::uint64_t> objects;
    std::vector<SoundSphere> spheres;
};

/// \brief Whether `event` may be heard with `knowledge`.
/// \pre `knowledge.agents` and `knowledge.objects` are sorted.
/// \detail Always true when not `active`. Otherwise by kind:
///   - k_fire, k_explosion, k_bounce, k_mine_armed, k_mine_alert: true when `source_id` is in
///     `agents`, or `object_id` is known, or `source_position` lies in a sphere (distance to its
///     centre <= radius_mm). `object_id` is known when it is in `objects`, or when it has
///     `k_deployable_projectile_id_flag` and the same id with its low 32 bits 0 is in `objects`
///     (a round of a known turret).
///   - k_melee_swing, k_buckler_block: true when `source_id` is in `agents`.
///   - k_death: true when `source_id` is in `agents` or not set (a death with no place).
///   - k_voice_line: true for VoicePlacement::k_radio; otherwise when `source_id` is in `agents`.
///   - every other kind (feedback, flag cues, k_kill): true.
///   Pure.
[[nodiscard]] bool soundAudible(SoundKnowledge const& knowledge, SoundEvent const& event);

/// \brief Whether `loop` may be heard with `knowledge`.
/// \pre as soundAudible.
/// \detail Always true when not `active`. k_flyby and k_beam_hum: `owner` is in `agents` or
///   `source_id` is known as an `object_id` is. Every other kind: `source_id` is in `agents`. Pure.
[[nodiscard]] bool loopAudible(SoundKnowledge const& knowledge, LoopSource const& loop);

/// \brief `scene` with only its audible loops, in order; tape, stamp and agents unchanged. Pure.
[[nodiscard]] SoundScene audibleScene(SoundKnowledge const& knowledge, SoundScene scene);
```

`src/unbound/app/watcher_sounds.hpp/.cpp` (new, target `//src/unbound/app:watcher_sounds`):

```cpp
/// \brief What watcherSounds keeps from frame to frame.
struct WatcherSoundState {
    KnowledgeSide side;
    TickPoint updated_at = tickFromNanos(0);
    /// Agents shown when they were last in the view, with the tick of that view.
    std::map<std::uint64_t, TickPoint> shown;
};

/// \brief What the team watcher of `agents.side` may hear in this frame.
/// \pre `state` non-null; `rounds.side == agents.side`; the view's shared vectors are non-null and
///   every agent's `spawn.suit_type` is valid.
/// \detail `active` is true. `*state` starts over when `agents.side` changed or `view.world_tick`
///   is earlier than `updated_at`.
///   - `agents`: `agents.side.agent_id`; every agent of `view.others` with
///     `shell::agentShownToWatcher(agents, agent)`; and every agent that is not in `view.others`,
///     was shown when it last was, and left less than `visibility::k_round_knowledge_retention`
///     before `view.world_tick`. An agent in `view.others` that is not shown is never listed.
///   - `objects`: the id of every known entry of `rounds.rounds` and `rounds.explosions`, and
///     `deployableProjectileId(id, 0)` of every known entry of `rounds.deployables`.
///   - `spheres`: `visibility::detectionSpheres` of the world `previewWorld` builds from the view,
///     each with its `sparse_range` as `radius_mm`.
///   `agents` and `objects` are sorted without repeats.
[[nodiscard]] SoundKnowledge watcherSounds(WatcherSoundState* state, SessionView const& view,
                                           TeamKnowledge const& agents,
                                           RoundKnowledge const& rounds);
```

`runSoundThread` gains a last parameter `SnapshotBuffer<SoundKnowledge>* knowledge`, with this `\detail`: "`knowledge` (nullable, null like a list that is not `active`): read each poll; an event for which `soundAudible` is false is dropped when it is drained, and the mixer gets `audibleScene` of the scene. An event is judged once, with the list of the poll that drains it."

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` on `feature/spectating` at 402cd6c05:

| Changed header | Target | Dependents |
|---|---|---|
| `audio/sound_types.hpp` | `//src/unbound/audio:sound_types` | 149 |
| `audio/sound_player.hpp` | `//src/unbound/audio:sound_player` | 14 |
| `audio/sound_knowledge.hpp`, `app/watcher_sounds.hpp` | new | 0 |

About 13 files in three modules (audio, session, app); `sound_types.hpp` is edited once, additively, in step 1. Expect 50 to 80 coder turns.

### Derived data

None. Tests that compare whole events may need `object_id`; the coder lists them under "Tests I rewrote or deleted".

## Acceptance criteria

1. Every live and recorded `k_fire`, `k_explosion`, `k_bounce` and mine cue carries `object_id`.
2. With an active list, no event and no loop of an enemy, round or deployable the list lacks reaches the mixer, except an object sound inside a detection sphere.
3. The own team's and the player's own sounds, flag cues, radio lines and feedback reach the mixer unchanged.
4. Without a watcher frame the mixer gets exactly what it gets today, the unfiltered scene included, from the first poll after the list became inactive.
5. `bazel test //...` is green.

## Test contract

- **`soundAudible`:** each kind group with: not active; known agent; unknown agent; no `source_id`. Object kinds also with a known round, a round of a known and of an unknown turret, a mine's cue and blast with the mine known and unknown, and a position 1 mm inside and 1 mm outside a sphere. An unknown agent's melee swing inside a sphere is not audible. Every `SoundKind` value is covered by one case.
- **`loopAudible`, `audibleScene`:** an agent loop of a known and an unknown agent (also inside a sphere: not audible); a flyby known by owner, by round, by neither; a beam hum likewise; order, tape, stamp and `agents` kept.
- **`watcherSounds`:** own id without a body; a team-mate; an enemy with zero and one quarter; a shown enemy that leaves the view (listed, and not once the retention has passed); a hidden enemy that leaves (not listed); a shown enemy that comes back hidden (not listed at once); another side and an earlier tick start over; known and unknown rounds, explosions and deployables; a teamless side.
- **Producers:** `object_id` per producer of Design 1, as a relation to the input event's id.
- **Smoke:** a death-cam frame of a team-1 player with an unknown enemy that jets and fires a disc outside every sphere, a known enemy that does the same, and a team-mate's explosion. Through `authoritativeEventSounds`, `collectSoundScene`, `updateLocalRoundKnowledge`, `watcherSounds` and the filter: only the known enemy's and the team-mate's sounds remain.
- **Must not be tested:** sphere radii, the thread's poll period, mixer voices.

## Playtest steps

`P-SPEC-07`, sound of the death cam.
- **Settings:** `./play --host` with `game_mode = ctf` on `dangerous_crossing_ta`, `bots = 4` and `bot_team = 2`, local player on team 1.
- **Do:** die near the enemy base, and listen through the death cam until it stands in the top view.
- **Correct:** you hear only enemies and blasts that you also see; an enemy that becomes visible is heard within a moment; the flag cues still play.
- **Wrong:** jets, shots or blasts from places where nothing is drawn; loops that stutter or click while an enemy stays visible.

It supersedes no existing step.

## Sequencing

Run after K2e (it needs `FrameAssembly::watcher` and the pausing round knowledge).

1. `sound_types.hpp` (`object_id`) and the producers. Build and test `//src/unbound/session/...`.
2. `audio/sound_knowledge.hpp/.cpp` and its target. Build `//src/unbound/audio/...`.
3. `app/watcher_sounds.hpp/.cpp` and its target. Build it.
4. `runSoundThread`'s parameter and `main.cpp`'s buffer, state and publish, in one step. `bazel build //...`, `bazel test //...`.

Each step builds on its own.

## Out of scope / follow-ups

- The living player hears unknown enemies from any distance the mix allows; the draft does not ask to change that.

## Open questions

None.

## Ready checklist (planner)

- [x] `\brief` and `\pre` on every new function.
- [x] No new number: spheres and retention are K1's.
- [x] Every "Current state" claim is cited from code read at 402cd6c05; `FrameAssembly::watcher` and the pausing knowledge are cited from K2e's ready plan.
- [x] No geometric premise beyond K1's spheres; no probe needed.
- [x] Playtest step `P-SPEC-07` is free on the branch.
- [x] New edge `audio:sound_knowledge -> unbound/game` is allowed (`audio -> game`); `app -> *`.
- [x] Blast radius filled; the 149-dependent header is in step 1.
- [x] No sim change.
- [x] Open questions empty.
