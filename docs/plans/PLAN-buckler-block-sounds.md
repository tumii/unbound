# PLAN-buckler-block-sounds: a block sound and a blocked cue

Status: ready
Pair: low
Backlog source: docs/backlog/hold-buckler-balance.md ("Buckler follow up: Blocks still give no feedback (no flash, sound or hit marker).")
Concept sources: guidance/unbound - numbers - weapons.csv row "buckler, no dmg, but absorbs frontal dmg at cost of energy". No guidance row describes sounds. No deviation or under-playtest file touches either.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A blocked hit makes no sound today. With this plan:
- every listener hears a short energy ping at the buckler when it absorbs a hit. It is placed in the world, and centred for the wielder, who gets it as their own cue;
- a shooter whose only hit that tick was blocked hears a dull "blocked" cue in place of the hit pling.

This is the sound part of the block feedback series decided with the developer. It covers local play and the listen host. Joiners and replays get it with PLAN-buckler-block-net.

## Scope

- In:
  - `SoundKind::k_buckler_block` (positional) and `SoundKind::k_hit_blocked` (feedback), with recipe, placement, voice class, volume channel and monophony;
  - `bucklerBlockSounds`;
  - `authoritativeEventSounds` emitting the block sounds;
  - `authoritativeHitSounds` emitting the blocked cue.
- Out:
  - the joined client, local play with a simulated ping (it runs the client path) and replay playback: these read `k_game_events`, which carry no blocks until PLAN-buckler-block-net;
  - a separate volume setting (the blocked cue rides on the hit-confirm volume);
  - a "buckler broke" sound for `dropped`;
  - per-weapon block timbres.

## Current state

- `src/unbound/audio/sound_types.hpp`:
  - `enum class SoundKind` ends `..., k_death, k_kill, k_voice_line`. It is not serialized: it is used in memory only, in the mixer's `CueKey` cache and the switches below;
  - `SoundKindVolumes {hit_local, hit_confirmed, hurt, voice_line}`. `hit_confirmed` scales `k_hit_confirmed`, `k_hit_midair` and `k_kill`, fed from `hit_confirm_sound_percent` (`app/main.cpp:854`);
  - target `//src/unbound/audio:sound_types`.
- `src/unbound/audio/sound_cues.hpp`/`.cpp` (target `//src/unbound/audio:sound`):
  - `cueRecipe` switches over every kind;
  - `isPositional` lists the non-positional kinds, treats `k_fire`/`k_melee_swing` as centred when `source_id == listener_agent`, and returns true by default;
  - `voiceClass` is an exhaustive switch with no default;
  - `hasRemoteTimbre` covers fire, explosion, melee swing and bounce;
  - recipe helpers: `tone(wave, start_hz, end_hz, sweep_ms, decay_ms, gain = 1, attack_ms = 2)`, `noise(filter, from_hz, to_hz, sweep_ms, decay_ms, gain = 1, q = 0.707, attack_ms = 1)`;
  - `hitConfirmedRecipe()`: fundamental `hitLocalRecipe().nominal_hz * 32` = 55 × 32 = 1760 Hz, longest layer 2 + 260 = 262 ms;
  - `killRecipe()` nominal 0.75 × 1760 = 1320 Hz; `hitMidairRecipe()` nominal 55 × 48 = 2640 Hz.
- `src/unbound/audio/synth.hpp`: `SynthLayer` has `fm_ratio`, `fm_index` and `operator==`. `recipeDurationNs` is the maximum over layers of delay + attack + hold + decay.
- `src/unbound/audio/sound_mixer.cpp` `kindVolume` switch (default 1).
- `src/unbound/audio/voice_budget.cpp` `isMonophonic`: `k_hit_local`, `k_hit_confirmed`, `k_hit_midair`. `voice_budget.hpp` `admitOneShot` Doxygen names those three.
- `src/unbound/session/sound_feed.hpp`/`.cpp` (target `//src/unbound/session:sound_feed`):
  - `hitSoundEvent(kind, play_at_ns, epoch_ns)` with `\pre kind is k_hit_local, k_hit_confirmed or k_hit_midair`;
  - `authoritativeHitSounds(events, local_agent, now_ns, epoch_ns)`: `{k_hit_local, hitConfirmSoundEvent(confirm)}` when `hitConfirmFor` is set, else empty;
  - `authoritativeEventSounds(events, agents, now_ns, epoch_ns, scheduled_explosions)`: fires, swings, explosions, bounces;
  - `meleeSwingSounds` and `ownerVelocity` are the pattern for per-event sounds;
  - `toSoundVec3(Vec3Point<ExactLength>)`.
- Callers, both unchanged by this plan:
  - `session/session_sounds.cpp` `pushAuthoritativeFeedback` calls `authoritativeHitSounds` (line 128);
  - `produceAuthoritativeSounds` calls `authoritativeEventSounds` (line 182);
  - both run in `local_session.cpp` and `host_session.cpp`.
- `BucklerBlockEvent {source_owner, target_agent, absorbed, position, weapon, dropped}` in `unbound/state/events.hpp`; `WorldStepEvents::buckler_blocks`. A disc's direct hit and its contact blast in one tick give two events on the same wielder.
- `blockedHitFor(events, agent_id)` in `net/game_events.hpp` comes from PLAN-buckler-block-marker, which must be merged first. It gives the target of the first block by `agent_id` on another agent, on a tick with no confirmed hit by `agent_id`.

## Design

- Modules: `audio` (kinds, recipes, placement, class, volume, monophony) and `session` (`sound_feed`). No new edge: `sound_feed` already depends on `net:game_events` and `state:events`.
- `k_buckler_block`: one per wielder per tick. A disc's direct hit and blast are one sound, not two superimposed. It sits at the first event's `position` (the buckler centre), with `source_id` the wielder. It is positional for every listener except the wielder, for whom it is centred (as `k_fire` is for the shooter). Voice class `k_impact` (as bounces and swings), so the per-source cap of the voice budget limits a chaingun stream on one buckler.
- `k_hit_blocked`: at most one per tick, for the local agent only, when `blockedHitFor` is set. It replaces the hit duo on that tick (no `k_hit_local`: no hitpoints left the target's body). Non-positional, voice class `k_feedback`, monophonic like the duo, volume channel `hit_confirmed`.
- Recipes (engineering, tuned in playtest; in `sound_cues.cpp` beside the hit recipes):
  - `hitBlockedRecipe()`: a dull clack an octave below the pling. Fundamental `f = hitConfirmedRecipe().nominal_hz * k_blocked_ratio` with `constexpr double k_blocked_ratio = 0.5` (880 Hz). Layers `tone(k_triangle, f, f, 0, 90, 1.0, 1.0)` and `noise(k_bandpass, 2500, 2500, 0, 25, 0.5, 1.5, 0.5)`; gain 0.22; nominal `f`. Duration 91 ms, below the pling's 262 ms.
  - `bucklerBlockRecipe()`: a falling energy ping. Layer 1 is `tone(k_sine, 1800, 1200, 80, 220, 1.0, 1.0)` with `fm_ratio = 2.0` and `fm_index = 0.8`. Layer 2 is `noise(k_highpass, 5000, 5000, 0, 40, 0.4)`. Gain 0.3; nominal 1800. Duration 221 ms.
- Neither new kind has a remote timbre (`hasRemoteTimbre` unchanged), and neither reads `weapon` or `intensity`.
- The enum values are appended after `k_voice_line`, so every existing value keeps its number.

### Public API sketch

```cpp
// src/unbound/audio/sound_types.hpp
enum class SoundKind : std::uint8_t {
    // ... existing values unchanged, k_voice_line last of them ...
    k_buckler_block,  ///< a raised buckler absorbed a hit: placed at the buckler, centred for the
                      ///< wielder (source_id)
    k_hit_blocked,    ///< the listener's shot was absorbed whole by another agent's buckler: plays
                      ///< instead of the hit duo
};

/// \detail `hit_local` scales k_hit_local, `hit_confirmed` k_hit_confirmed, k_hit_midair,
///   k_hit_blocked and k_kill, `hurt` k_hurt, `voice_line` k_voice_line. Every other kind plays
///   at 1.
struct SoundKindVolumes { /* unchanged fields */ };
```

`SoundEvent` Doxygen, `source_id` sentence: add "the wielder for k_buckler_block".

```cpp
// src/unbound/audio/sound_cues.hpp, cueRecipe \detail, two new bullets:
///   - k_buckler_block: fixed (weapon, intensity and origin ignored); differs from every other
///     kind's recipe; at least one layer with end_hz < start_hz (falling);
///     recipeDurationNs <= 400 ms.
///   - k_hit_blocked: differs from k_hit_local, k_hit_confirmed, k_hit_midair and k_kill;
///     nominal_hz = 0.5 x the k_hit_confirmed nominal_hz; recipeDurationNs below
///     k_hit_confirmed's.

// isPositional \detail becomes:
/// \detail false for k_hit_local, k_hit_confirmed, k_hit_midair, k_hit_blocked, k_hurt, k_crash,
///   k_flag_grab, k_flag_drop, k_flag_capture and k_kill; false for k_fire, k_melee_swing,
///   k_buckler_block and k_death whose source_id is set and equals `listener_agent`; false for
///   k_death without a source_id; true otherwise (origin plays no part). k_voice_line: (unchanged).

// voiceClass \brief becomes:
/// \brief k_bounce, k_melee_swing, k_buckler_block -> k_impact; k_fire -> k_fire; k_explosion ->
///   k_explosion; mine cues, k_death -> k_alert; hit duo, k_hit_midair, k_hit_blocked, k_hurt,
///   k_crash, k_kill -> k_feedback; flag cues, k_voice_line -> k_announcer.
```

```cpp
// src/unbound/audio/voice_budget.hpp, admitOneShot \detail: "If incoming.kind is k_hit_local,
//   k_hit_confirmed, k_hit_midair or k_hit_blocked and `active` holds a voice of that kind ->
//   k_steal it (the lowest index; the four feedback cues are monophonic, ...)". Rest unchanged.
```

```cpp
// src/unbound/session/sound_feed.hpp

/// \brief One k_buckler_block per wielder of `blocks`: for each BucklerBlockEvent whose
///   target_agent no earlier element of `blocks` has, origin `origin`, weapon k_none, source_id
///   the target_agent, source_position toSoundVec3(the event's position), source_velocity
///   ownerVelocity(agents, target_agent), play_at now_ns, epoch `epoch_ns`; in order of first
///   appearance. Empty in, empty out. Pure.
[[nodiscard]] std::vector<SoundEvent> bucklerBlockSounds(
    std::vector<BucklerBlockEvent> const& blocks, std::vector<PlayerState> const& agents,
    SoundOrigin origin, std::int64_t now_ns, std::int64_t epoch_ns);

/// authoritativeEventSounds \detail: append "then bucklerBlockSounds(events.buckler_blocks,
///   agents, k_local, now_ns, epoch_ns). Order: fires, swings, explosions, bounces, blocks."

/// \brief A feedback one-shot of `kind` at play_at_ns: (unchanged text).
/// \pre kind is k_hit_local, k_hit_confirmed, k_hit_midair or k_hit_blocked.
[[nodiscard]] SoundEvent hitSoundEvent(SoundKind kind, std::int64_t play_at_ns,
                                       std::int64_t epoch_ns);

/// \brief The authoritative feedback of the local agent's shots this tick: when
///   hitConfirmFor(events, local_agent) is set, {hitSoundEvent(k_hit_local, now_ns, epoch_ns),
///   hitConfirmSoundEvent(that confirmation, now_ns, epoch_ns)} (local detection and confirmation
///   are the same fact here); otherwise, when blockedHitFor(events, local_agent) is set,
///   {hitSoundEvent(k_hit_blocked, now_ns, epoch_ns)}; empty otherwise. Pure.
[[nodiscard]] std::vector<SoundEvent> authoritativeHitSounds(WorldStepEvents const& events,
                                                             std::uint64_t local_agent,
                                                             std::int64_t now_ns,
                                                             std::int64_t epoch_ns);
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/audio/sound_types.hpp` | `//src/unbound/audio:sound_types` | 75 |
| `src/unbound/audio/sound_cues.hpp`, `voice_budget.hpp` (Doxygen) | `//src/unbound/audio:sound` | 43 |
| `src/unbound/session/sound_feed.hpp` | `//src/unbound/session:sound_feed` | 32 |

`sound_types.hpp` gets two appended enum values and Doxygen. Every exhaustive switch over `SoundKind` is in `sound_cues.cpp` (checked: the other users, `sound_mixer.cpp` and `voice_budget.cpp`, use a default or an `||` chain), so step 1 and its switch cases build together.

Size: 8 files:
- `sound_types.hpp`;
- `sound_cues.hpp`, `sound_cues.cpp`, `sound_mixer.cpp`;
- `voice_budget.hpp`, `voice_budget.cpp`;
- `sound_feed.hpp`, `sound_feed.cpp`.

Two modules. About 40 coder turns.

### Derived data

- Kernel hash, snapshot version, wire, replays: unchanged.
- The mixer's cue cache keys on `SoundKind`, so the new kinds get their own entries. Nothing persisted.
- STATUS.md (sound section, buckler bullet) and P-WPN-69 ("no flash or sound yet"): the orchestrator updates both at merge.

## Acceptance criteria

- `SoundKind` ends `..., k_voice_line, k_buckler_block, k_hit_blocked` with the comments above. `SoundKindVolumes`'s Doxygen names `k_hit_blocked` under `hit_confirmed`.
- `cueRecipe`, `isPositional` and `voiceClass` handle both kinds as documented. `kindVolume` maps `k_hit_blocked` to `hit_confirmed`. `isMonophonic` includes `k_hit_blocked`.
- `bucklerBlockSounds` exists and behaves as documented. `authoritativeEventSounds` appends its result last.
- `authoritativeHitSounds` returns exactly `{k_hit_blocked}` on a blocked-only tick and the duo, unchanged, on a confirmed hit.
- In local play and on the host, a pistol round absorbed whole by a facing buckler queues one `k_buckler_block` at the buckler and, for the shooter, one `k_hit_blocked` and no `k_hit_local` or `k_hit_confirmed`. This is the smoke test below.

## Test contract

`cueRecipe` / `cueDurationNs`:
- `k_buckler_block` is the same recipe for every weapon, for intensity 0 and 1, and for both origins. It differs from every other kind's recipe (all weapons and both origins for `k_fire`, `k_explosion`, `k_bounce`; intensity 0 and 1 for `k_hurt`, `k_crash`). It has a falling layer and lasts at most 400 ms.
- `k_hit_blocked` differs from `k_hit_local`, `k_hit_confirmed`, `k_hit_midair` and `k_kill`. Its `nominal_hz` is half of `k_hit_confirmed`'s, and its duration is below `k_hit_confirmed`'s.
- Both have 1..`k_max_synth_layers` layers.

`isPositional`:
- `k_buckler_block` with `source_id` = listener → false;
- `source_id` = another agent → true;
- no listener (free camera) → true;
- `k_hit_blocked` → false for every listener.

`voiceClass`: `k_buckler_block` → `k_impact`; `k_hit_blocked` → `k_feedback`.

`admitOneShot`:
- an incoming `k_hit_blocked` with an active `k_hit_blocked` → `k_steal` of it;
- with an active `k_hit_confirmed` only → not stolen for kind (normal rules).

Mixer: `k_hit_blocked` plays at the `hit_confirmed` volume (via the mixer's public surface, as the existing volume tests do).

`bucklerBlockSounds`:
- empty → empty;
- one event → one sound with the documented fields;
- two events on the same wielder → one sound at the first event's position;
- events on two wielders → two sounds, first-appearance order;
- a wielder absent from `agents` → zero velocity.

`authoritativeEventSounds`: with one fire and one block event, the block sound comes after the fire sound.

`authoritativeHitSounds`:
- confirmed hit → the duo (unchanged);
- blocked-only → one `k_hit_blocked`, origin `k_local`, no source;
- confirmed plus blocked → the duo only;
- own splash block → empty;
- neither → empty.

Smoke scenario. Run `stepWorld` with the setup of `buckler_block_smoke_test.cc`'s `APistolDirectHitFacingIsPaidInEnergyAndAwayReachesTheShield`: B fires one pistol round at a raised, facing A after the setup. On the impact tick's events:
- `authoritativeEventSounds(events, world.agents, ...)` holds exactly one `k_buckler_block`, with `source_id` A and position the event's;
- `authoritativeHitSounds(events, B, ...)` is `{k_hit_blocked}`;
- `authoritativeHitSounds(events, A, ...)` is empty.

The same round into A's back gives no `k_buckler_block`, and the duo for B.

Do not test: the recipes' layer values, gains or frequencies beyond the documented relations; PCM output.

## Playtest steps

P-AUD-17 Buckler block sounds. Run `./play --host` and a second `./play --connect 127.0.0.1` on the other team. Use testbed, tdm, 3D, headphones. One player raises the buckler (melee Buckler); the other fires a disc launcher, then a chaingun.
- Host as the buckler player, joiner shooting: each blocked hit plays a short falling ping, centred (your own buckler). From behind, the usual hurt sound plays instead.
- Host as the shooter, joiner raising:
  - each blocked hit plays a dull clack in place of the hit pling;
  - the ping comes from the joiner's position: turn your head and it moves.
  - A hit from the side that reaches the shield plays the normal pling.
- Chaingun on a raised buckler: the pings stay a readable rattle and do not swamp the gun.
- Wrong: silence on a block; the hit pling on a fully blocked hit; two pings for one disc; the ping centred for the shooter.
- Over-corrected: the ping louder than the disc's explosion.
- Judge for the developer: does the clack read as "blocked" and not as "hit"?

(Joiners and replays get these sounds with PLAN-buckler-block-net.)

## Sequencing

1. Audio:
   - append both kinds to `SoundKind` and update the Doxygen of `SoundKindVolumes` and `SoundEvent`;
   - in the same commit, add their cases to `cueRecipe` (with `hitBlockedRecipe`, `bucklerBlockRecipe` and `k_blocked_ratio`), `isPositional` and `voiceClass`, `kindVolume` in `sound_mixer.cpp`, and `isMonophonic` in `voice_budget.cpp`;
   - update the Doxygen of `sound_cues.hpp` and `voice_budget.hpp`.

   Builds alone, and nothing emits the kinds yet.
2. `sound_feed`:
   - add `bucklerBlockSounds`;
   - append it in `authoritativeEventSounds`;
   - add the blocked branch of `authoritativeHitSounds`;
   - widen `hitSoundEvent`'s `\pre`;
   - include `src/unbound/net/game_events.hpp` if not already included.

   Needs PLAN-buckler-block-marker's `blockedHitFor` on `main`.

Parallel: shares no file with PLAN-buckler-block-flash. With PLAN-buckler-block-marker it shares no file, but step 2 needs that plan merged first.

## Out of scope / follow-ups

- **PLAN-buckler-block-net**:
  - `liveNetEventSounds` and `playbackSoundEvents` turn `k_buckler_block` net events into `bucklerBlockSounds`-shaped cues;
  - `hitConfirmSoundEvent` maps a `blocked` confirmation to `k_hit_blocked` for joiners.
- A "buckler broke" sound when `dropped` is set.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (engineering recipe values; 1760 Hz pling and 262 ms from `hitConfirmedRecipe`), and every relation was recomputed (880 Hz = 0.5 × 1760; 91 ms < 262 ms; 221 ms ≤ 400 ms; 880 ≠ 1320 kill, ≠ 2640 midair).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none.
- [x] Playtest and issue IDs are free or exist (P-AUD-17 free); no scene; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; `sound_types.hpp` edit is additive and builds with its switch cases in step 1; 8 files, 2 modules.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
