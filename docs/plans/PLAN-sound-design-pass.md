# PLAN-sound-design-pass: a real sound engine (spatial, Doppler, tape-like replay) and a new sound set

Status: ready (prerequisite: the developer's simulation chaingun spin-up commit is on main before step 1 starts; step 7 reads its state, see "Prerequisite")
High pair: no (the hard logic is pure and unit-tested: spatial/Doppler math, synthesis, voice admission, mixer; the only sim-side change is one new event in the `stepWorld` side channel, kernel identity hash unchanged)
Developer decisions (relayed 2026-10-02): D1 synthesized only, per-sound WAV override stays a follow-up; D2 one plan, nine steps, one merge; D3 the chaingun spin-up exists in the sim on the developer's machine and lands first, the spin loop follows the sim's spin state; D4 severity = `amount / (amount + pool_after)`, kept in one pure function so it can be swapped; D5 thump and pling are an audio-only ping cue: the thump plays whenever the local sim detects a hit, the pling when the confirmation arrives, no offset, no suppression; D6 (developer's question "can the bounces not be reliably deduced locally from the fire events?") bounces are deduced locally on every live path; only replay recordings carry a bounce record.
Backlog source: docs/backlog/sound-design-pass.md (d4d9198)
Concept sources:
- `csvs/unbound - numbers - weapons.csv` rows `,small chaingun,s,large projectile,3000,fast,medium,-,none,spinup 0.25[s],,`, `,medium chaingun,m,...,spinup 0.5[s],,`, `,large chaingun,l,...,spinup 0.75[s],,` (the spin-up the sim implements per D3; the spin loop follows the sim's state, the sound copies none of these numbers).
- `csvs/unbound - weapons - public summary.csv` rows `,chaingun,"heavy fast projectiles, high rof, small spinup time, no reload, best at continuous damage",` and `,,(large),"pair of two 4-barrel chainguns in one chassis, increased spinup"` (the heavy's "two spinners" are the large chaingun's two barrel clusters).
- `csvs/unbound - core features.csv` row `,positional audio for coms,e.g. mumble interface` (stretch goal; informs the voice-chat verdict, not built here).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Playtesters complain about the stand-in sounds (draft: "They were stand-ins and shall be refined"); the chaingun draws most of it.
This plan replaces the one-shot tone player with a small voice engine: every sound is placed by distance and pan, pitched by Doppler, follows the replay tape (slower, faster, reversed, paused), and competes for a bounded voice pool, so a chaingun at 25 rounds/s and a sky full of rounds cannot starve explosions or feedback cues.
On top of it comes the requested sound set: per-weapon fire, per-payload explosions, per-projectile fly-bys and bounces, ski hum, overcharge buzz, chaingun spin, the hit/confirm duo, severity-scaled hurt and crash, and three flag announcer cues (TARGET.md feature horizon item 2, "richer sound design remain[s]").

## Scope

- In:
  1. Audio module re-cut: data leaf `audio:sound_types`, queues `audio:sound_queue`, algorithms in `audio:sound` (spatial, synth, cues, voices, voice budget, mixer), `audio:sound_player` keeps only SDL device I/O. `sound.hpp`/`sound.cpp` are deleted.
  2. Spatial placement for every positional one-shot on every path (fixes the host/local defect below) and for every loop; fly-by gain curve.
  3. Doppler for every positional voice, exaggerated ×1.5 (tuning parameter -> may go to dev settings as temporary home, will be removed once fixed), clamped to one octave each way.
  4. Tape semantics driven by the replay/spooling clock: |rate| scales pitch and speed of every playing voice; negative rate plays one-shots reversed and aligned so they end at their event time; pause holds voices silent; jumps, direction flips and live/spooled switches flush.
  5. Voice budget: global one-shot cap, per-source cap, class-priority stealing, per-kind loop caps.
  6. Procedural sound set (synthesized, no assets; D1): per-weapon-family fire with size pitch, per-payload explosion scaled by blast load, melee and mine cues kept, per-projectile bounce, fly-by loops, ski hum (modulated by speed), overcharge buzz, chaingun spin loop following the sim's spin level (two rotors on the large chaingun, one per barrel cluster), hit thump and confirm pling as a consonant ping cue, hurt and crash scaled by severity, flag grab, drop and capture.
  7. Sim/wire additions the cues need: `BounceEvent` from `stepWorld`; locally deduced bounces on a joined client (`PredictedTick::bounces`, `RemoteProjectileReconstructor::bounces()`), no bounce on the network; a record-only `NetEventKind::k_bounce` in replay files; `PredictedTick::local_hit`; `k_damage_taken` host-to-joiner message.
  8. Loop dropout grace (closes ISSUES "Attach hum still does not sound continuous" part (a)).
  9. Remote and playback event spreading so a batch of chaingun events keeps its rhythm.
- Out (non-goals and follow-ups; the coder must not add them):
  - Proximity voice chat (not "super easy", see the verdict at the end of Design); a Mumble positional-audio link as the cheap alternative the concept row names. Both are follow-ups for a new backlog item.
  - Sample/asset playback (WAV override), D1.
  - Any change to the sim's chaingun spin-up (D3: it is the developer's commit; this plan only reads it).
  - Kill/death sounds, a `NetGameEvent` kind for melee swings, mine beeps and melee in playback, hit/hurt sounds in replay files, team-aware announcer variants, a flag-return cue, occlusion/reflections, the dev time scale (`app/time_scale.hpp`) driving the tape rate, bounces off agents and other rounds, the ALSA-only Linux SDL build (ISSUES "Bazel-built SDL3 has only X11 + ALSA backends").
  - No config keys, no key bindings, no change to `master_volume_percent`.

## Current state

- `src/unbound/audio/sound.hpp` (one header, data and algorithms mixed): `SoundKind {k_fire, k_explosion, k_melee_swing, k_mine_armed, k_mine_alert}`, `SoundOrigin {k_local, k_remote}`, `SoundVec3`, `SoundEvent {kind, origin, weapon, source_position, play_at_ns, playback_rate}`, `ToneSpec`, `synthesize()`, `renderTone()`, `retimeTone()`, `ListenerPose {position, facing_yaw}`, `Spatialization`, `StereoGain`, `spatialize()`, `stereoGainFrom()`, `LoopKind {k_jet, k_attach}`, `LoopSource {agent_id, kind, position, carve_work, rate}`, `loopPitchScale()`, `LoopQueue`, `LoopVoice`, `SoundQueue`, `SoundMixer` (pre-rendered PCM scheduled on a timeline). `k_playback_rate_min = 0.25`, `k_playback_rate_max = 4.0`.
- `audio/sound_player.cpp` `runSoundThread`: own `std::jthread` (started in `app/main.cpp:1064`), SDL3 `SDL_OpenAudioDeviceStream` F32 stereo 44100 Hz, polls every 5 ms, keeps two 10 ms chunks queued (`SDL_PutAudioStreamData`); diffs the loop replace-set into `LoopVoice`s keyed `(agent_id, kind)`. SDL's own device thread only pulls the stream. Mixing never runs on a sim thread.
- **Defect found while planning:** `sound_player.cpp` places a one-shot only when `origin == k_remote`; `k_local` plays centred at full gain. The host and local paths push every event as `k_local` (`session.cpp` `produceAuthoritativeSounds` → `pushEventSounds(..., SoundOrigin::k_local, ...)`, `pushMineSoundCues(..., k_local, ...)`, `SoundDiffer` in simulated-ping mode), so on the host and in local play every bot's and joiner's shot and every explosion is centred and unattenuated. Only a joined client places remote sounds.
- Producers (all after `stepWorld` returns, never inside it):
  - `app/session.cpp`: `SoundDiffer` (predicted path, seen-set), `lookAheadExplosions` + `produceAuthoritativeSounds` + `pushEventSounds` (local and host), `pushMineSoundCues`, joined client's `k_game_events` case (session.cpp ~2815: `k_fire`/`k_explosion` of others at `nowNs()`), `publishHitConfirmation` (`isLocalConfirmedHit`) and the joined client's `k_hit_confirm` case (both only flash the hit marker today), `LiveSpool::liveSounds` mutes live sounds while spooled.
  - `app/session_feed.cpp`: `collectLoops` (jet from `body.jetting`, attach from `ui::isFaceGripLoaded`, `carveWork`), `pushPlaybackSounds` (file-local: `k_fire`/`k_explosion` of `k_game_events` in `oneShotsBetween(prev, p)`, pushed at now with `playback_rate`), `SpoolPublisher::publish` (loops empty while paused, `rate` = percent / 100).
  - `app/replay_thread.cpp` uses `SpoolPublisher`. `replay/reader.hpp` `oneShotsBetween(from, to)` returns (from, to] forward, [to, from) newest-first in reverse.
  - Listener: `app/main.cpp` ~3630 publishes `ListenerPose` per frame (ego feet from the published `PlayerState snapshot`, mouselook yaw); spectating, `ui::listenerPose` (`ui/spectate.hpp`, deps `audio:sound` for the type) picks the followed agent or the fly camera.
- Event data available today:
  - `physics/events.hpp` `WorldStepEvents`: `damage` (`DamageEvent {source_owner, target_agent, amount, position, velocity, source, weapon, flag_drop}`, `DamageSource {k_projectile, k_explosion, k_melee, k_environment, k_collision}`), `deaths`, `fires` (`FireEvent.velocity` is the round's launch velocity, not the shooter's), `explosions`, `despawns`, `melee_swings`, `flags`, ... No bounce event exists.
  - `net/game_events.hpp` `NetEventKind {k_fire, k_explosion, k_despawn, k_attach}`, 106-byte fixed record, decoder rejects a kind byte past `k_attach`.
  - `net/messages.hpp` `k_hit_confirm = 16` (host → joiner, target id, at most one per tick, `amount > 0`, `game_host.cpp:1012`). A joined client has no damage events of its own and no message telling it it was hit.
  - `world/match_event.hpp` `MatchEventKind::k_flag_taken`, `k_flag_dropped` (detail 0 dropped, 1 thrown), `k_flag_captured`: reach every path (host/local `matchEvents()`, client `k_match_event`, replay one-shots).
  - `client/game_client.hpp` `GameClient::predict` steps with a `WorldStepEvents` it discards except `actions`/`attach_refused`.
  - `PlayerState`: `body.velocity`, `body.jetting`, `body.skiing`, `vitals.shield`, `vitals.armor`, `vitals.overcharge_remaining_ns`, `slots.current`, `slots.cooldown_remaining` all ride the snapshot (`sync/serialization.cpp` 596-663), so remote agents' loops need no wire change.
  - Chaingun spin presentation: `animation/weapon_motion.hpp` `chaingunSpinAngle(state, slot, now)`: barrels turn while the slot's weapon is a chaingun and `cooldown_remaining[slot] > 0`. No sim spin-up in this repo yet (D3: it exists on the developer's machine and lands before this plan). Chaingun cooldowns (`unbound/common/weapon/weapons.hpp`): s 66.7 ms, m 50 ms, l 40 ms; launch 833 m/s, lifetime 1.5 s (up to ~37 rounds of one large chaingun aloft).
  - `ProjectileState` (physics/projectile.hpp) already has a transient, never-serialized `stuck_this_tick` set by `stepProjectile` and read by `stepWorld`; `contactRule(p, now).bounces` decides reflection; `k_bouncy`, `k_hover`, `k_landing` bounce. `client/remote_projectile_reconstructor.cpp` `step()` re-simulates every remote round from its `k_fire` through `stepProjectile` against `worldSolids(map, deployables)`, catching up several ticks in one call when the event arrived late; it never collides rounds with agents (the server's `k_attach`/`k_despawn`/`k_explosion` end them). `GameClient::predict` steps own rounds through `stepWorld`. `GameHost` feeds recordings through its own `feedRecord` path (`game_host.cpp` ~987), separate from `joiner.pending_events`; a client-role recording records received datagrams via `RecordingSession::clientMessage`.
- Replay clock: `replay/playback_clock.hpp` percent in ±{5..400} step 5, never 0, `paused()`.
- STATUS.md "**Sound** (`src/unbound/audio`)" describes the old engine. ISSUES touched: "Sounds are synthesized tones, not samples" (stays open as the asset follow-up if Q1 = synth), "Attach hum still does not sound continuous" (a) closed by the loop grace, (b) stays; "Replay-playback leftovers" (f) and (h); "Live-spooling leftovers" (c) unchanged; "Kill/death sounds", "Melee leftovers" (a) unchanged.
- SDL3 3.4.14 (`MODULE.bazel`, `third_party/sdl3`): the stream API used today is all this plan needs. `SDL_SetAudioStreamFrequencyRatio` exists but is not used: it would retime the whole device stream (latency jumps, no reverse, no per-voice Doppler).

## Design

### Threads and data flow (unchanged shape, nothing enters `stepWorld`)

- **Session threads** (`runPhysicsThread`, `runHostThread`, `runClientThread`, `runReplayThread`) produce, after `stepWorld`/`predict`/the reader returns: one-shot `SoundEvent`s into `SoundQueue`, and once per iteration a `SoundScene` (tape state, sample time, loop sources incl. fly-by candidates) into `SoundSceneQueue` (latest wins). Positions and velocities come from the world each thread already publishes: authoritative state (local, host), predicted + reconstructed world (`render_world`, joined client), `reader.worldAt(p)` (replay, spooled).
- **Main/render thread** publishes `ListenerPose` per frame (position, **velocity**, yaw, **listened agent id**) from the same published `PlayerState` it uses today (not the sub-tick interpolated draw position; the 10 ms gain/pitch smoothing hides the tick steps).
- **Sound thread** (`runSoundThread`) owns one `SoundMixer`: each 5 ms poll it hands the mixer the latest listener and scene, then the drained events, then renders 10 ms chunks until ~20 ms are queued. All synthesis, placement, Doppler, tape and voice allocation run here.
- **Sim**: the only change is `stepWorld` appending `BounceEvent`s to its `WorldStepEvents` side channel from a new transient `ProjectileState::bounced_this_tick` (never serialized). The sim's chaingun spin-up state (D3) is read, never written. Deterministic (pure function of the step), no clock, no RNG. `k_kernel_identity_hash` must not change.

### Spatialisation and Doppler

- Gain/pan: `spatialize` unchanged (near 3 m, inverse distance, taper to 0 at 150 m); fly-bys use `flybyGain` (full within 2 m, inverse beyond, taper to 0 at 30 m) on the closest approach of the source's extrapolated path during the chunk (`closestApproachMm`), so a round crossing 8 m per tick is not missed between samples.
- Positional rule (`isPositional`): feedback cues (hit duo, hurt, crash) and announcer cues (flags) are never placed; `k_fire` and `k_melee_swing` whose `source_id` equals the listener's agent are not placed (your own gun is "you"); everything else is placed, explosions and bounces always, even your own. `SoundOrigin` keeps selecting only the timbre (local crisp, remote dull), never placement. This fixes the host/local defect.
- Doppler (`dopplerFactor`): with u the unit vector from source to listener, s = v_source·u and l = −v_listener·u, each × 1.5, factor = (c + l)/(c − s), c = 343 m/s, clamped to [0.5, 2.0]; a non-positive denominator gives 2.0. Applied per chunk to every positional voice (one-shots keep their push position and velocity; loops use the extrapolated scene source), smoothed per sample with the existing 10 ms constant.
- Velocities: listener = listened agent's `body.velocity` (ego, followed agent), zero for a fly camera (camera motion is not a body; avoids pitch wobble when panning). Loop sources = `body.velocity` / `ProjectileState::velocity`. One-shots: `k_fire`/`k_melee_swing` carry the shooter's `body.velocity` (`ownerVelocity`, looked up in the producing thread's world), `k_bounce` the round's post-bounce velocity, everything else zero.
- Extrapolation: scene sources move by velocity × tape rate × (chunk time − `scene.stamp_ns`), capped at 50 ms (`extrapolatePosition`); the listener is not extrapolated (it is republished every frame).

### Tape: replay rate and direction (decision)

Decision: **one tape model for everything audible**, driven by the existing playback clock, applied in the mixer to voices that are already playing (not baked into PCM at push time as `retimeTone` did).
- `TapeState {rate, epoch_ns}` rides every `SoundScene`. Live play: rate 1. Replay and spooling: rate = percent / 100, 0 while paused. `tapeSpeed(rate)` = sign(rate) × clamp(|rate|, 0.25, 4) (0 for 0): the pitch and read speed of every voice; a slower clock plays as 25 % (existing band, PLAYTEST 845).
- Forward: a one-shot starts when the position crosses its event time (as today), spread inside the iteration: `play_at = now + (t − from) / |rate|`.
- Reverse: a one-shot is **played reversed and aligned to end at its event time**, like a tape: it starts when the position crosses `t + reverseLeadNs(cueDurationNs(e), rate)`, from its last sample backwards. The publisher queries `oneShotsBetween(prev, p − k_max_cue_duration_ns)` and `playbackSoundEvents` keeps those due. (Re-triggering forward cues while reversing was rejected: an explosion would boom after its fireball has already collapsed.)
- Rate change while voices play: they follow within one chunk (pitch and speed). Pause (rate 0): one-shots freeze their read position and fade to silence over 5 ms, and resume from there; loops are released (the publisher sends none while paused, as today).
- Flush: `epoch_ns` is the steady-clock time the current uninterrupted stretch of tape began. A new epoch starts on: session-thread start, a clock jump, a sign change of the speed, entering spooling, returning live. The mixer keeps the largest epoch seen (scene or event): voices of an older epoch fade out over 10 ms, events of an older epoch are dropped. Steady-clock epochs stay monotonic across session threads, so a new session never inherits a stale epoch.
- Doppler during playback uses the **recorded** velocities, not rate-scaled ones: reversed playback then sounds like the recording played backwards (the crowd-pleaser), and 4 × is the recording's Doppler at 4 × pitch.

### Voice budget (no starvation)

- Classes, ascending priority: `k_impact` (bounce, melee swing) < `k_fire` < `k_explosion` < `k_alert` (mine beeps) < `k_feedback` (hit duo, hurt, crash) < `k_announcer` (flags).
- One-shots (`admitOneShot`): at most `k_max_one_shot_voices = 32` and at most `k_max_voices_per_source = 3` of one (source, kind); `k_hit_local` and `k_hit_confirmed` are each monophonic (a new one replaces the playing one, D5); a full pool steals its lowest (class, audible gain, oldest) voice when that is below the newcomer's (class, gain), else the newcomer is dropped; a stolen voice fades over 5 ms; an inaudible newcomer (placement gain 0) is dropped. Chaingun fire cues are at most 0.6 × the weapon's cooldown long, so one gun normally holds one voice; the per-source cap is the backstop.
- Loops (`selectLoops`): per kind at most `loopCap`: jet 6, attach 4, ski 6, overcharge 4, spin 6, fly-by 8, by highest audible gain. Fly-by candidates exclude rounds owned by the listener's agent (your own rounds would whine beside your head) and kinds without a fly-by timbre.
- Loop grace: a loop that leaves the scene or the selection keeps sustaining for `k_loop_grace_ns = 150 ms` and is revived without restart if it returns (fixes the attach/ski flag flicker); while the tape rate is 0, loops release at once.
- Numbers above are engineering choices (CPU: ≤ 32 + 34 voices of ≤ 6 oscillators at 44.1 kHz on one thread), tuned in playtest, all in `voice_budget.hpp`.

### Prerequisite: the sim's chaingun spin-up (D3)

The developer's commit implementing the CSV spin-up in the simulation must be on main before this plan starts. The coder cannot know its names in advance and must look up, in that commit, before step 7:
- the `PlayerState` field(s) holding the spin state: name, type, units (accumulated spin time in ns, a fixed-point fraction, or a tick stamp), whether there is one value per slot, per chaingun or per agent, and whether the large chaingun keeps one value per barrel cluster or one for both;
- the sim's own constant(s) for the full spin-up time and whether spin-down is modelled (a decay rate or an instant reset);
- whether the field rides the snapshot (`sync/serialization.cpp`), so remote agents spin on a joined client and in replays.

The plan's contract is written against the CSV semantics, not those names: one pure adapter, `chaingunSpinLevels(state, slot)` in `app/sound_feed`, is the only code that reads the field and maps it to a spin level in [0, 1] per barrel cluster (0 = still, 1 = fully spun up, i.e. the CSV spin-up time of continuous fire reached), normalising by the sim's own constant (never a second copy of the CSV numbers). If the field does not ride the snapshot, the adapter returns 0 for agents whose value is not authoritative on that client, and the coder records it as a deviation for the orchestrator (do not change serialization in this plan).

### Chaingun

- Fire: short noise-band burst plus click per shot (one-shot per `FireEvent`, exact to the sim), size-pitched.
- Spin loop (`LoopKind::k_spin`): the producer publishes one per agent whose current slot holds a chaingun, with `spin_levels = chaingunSpinLevels(agent, slot)`. The voice has no ramp of its own: pitch and gain follow the published level (smoothed per sample with the 10 ms constant against tick steps), so the sound winds up, holds and winds down exactly as the sim does, and a shot never fires against a sound that is still winding. `spinRotorCount`: 1 for s and m, 2 for l (two detuned rotors ×1.0 and ×1.03, rotor i driven by `spin_levels[i]`; with one sim value for both clusters both get it), from the CSV row "pair of two 4-barrel chainguns in one chassis". The voice ends when released and both levels are 0.
- Remote batches: a joined client gets `k_game_events` in batches; `liveNetEventSounds` spreads a batch by its ticks (`play_at = now + min(tick − first tick, 100 ms)`), so four shots in one batch do not fire as one smear.

### Hit duo: an audio-only ping cue (D5)

- The **thump** (`k_hit_local`) plays every time the local sim detects a hit by the local player; the **pling** (`k_hit_confirmed`) plays every time the authority's confirmation arrives. No offset is added and nothing is rate-limited away: on host and local play both come from the same authoritative damage event and sound together; on a joined client the thump comes from prediction and the pling from `k_hit_confirm`, so the gap between them is the player's round-trip, heard. A thump without a pling is a predicted hit the server rejected; a pling without a thump (the server saw a hit prediction missed) still plays.
- Sources: authoritative paths: `authoritativeHitSounds` (one duo per tick with a hit, both at now). Joined client: `PredictedTick::local_hit` (a damage event of this predicted step with `source_owner == local`, another target, `amount > 0`; reconciliation replays never report; a reconcile that changes a round's path can let it hit again in a later predicted step, a rare second thump, accepted) and the existing `k_hit_confirm` (at most one per host tick).
- No pile-up without suppression: each of the two cues is monophonic (`admitOneShot` rule: a new `k_hit_local` replaces the playing `k_hit_local`, a new `k_hit_confirmed` the playing `k_hit_confirmed`, 5 ms fade), so a 25 Hz chaingun stream gives one clean onset per hit and per confirmation.
- Consonant pair, also at zero offset (contract relation): the pling's fundamental is exactly 32 × the thump's settled fundamental (five octaves: 55 Hz and 1760 Hz), so superimposed they fuse into one chord; the thump's layers stay at or below 8 × its fundamental and the pling's at or above its fundamental, so the bands do not mask each other.

### Getting hit and crash (which damage data reaches the consumer)

- Authoritative paths: `WorldStepEvents::damage` with `target_agent == ego` (amount, source); pool after the tick = ego `shield + armor` (0 when pruned).
- Joined client: nothing today. New reliable host → joiner `k_damage_taken = 41` per tick the joiner's agent took damage: `{amount (sum), pool_after, source (of the largest hit)}`, built by `damageTakenBy` (shared with the authoritative path). ~10 bytes, only to the victim. It carries raw numbers, so the severity rule lives on the client only.
- Severity (D4) lives in exactly one pure function, `hurtSeverity(amount, pool_after) = amount / (amount + pool_after)` (1 when the pool is gone): how close to death this hit brought you, the same for every suit. `hurtSoundEvent` is its only caller; swapping the rule touches that function and its test only. `k_environment` and `k_collision` give `k_crash` (the oomph), every other source `k_hurt`; both scale gain, length and brightness with severity.

### Bounces: deduced locally, recorded for replays (D6)

- `stepProjectile` sets `bounced_this_tick` when it reflects a surface contact (terrain, ceiling, map-edge wall, structure, deployable face) whose into-face speed is at least `k_bounce_event_min_speed_mm_s = 2000` (a resting or rolling round re-clamped every tick never fires; engineering choice). `stepWorld` (main projectile loop only, not `catchUpLateRound`) appends `BounceEvent {tick, owner, projectile_id, weapon, position, velocity (post-bounce)}`. Rebounds off agents and other rounds are resolved in `resolveProjectileCollisions`, outside `stepProjectile`, and are not bounces here.
- Where bounces come from, per path:
  - Local play and host: the authoritative `WorldStepEvents::bounces` (`server.events()`, `host.events()`), once per tick.
  - Joined client, own rounds: `PredictedTick::bounces`, the `BounceEvent`s of rounds owned by the local agent in the predicted step (`predict()` already has the step's events; reconciliation replays never report, so no seen-set is needed).
  - Joined client, remote rounds: `RemoteProjectileReconstructor::bounces()`, one `BounceEvent` per `stepProjectile` call of the last `step()` that set `bounced_this_tick`, including catch-up ticks (a flag-only read of the final state would lose bounces during catch-up). Played at once; a bounce inside a late catch-up is late by the same amount as the round itself.
  - Divergence from the server: only where the client's surfaces or path differ (a deployable the client has not seen yet, a remote round the server deflected off an agent or another round; the server's end events still end the round). Accepted for a sound.
  - Replay files and the live rewind buffer: a recorded world cannot replay `stepProjectile` cheaply in reverse or from interpolated low-fidelity worlds, so recordings get a record-only `NetEventKind::k_bounce = 4` in their `k_game_events`. Server role (host, dedicated server): `GameHost` adds `bounceNetEvents(events.bounces)` to the record feed only, never to `joiner.pending_events`. Client role: the client encodes this tick's deduced bounces (own + remote) as one `k_game_events` datagram (its adopted map generation) and passes it to `RecordingSession::clientMessage`, like the presented world it already records. Playback then treats `k_bounce` like any other one-shot, forward and reversed.
  - Nothing new crosses the network to a joiner: `toNetEvents` is unchanged, and a `k_bounce` received from a peer is ignored by every live consumer.
- Sound: per projectile body; intensity = clamp(|v| / weapon launch speed, 0, 1).

### Flags

`flagCueFor`: `k_flag_taken` → `k_flag_grab` (rising swoosh), `k_flag_dropped` → `k_flag_drop` (the same swoosh falling), `k_flag_captured` → `k_flag_capture` (four-note fanfare). Unplaced, class `k_announcer`, on every path (host/local `matchEvents()`, client `k_match_event`, replay one-shots).

### Synthesis (D1: synthesized, no assets)

Reason: every requested sound is parameterised by game state (size, payload load, severity, spin level, Doppler, tape), recipes are deterministic and testable as relations, reverse is free, and there is nothing to license, package (`dist/`, Windows zip) or load. `SynthRecipe` = up to six `SynthLayer`s: waveform (sine, triangle, square, saw, noise), exponential glide start → end Hz (for noise the filter cutoff glides), optional phase modulation, state-variable filter (low/band/high pass), linear attack, hold, exponential decay to −60 dB, tremolo, delay. Starting recipes (engineering, hand-tuned in playtest; all live in one table in `sound_cues.cpp`; nominal_hz in brackets):

| Cue | Starting recipe |
|---|---|
| fire pistol [900] | noise bp 2.2 kHz 70 ms + sine 900→300 Hz click 15 ms |
| fire shotgun [90] | noise lp 1.5 kHz 160 ms + sine 90→50 Hz |
| fire thumper [180] | sine 180→70 Hz 120 ms + noise lp 600 Hz |
| fire ball launcher [520] | sine 520→880 Hz 90 ms |
| fire chaingun s/m/l [1800] | noise bp 3.2 kHz Q 2 + square click 1.8 kHz 4 ms; total 0.6 × cooldown |
| fire disc s/m/l [340] | sine 340→220 Hz + noise bp 1 kHz→600 Hz 140 ms |
| fire shuriken s/m/l [680] | triangle 680→520 Hz + PM ratio 3.5 90 ms |
| fire impaler / impaler ex s/m/l [1100] | sine 1100→600 Hz 35 ms + saw lp 2 kHz 60 ms; ex adds sine 220 Hz 80 ms |
| fire grenade launcher s/m/l [240] | sine 240→140 Hz 80 ms + noise lp 800 Hz |
| fire mortar [120] | sine 120→60 Hz 200 ms + noise lp 400 Hz 300 ms |
| fire railgun [1600] | saw bp 1.6 kHz + noise hp 4 kHz 20 ms + sine 3.2 k→800 Hz 120 ms |
| fire grapple [2000] | noise bp 1 k→3 kHz 60 ms |
| fire marker [1500] | sine 1.5 kHz 40 ms |
| fire protector [900] | as pistol, pitched ×1.2 |
| fire arm throw (every grenade, mine, ground mine, flag throw) [500] | noise lp 500 Hz 80 ms "whuff" |
| fire other (melee, shock lance, none) [880] | the old neutral blip |
| explosion explosive [150] | noise lp 2 k→300 Hz + sine 60→35 Hz sub; load law below |
| explosion impulse [90] | sine 90→40 Hz + noise lp 300 Hz, no crackle |
| explosion shock [220] | noise hp 3 kHz tremolo 40 Hz + saw 220 Hz 200 ms |
| explosion kinetic/other [150] | as explosive |
| melee swing, mine armed, mine alert | today's tones (alert nominal = 1.5 × armed) |
| bounce grenade / mine / ball / flag / other | sine 420 Hz 30 ms + noise bp 1.2 kHz / PM 1.4 kHz 50 ms "tink" / sine 600 Hz "boing" / noise lp 250 Hz 60 ms / sine 900 Hz 25 ms |
| hit local [55] | sine 110→55 Hz glide 40 ms, decay 140 ms + noise lp 200 Hz 30 ms (every layer ≤ 440 Hz) |
| hit confirmed [1760] | sine 1760 Hz + 3520 Hz ×0.3 + 5280 Hz ×0.1, attack 2 ms, decay 260 ms |
| hurt [160] | noise lp (600 → 2000 Hz with severity) + sine 160→90 Hz; 120 → 300 ms; ring sine 880 Hz ∝ severity above 0.5 |
| crash [140] | sine 140→60 Hz + noise bp 500 Hz; same severity law |
| flag grab / drop [300] | noise bp glide 300 Hz → 3 kHz (drop: 3 kHz → 300 Hz) 350 ms |
| flag capture [523] | square + triangle notes 523, 659, 784, 1047 Hz, 110 ms apart, last held 600 ms |
| loop jet | today's (accepted, unchanged) |
| loop attach | today's 110 Hz hum, carve pitch |
| loop ski | sine 82 Hz + 164 Hz ×0.3, lp, gain 0.14 |
| loop overcharge | square 100 Hz lp 1.2 kHz + 10 % noise, 7 Hz flutter, gain 0.12 |
| loop spin s/m/l | per rotor saw at base × (0.25 + 0.75 × its level), base 330 / 260 / 220 Hz, lp 1.5 kHz, gain 0.12 × its level |
| loop fly-by | bullet: noise bp 3.5 kHz Q 3; disc: PM 420 Hz tremolo 14 Hz; bolt: sine 2.4 kHz; grenade: triangle 180 Hz tremolo 6 Hz; mortar shell: sine 700 Hz; ball: sine 500 Hz |

Size law: s × 1.0, m × 0.84, l × 0.71 on every layer frequency. Remote law (k_fire, k_explosion, k_melee_swing, k_bounce with `k_remote`): frequencies × 0.8, gain × 0.7 (today's constants). Explosion load law (today's): scale = clamp(`yieldPropertiesForWeapon(w).explosion_peak_damage` / 500, 0.25, 2.5); frequency / √scale, duration × (0.6 + 0.7 scale), gain × (0.5 + 0.5 scale) capped. Rendered cues are cached in the mixer keyed by (kind, origin, weapon, intensity quantised to 1/16), cache cleared when it exceeds 512 entries.

### Modules, files, dependency direction

- `src/unbound/audio/` (namespace `unbound`):
  - `sound_types.hpp` → new `:sound_types` (data only; deps `//unbound/common:weapon`).
  - `sound_queue.hpp` → new `:sound_queue` (header-only; deps `:sound_types`).
  - `:sound` (algorithms): `spatial.hpp/.cpp`, `synth.hpp/.cpp`, `sound_cues.hpp/.cpp`, `voice_budget.hpp/.cpp`, `voice.hpp/.cpp`, `sound_mixer.hpp/.cpp`; deps `:sound_types`, `//unbound/common:weapon`. The `//src/unbound/physics:types` dep is dropped (the yield table is `unbound/common/weapon/projectile_properties.hpp`); remove `audio -> physics` from `scripts/dependency_rules.txt`.
  - `:sound_player`: deps `:sound`, `:sound_queue`, `//src/unbound/sync`, `//third_party/sdl3`.
  - Delete `sound.hpp`, `sound.cpp`; split `sound_test.cc` per header.
- `src/unbound/app/sound_feed.hpp/.cpp` → new `:sound_feed` (pure event/world → sound mapping): deps `//src/unbound/audio:sound_types`, `:sound` (cue durations, `hasFlyby`, `spinRotorCount`), `//src/unbound/physics:types` (incl. the sim's spin field), `//src/unbound/net:game_events`, `//src/unbound/net:messages`, `//src/unbound/replay:playback` (`TimedMessage`), `//src/unbound/ui:attach_support`, `//src/unbound/world:match_event`, `//unbound/common:weapon`. `:session` depends on it. `carveWork` moves here from `session_feed`; `collectLoops` is deleted.
- `ui:spectate` deps `audio:sound_types` instead of `audio:sound` (package edge `ui -> audio` stays, narrower).
- `physics/events.hpp` (`BounceEvent`, `WorldStepEvents::bounces`), `physics/projectile.hpp/.cpp` (`bounced_this_tick`, `k_bounce_event_min_speed_mm_s`), `physics/world_step.cpp`.
- `net/game_events.hpp/.cpp` (record-only `k_bounce`, `bounceNetEvents`, `damageTakenBy`), `net/messages.hpp/.cpp` (`k_damage_taken = 41`, `DamageTakenData`), `server/game_host.cpp` (send `k_damage_taken`; bounces into the record feed only; add `k_damage_taken` beside `k_hit_confirm` in the inbound ignore list ~720), `client/game_client.hpp/.cpp` (`local_hit`, `bounces`), `client/remote_projectile_reconstructor.hpp/.cpp` (`bounces()`; `case k_bounce: break;` in `ingest`), `client/remote_explosion_feed.cpp` unchanged (filters by kind).
- No new package edge; no new third-party dependency; Linux and Windows use the same SDL3 stream path.
- Wire: `MessageType` gains 41 (host → joiner); `NetEventKind` gains 4, which only replay files carry; no layout change of existing records; replays recorded before load unchanged (dev formats unversioned). No map format, config or KEYS.md change.

### Proximity voice chat verdict: not "super easy", left out

- Capture: SDL3 can open a recording device on both OSes, but the Bazel Linux SDL build has only the ALSA backend (ISSUES), plus device choice, permission prompts and echo on speakers; a push-to-talk binding and a mute UI are needed.
- Codec: SDL has none; raw 16 kHz mono is 256 kbit/s per talker, so Opus (libopus) becomes a new third-party dependency to build for Linux and for Windows clang-cl, plus a jitter buffer and loss concealment.
- Transport: the `Channel` is UDP with a reliable layer for events; voice needs a new unreliable sequenced message pair and per-receiver sequencing; the `WebSocketChannel` path must carry it too.
- Server relay: the host and the dedicated server must relay every talker's frames to the receivers in range (proximity culling server-side), without decoding; the listen host's own mic enters on the host thread.
- Bandwidth: ~24 kbit/s per talker per receiver at Opus voice quality; 8 talkers near one receiver is ~200 kbit/s down and the server's upstream grows with talkers × receivers, on top of snapshots.
- The playback half is easy after this plan (a streamed voice at the talker's position gets placement and Doppler for free), but that is the smallest part.
- Cheaper alternative the concept row names ("positional audio for coms, e.g. mumble interface"): a Mumble Link writer (shared memory `MumbleLink`, Windows file mapping / POSIX `shm_open`, in `platform/`) publishing the listener pose each frame; Mumble does capture, codec and relay. No Doppler. Recommended as the follow-up backlog item.

### Public API sketch

`audio/sound_types.hpp` (data):

```cpp
/// \brief What a one-shot sound is.
enum class SoundKind : std::uint8_t {
    k_fire, k_explosion, k_melee_swing, k_mine_armed, k_mine_alert,
    k_bounce, k_hit_local, k_hit_confirmed, k_hurt, k_crash,
    k_flag_grab, k_flag_drop, k_flag_capture,
};
enum class SoundOrigin : std::uint8_t { k_local, k_remote };  // unchanged: selects the timbre only
struct SoundVec3 { double x = 0.0; double y = 0.0; double z = 0.0; };
inline constexpr double k_playback_rate_min = 0.25;  // unchanged
inline constexpr double k_playback_rate_max = 4.0;   // unchanged

/// \brief The tape the current sounds play from.
/// \detail `rate` is the signed playback speed (percent / 100); 1.0 in live play; 0.0 while paused.
///   `epoch_ns` is the steady_clock ns at which the current uninterrupted stretch of tape began
///   (session start, a jump, a sign change of the speed, entering spooling, returning live); a
///   producer's epochs never decrease.
struct TapeState {
    double rate = 1.0;
    std::int64_t epoch_ns = 0;
};

/// \brief One one-shot to play.
/// \detail `source_id`: the agent the sound belongs to (shooter for k_fire, swinger for
///   k_melee_swing, round owner for k_explosion and k_bounce); nullopt when none (mine cues,
///   feedback, announcer). `source_velocity` mm/s: the shooter's body velocity for k_fire and
///   k_melee_swing, the post-bounce velocity for k_bounce, zero otherwise. `intensity` [0,1]:
///   severity for k_hurt/k_crash, impact strength for k_bounce, ignored for every other kind.
///   `play_at_ns` steady_clock ns (0 or past = as soon as possible). `tape_epoch_ns` the
///   TapeState::epoch_ns it was produced under.
struct SoundEvent {
    SoundKind kind = SoundKind::k_fire;
    SoundOrigin origin = SoundOrigin::k_local;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    std::optional<std::uint64_t> source_id;
    SoundVec3 source_position;
    SoundVec3 source_velocity;
    double intensity = 1.0;
    std::int64_t play_at_ns = 0;
    std::int64_t tape_epoch_ns = 0;
};

/// \brief Where the sound is heard from: world mm, velocity mm/s, horizontal facing (radians,
///   +x is 0), and the agent being listened through (ego or followed agent; nullopt for a free
///   camera).
struct ListenerPose {
    SoundVec3 position;
    SoundVec3 velocity;
    double facing_yaw = 0.0;
    std::optional<std::uint64_t> agent_id;
};

enum class LoopKind : std::uint8_t { k_jet, k_attach, k_ski, k_overcharge, k_spin, k_flyby };

/// \brief One continuous source that should sound now.
/// \detail `source_id`: the agent id for agent loops, the projectile id for k_flyby. `owner`: the
///   round's owner for k_flyby, equal to `source_id` otherwise. `weapon`: the chaingun for k_spin,
///   the round's weapon for k_flyby, k_none otherwise. `carve_work` [0,1] for k_attach only.
///   `spin_levels` for k_spin only: the sim's spin level per barrel cluster in [0, 1]
///   (chaingunSpinLevels; [1] is meaningful only when spinRotorCount(weapon) == 2).
struct LoopSource {
    std::uint64_t source_id = 0;
    LoopKind kind = LoopKind::k_jet;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    std::uint64_t owner = 0;
    SoundVec3 position;
    SoundVec3 velocity;
    double carve_work = 0.0;
    std::array<double, 2> spin_levels{0.0, 0.0};
};

/// \brief One producer iteration's continuous state: the tape, the steady_clock ns the positions
///   were sampled at, and every loop source.
struct SoundScene {
    TapeState tape;
    std::int64_t stamp_ns = 0;
    std::vector<LoopSource> loops;
};
```

`audio/sound_queue.hpp`:

```cpp
/// \brief Thread-safe producer -> sound-thread FIFO of one-shots (unchanged): every pushed event is
///   returned by exactly one later drain(), in push order.
class SoundQueue { public: void push(SoundEvent event); std::vector<SoundEvent> drain(); };

/// \brief Thread-safe latest-wins SoundScene (replaces LoopQueue).
/// \detail read() returns the last published scene, a default SoundScene before the first publish.
class SoundSceneQueue { public: void publish(SoundScene scene); SoundScene read() const; };
```

`audio/spatial.hpp`:

```cpp
/// \brief Distance gain and stereo pan of `source` heard from `listener` (contract unchanged;
///   reads position and facing_yaw only).
Spatialization spatialize(ListenerPose const& listener, SoundVec3 const& source);
/// \brief Equal-power pan law (contract unchanged).
StereoGain stereoGainFrom(Spatialization placement);

inline constexpr double k_speed_of_sound_mm_s = 343'000.0;
inline constexpr double k_doppler_exaggeration = 1.5;
inline constexpr double k_doppler_min = 0.5;
inline constexpr double k_doppler_max = 2.0;

/// \brief The Doppler pitch factor of a source heard by `listener`.
/// \detail u = unit vector from `source_position` to `listener.position`; s = source_velocity . u,
///   l = -listener.velocity . u, both multiplied by k_doppler_exaggeration; result
///   (c + l) / (c - s) with c = k_speed_of_sound_mm_s, clamped to [k_doppler_min, k_doppler_max];
///   a denominator <= 0 gives k_doppler_max; a source within 1 mm of the listener gives 1.
///   So: both at rest, or motion perpendicular to u, give 1; closing speed (either side) gives
///   > 1 and grows with it until the clamp; opening speed gives < 1. Pure and total.
[[nodiscard]] double dopplerFactor(ListenerPose const& listener, SoundVec3 const& source_position,
                                   SoundVec3 const& source_velocity);

inline constexpr double k_flyby_near_mm = 2'000.0;
inline constexpr double k_flyby_max_mm = 30'000.0;
inline constexpr double k_flyby_taper_mm = 10'000.0;
/// \brief Fly-by gain at closest distance `distance_mm`: 1 up to k_flyby_near_mm,
///   k_flyby_near_mm / d beyond, times a linear taper reaching exactly 0 at k_flyby_max_mm over the
///   last k_flyby_taper_mm; 0 at and beyond k_flyby_max_mm. Non-increasing in d; a negative d
///   counts as 0. Pure.
[[nodiscard]] double flybyGain(double distance_mm);

inline constexpr std::int64_t k_max_extrapolation_ns = 50'000'000;
/// \brief `position + velocity * rate * clamp(elapsed_ns, 0, k_max_extrapolation_ns) / 1e9`
///   (mm, mm/s). Pure.
[[nodiscard]] SoundVec3 extrapolatePosition(SoundVec3 const& position, SoundVec3 const& velocity,
                                            double rate, std::int64_t elapsed_ns);

/// \brief The distance (mm) from `point` to the segment [from, to]; the distance to `from` when
///   from == to. Pure.
[[nodiscard]] double closestApproachMm(SoundVec3 const& point, SoundVec3 const& from,
                                       SoundVec3 const& to);

/// \brief The signed speed a voice reads at under tape `rate`: 0 for rate 0, otherwise
///   sign(rate) * clamp(|rate|, k_playback_rate_min, k_playback_rate_max). Pure.
[[nodiscard]] double tapeSpeed(double rate);

/// \brief How far past its event time (recording ns) a reversed one-shot of `duration_ns` (its
///   length at rate 1) must start so it ends at the event: round(duration_ns * |rate| /
///   |tapeSpeed(rate)|). Equals duration_ns for |rate| within the band, is shorter below it.
/// \pre rate != 0; duration_ns >= 0.
[[nodiscard]] std::int64_t reverseLeadNs(std::int64_t duration_ns, double rate);
```

`audio/synth.hpp`:

```cpp
enum class Waveform : std::uint8_t { k_sine, k_triangle, k_square, k_saw, k_noise };
enum class FilterKind : std::uint8_t { k_none, k_lowpass, k_bandpass, k_highpass };

/// \brief One layer: an oscillator gliding exponentially from start_hz to end_hz over sweep_ms
///   (end_hz after; sweep_ms 0 = end_hz throughout), optionally phase-modulated by a sine at
///   fm_ratio x the oscillator frequency with depth fm_index rad (0 = off), through a
///   state-variable filter at filter_hz / filter_q (for k_noise with a filter, the cutoff follows
///   the start_hz -> end_hz glide and filter_hz is ignored), under an envelope that waits
///   delay_ms, rises linearly over attack_ms, holds hold_ms, decays exponentially to -60 dB over
///   decay_ms and is exactly 0 after; tremolo multiplies by 1 - depth * (0.5 - 0.5 cos(2 pi
///   tremolo_hz t)); times `gain`.
struct SynthLayer {
    Waveform wave = Waveform::k_sine;
    double start_hz = 440.0;
    double end_hz = 440.0;
    double sweep_ms = 0.0;
    double fm_ratio = 0.0;
    double fm_index = 0.0;
    FilterKind filter = FilterKind::k_none;
    double filter_hz = 1000.0;
    double filter_q = 0.707;
    double delay_ms = 0.0;
    double attack_ms = 2.0;
    double hold_ms = 0.0;
    double decay_ms = 100.0;
    double tremolo_hz = 0.0;
    double tremolo_depth = 0.0;
    double gain = 1.0;
    bool operator==(SynthLayer const&) const = default;
};

/// \brief A cue: its layers (at most k_max_synth_layers), an overall gain, and `nominal_hz`, the
///   perceived pitch the cue relations (size, remote, load, duo) are stated over.
inline constexpr std::size_t k_max_synth_layers = 6;
struct SynthRecipe {
    std::vector<SynthLayer> layers;
    double gain = 0.25;
    double nominal_hz = 0.0;
    bool operator==(SynthRecipe const&) const = default;
};

/// \brief The recipe's length: max over layers of delay + attack + hold + decay, in ns; 0 without
///   layers. Pure.
[[nodiscard]] std::int64_t recipeDurationNs(SynthRecipe const& recipe);

/// \brief Mono float PCM of `recipe` at `sample_rate`: ceil(recipeDurationNs * sample_rate / 1e9)
///   samples (empty without layers), the layers summed, times recipe.gain, clamped to [-1, 1].
/// \detail Deterministic: noise is a fixed-seed LCG per layer index, so equal recipes render
///   identical PCM. A layer with attack_ms > 0 starts at 0 (no click). Filter cutoffs are clamped
///   to [20 Hz, 0.45 * sample_rate].
/// \pre sample_rate > 0; recipe.layers.size() <= k_max_synth_layers.
[[nodiscard]] std::vector<float> renderRecipe(SynthRecipe const& recipe, int sample_rate);
```

`audio/voice_budget.hpp`:

```cpp
/// \brief Voice priority classes, ascending.
enum class VoiceClass : std::uint8_t { k_impact, k_fire, k_explosion, k_alert, k_feedback, k_announcer };
inline constexpr std::size_t k_max_one_shot_voices = 32;
inline constexpr std::size_t k_max_voices_per_source = 3;
inline constexpr std::int64_t k_loop_grace_ns = 150'000'000;

struct OneShotCandidate {
    VoiceClass voice_class = VoiceClass::k_impact;
    double audible_gain = 0.0;
    std::optional<std::uint64_t> source_id;
    SoundKind kind = SoundKind::k_fire;
    std::int64_t started_ns = 0;
};
enum class AdmissionKind : std::uint8_t { k_admit, k_steal, k_drop };
struct Admission { AdmissionKind kind = AdmissionKind::k_admit; std::size_t victim = 0; };

/// \brief Whether `incoming` gets a voice next to `active` (the playing one-shots).
/// \detail In order: audible_gain <= 0 -> k_drop. If incoming.kind is k_hit_local or
///   k_hit_confirmed and `active` holds a voice of that kind -> k_steal it (the lowest index; the
///   two feedback cues are monophonic, so every detection and every confirmation is heard as a new
///   onset and none is dropped). If source_id is set and `active` holds
///   >= k_max_voices_per_source voices with the same source_id and kind -> k_steal the oldest of
///   them (smallest started_ns, then lowest index). Else if active.size() <
///   k_max_one_shot_voices -> k_admit. Else the candidate victim is the active voice lowest by
///   (voice_class, audible_gain, started_ns, index); k_steal it when its (voice_class,
///   audible_gain) is lexicographically below incoming's, otherwise k_drop. `victim` is an index
///   into `active`, meaningful for k_steal only. Pure.
[[nodiscard]] Admission admitOneShot(std::span<OneShotCandidate const> active,
                                     OneShotCandidate const& incoming);

/// \brief The most simultaneous voices of `kind`: jet 6, attach 4, ski 6, overcharge 4, spin 6,
///   fly-by 8.
[[nodiscard]] std::size_t loopCap(LoopKind kind);

struct LoopCandidate { LoopKind kind = LoopKind::k_jet; std::uint64_t source_id = 0; double audible_gain = 0.0; };
/// \brief Indices (ascending) of the candidates to voice: per kind, among those with
///   audible_gain > 0, the loopCap(kind) highest by gain (ties: lower source_id, then lower
///   index). Pure.
[[nodiscard]] std::vector<std::size_t> selectLoops(std::span<LoopCandidate const> candidates);
```

`audio/sound_cues.hpp`:

```cpp
inline constexpr std::int64_t k_max_cue_duration_ns = 2'000'000'000;

/// \brief The recipe of `event`.
/// \detail By kind:
///   - k_fire: by weapon family. Families: pistol; shotgun; thumper; ball launcher; chaingun
///     (s, m, l); disc launcher (s, m, l); shuriken launcher (s, m, l); impaler (s, m, l); impaler ex
///     (s, m, l); grenade launcher (s, m, l); mortar; railgun; grapple; marker; protector; arm
///     throw (every k_grenade_*, k_mine_*, k_ground_mine_*, k_flag_throw); other (k_none, k_melee,
///     k_shock_lance). Recipes of two families differ; within a sized family nominal_hz strictly
///     falls s > m > l. A chaingun's recipeDurationNs <= 0.6 x weapon::describe(w).cooldown.
///   - k_explosion: by weapon::payload(weapon): explosive, impulse, shock (others as explosive);
///     the three differ. Within one payload a larger
///     yieldPropertiesForWeapon(w).explosion_peak_damage gives nominal_hz not higher, duration not
///     shorter and gain not lower.
///   - k_melee_swing, k_mine_armed, k_mine_alert: fixed; alert nominal_hz = 1.5 x armed.
///   - k_bounce: by weapon::projectile(weapon): grenade, mine, ball, flag, other (all differ);
///     gain non-decreasing in intensity.
///   - k_hit_local, k_hit_confirmed: differ; confirmed nominal_hz = 32 x local nominal_hz (five
///     octaves, consonant when superimposed at zero offset); every k_hit_local layer's start_hz and
///     end_hz <= 8 x its nominal_hz, every k_hit_confirmed layer's >= its nominal_hz.
///   - k_hurt, k_crash: differ at every intensity; gain and recipeDurationNs non-decreasing in
///     intensity.
///   - k_flag_grab, k_flag_drop, k_flag_capture: drop equals grab with every layer's start_hz and
///     end_hz swapped.
///   origin k_remote on k_fire, k_explosion, k_melee_swing, k_bounce: nominal_hz and gain strictly
///   below the k_local recipe's; origin ignored for every other kind. intensity is clamped to
///   [0, 1] (so -1 equals 0, 2 equals 1) and ignored where it has no meaning; weapon is ignored
///   for kinds that do not name one. Every result has 1..k_max_synth_layers layers and
///   0 < recipeDurationNs <= k_max_cue_duration_ns. Pure.
[[nodiscard]] SynthRecipe cueRecipe(SoundEvent const& event);

/// \brief recipeDurationNs(cueRecipe(event)). Pure.
[[nodiscard]] std::int64_t cueDurationNs(SoundEvent const& event);

/// \brief Whether `event` is placed in the world.
/// \detail false for k_hit_local, k_hit_confirmed, k_hurt, k_crash, k_flag_grab, k_flag_drop,
///   k_flag_capture; false for k_fire and k_melee_swing whose source_id is set and equals
///   `listener_agent`; true otherwise (origin plays no part). Pure.
[[nodiscard]] bool isPositional(SoundEvent const& event, std::optional<std::uint64_t> listener_agent);

/// \brief k_bounce, k_melee_swing -> k_impact; k_fire -> k_fire; k_explosion -> k_explosion;
///   mine cues -> k_alert; hit duo, k_hurt, k_crash -> k_feedback; flag cues -> k_announcer.
[[nodiscard]] VoiceClass voiceClass(SoundKind kind);

/// \brief Whether rounds of `weapon` have a fly-by loop: true when weapon::projectile(weapon) is
///   k_bullet_light, k_disc, k_bolt, k_grenade, k_mortar_shell or k_ball; false otherwise.
[[nodiscard]] bool hasFlyby(weapon::WeaponType weapon);
/// \brief Spin rotors: 1 for k_chaingun_s and k_chaingun_m, 2 for k_chaingun_l, 0 otherwise.
[[nodiscard]] int spinRotorCount(weapon::WeaponType weapon);
```

`audio/voice.hpp`:

```cpp
/// \brief A playing one-shot: reads its mono PCM at a fractional position, forward or (when
///   `reversed`) from its last sample backward, into interleaved stereo.
/// \detail Per output sample the read position advances by |tape_speed| x pitch (linear
///   interpolation between samples); placement and pitch move toward their targets with a 10 ms
///   one-pole, starting at the first target set (no fade-in of transients). |tape_speed| 0 holds
///   the position and ramps the output to silence over 5 ms, resuming from the held position when
///   the speed returns. finished() once the position leaves the PCM or a stop() fade has ended.
/// \pre pcm is non-null; sample_rate > 0.
class OneShotVoice {
   public:
    OneShotVoice(std::shared_ptr<std::vector<float> const> pcm, int sample_rate, bool reversed);
    void setPlacement(StereoGain gain);
    void setPitch(double factor);
    /// \brief Fades out over `fade_ms` (>= 0), then finished(). Idempotent.
    void stop(double fade_ms);
    /// \pre out->size() >= 2 * samples.
    void render(std::vector<float>* out, int samples, double tape_speed);
    [[nodiscard]] bool finished() const;
};

/// \brief A continuous voice (contract of today's LoopVoice kept for k_jet and k_attach).
/// \detail New: setPitchFactor replaces setRate (tape speed magnitude x Doppler; values <= 0 count
///   as k_playback_rate_min). k_spin: setSpinLevels sets the target level of rotor 0 and rotor 1
///   (each clamped to [0, 1]); spinLevel(i) follows its target with the 10 ms one-pole and has no
///   ramp of its own (the sim's state is the ramp); rotor i's pitch and gain follow spinLevel(i);
///   only spinRotorCount(weapon) rotors sound (rotor 1 is ignored for s and m); finished() for
///   k_spin needs releasing() and every sounding rotor's level at 0. spinLevel(i) is 0 for every
///   other kind and for i >= spinRotorCount(weapon). `weapon` names the chaingun (k_spin) or the round (k_flyby) and is ignored
///   otherwise.
class LoopVoice {
   public:
    LoopVoice(LoopKind kind, int sample_rate, weapon::WeaponType weapon = weapon::WeaponType::k_none);
    void setPlacement(StereoGain gain);
    void setCarveWork(double carve_work);
    void setPitchFactor(double factor);
    void setSpinLevels(std::array<double, 2> levels);
    void attack();
    void release();
    [[nodiscard]] bool releasing() const;
    [[nodiscard]] bool finished() const;
    /// \pre rotor < 2.
    [[nodiscard]] double spinLevel(std::size_t rotor) const;
    void render(std::vector<float>* out, int samples);
};
/// \brief Unchanged contract (moved from sound.hpp).
double loopPitchScale(double carve_work);
```

`audio/sound_mixer.hpp`:

```cpp
struct OneShotVoiceInfo { SoundKind kind; std::optional<std::uint64_t> source_id; double audible_gain; };
struct LoopVoiceInfo { std::uint64_t source_id; LoopKind kind; bool releasing; std::array<double, 2> spin_levels; };

/// \brief The sound thread's whole state: one-shot and loop voices, the tape, the listener.
///   Pure (no SDL, no clock of its own; the caller passes now_ns); not thread-safe.
class SoundMixer {
   public:
    /// \pre sample_rate > 0.
    explicit SoundMixer(int sample_rate);
    void setListener(ListenerPose const& listener);
    /// \brief Adopts `scene`.
    /// \detail Epoch: if scene.tape.epoch_ns > epochNs() it becomes the epoch and every playing
    ///   one-shot stops with a 10 ms fade and every loop releases. Loops: candidates are the
    ///   scene's sources minus k_flyby sources whose owner equals the listener's agent_id or whose
    ///   weapon has no fly-by (hasFlyby), and minus k_spin sources whose spin levels are all 0 and that have no voice;
    ///   audible gain = spatialize gain (flybyGain of the closest approach over the next chunk for
    ///   k_flyby); selectLoops picks; picked sources get or keep a voice (attack); a voice whose
    ///   source is absent or not picked keeps sustaining for k_loop_grace_ns of continuous absence
    ///   and then releases (immediately while scene.tape.rate == 0); one that returns within the
    ///   grace keeps its voice (no restart). A voice is keyed by (source_id, kind, weapon).
    void setScene(SoundScene scene);
    /// \brief Offers one one-shot.
    /// \detail Dropped when event.tape_epoch_ns < epochNs(); a newer epoch is adopted first (as in
    ///   setScene). Placement: isPositional(event, listener.agent_id) ? stereoGainFrom(
    ///   spatialize(listener, event.source_position)) : StereoGain{1, 1}; audible gain = the
    ///   spatialize gain (1 when not positional). admitOneShot with voiceClass(event.kind) decides;
    ///   an admitted voice plays renderRecipe(cueRecipe(event)) from play_at_ns, reversed when the
    ///   current tape rate is negative.
    void push(SoundEvent const& event);
    /// \brief The next `samples` frames, interleaved L/R (2 x samples floats), clipped to [-1, 1].
    /// \detail Cursor rules as today (initialised from now_ns, resynced forward after an underrun,
    ///   a play_at behind the cursor starts at the cursor from its first sample). Per chunk:
    ///   positional voices are re-placed against the listener (loops at extrapolatePosition of
    ///   their source to the chunk time with the tape rate), pitched by dopplerFactor (1 when not
    ///   positional) and read at tapeSpeed(rate).
    /// \pre samples >= 0.
    [[nodiscard]] std::vector<float> renderChunk(std::int64_t now_ns, int samples);
    [[nodiscard]] std::int64_t cursorNs() const;
    [[nodiscard]] std::int64_t epochNs() const;
    /// \brief Admitted one-shots not yet finished (also those still waiting for play_at).
    [[nodiscard]] std::vector<OneShotVoiceInfo> oneShotVoices() const;
    /// \brief Every loop voice not yet finished.
    [[nodiscard]] std::vector<LoopVoiceInfo> loopVoices() const;
};
```

`audio/sound_player.hpp`:

```cpp
/// \brief The sound thread (contract as today, LoopQueue replaced): each poll it calls, in order,
///   setListener(listener->read()), setScene(scenes->read()), push() for every drained event, then
///   renders 10 ms chunks until ~20 ms are queued, times master volume, clipped.
/// \pre every pointer is non-null and outlives the call.
void runSoundThread(std::stop_token stop_token, SoundQueue* queue,
                    SnapshotBuffer<ListenerPose>* listener, SoundSceneQueue* scenes,
                    SnapshotBuffer<float>* master_volume);
```

`physics/events.hpp`, `physics/projectile.hpp`:

```cpp
/// \brief A free round reflected off a surface this tick hard enough to be heard: `velocity` is
///   its velocity after the reflection, `position` where the tick left it. One per round per tick
///   at most; never for a round that despawns, sticks or lands at that contact.
struct BounceEvent {
    TickPoint tick = tickFromNanos(0);
    std::uint64_t owner = 0;
    std::uint64_t projectile_id = 0;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    Vec3Point<ExactLength> position;
    Vec3<ExactSpeed> velocity;
};
// WorldStepEvents gains: std::vector<BounceEvent> bounces;  filled by stepWorld's main projectile
// pass (never by the late-round catch-up), in projectile order.

/// \brief The smallest into-face speed (mm/s) of a reflection that counts as a bounce event.
inline constexpr std::int64_t k_bounce_event_min_speed_mm_s = 2'000;
// ProjectileState gains:
/// Transient, never serialized: true iff the stepProjectile call that produced this state
/// reflected a surface contact (terrain, ceiling, map-edge wall, structure or deployable face)
/// whose velocity component into the face was at least k_bounce_event_min_speed_mm_s; false after
/// every other call and by default.
bool bounced_this_tick = false;
```

`net/game_events.hpp`, `net/messages.hpp`:

```cpp
// NetEventKind gains k_bounce = 4: RECORD-ONLY, written into replay files, never sent to a
// joiner. NetGameEvent doc: for k_bounce, position/velocity are the BounceEvent's (velocity =
// post-bounce), attach fields zero. toNetEvents is unchanged (no bounces).
/// \brief One k_bounce NetGameEvent per element of `bounces`, in order (tick, owner,
///   projectile_id, weapon, position, velocity copied; attach fields zero). For recordings only.
[[nodiscard]] std::vector<NetGameEvent> bounceNetEvents(std::vector<BounceEvent> const& bounces);
// decodeGameEvents: rejects a kind byte past k_bounce (was k_attach), so replay readers decode it.

/// \brief What one tick's damage did to one agent, for its hurt sound.
struct DamageTakenData {
    std::int32_t amount = 0;
    std::int32_t pool_after = 0;
    DamageSource source = DamageSource::k_projectile;
};
/// \brief k_damage_taken (= 41, server -> the damaged joiner, reliable): type byte, i32 amount,
///   i32 pool_after, u8 source; little-endian.
std::vector<std::byte> encodeDamageTaken(DamageTakenData const& data);
/// \brief Inverse of encodeDamageTaken. Throws std::runtime_error on a wrong type tag, truncation,
///   or a source byte past DamageSource::k_collision.
DamageTakenData decodeDamageTaken(std::vector<std::byte> const& datagram);

/// \brief The damage `agent_id` took in `events`: nullopt when no DamageEvent with that
///   target_agent has amount > 0; otherwise amount = the sum of those amounts, source = the source
///   of the largest of them (the first on ties), pool_after = max(0, pool_after). Pure.
[[nodiscard]] std::optional<DamageTakenData> damageTakenBy(WorldStepEvents const& events,
                                                           std::uint64_t agent_id,
                                                           std::int32_t pool_after);
```

`client/game_client.hpp`:

```cpp
// PredictedTick gains:
/// True iff this predicted step produced a DamageEvent with source_owner == the local agent,
/// target_agent != the local agent and amount > 0. Reconciliation replays never set it.
bool local_hit = false;
/// The BounceEvents of this predicted step whose owner is the local agent, in event order.
/// Reconciliation replays never report.
std::vector<BounceEvent> bounces;
```

`client/remote_projectile_reconstructor.hpp`:

```cpp
/// \brief The bounces of the last step() call: one BounceEvent (tick = the stepped tick, the
///   round's owner, id, weapon, position and velocity after that stepProjectile call) per
///   stepProjectile call in that step() whose result had bounced_this_tick, catch-up ticks
///   included, in tracked order then tick order. Empty before the first step(), after reset(), and
///   after a step() without bounces. ingest() does not change it.
[[nodiscard]] std::vector<BounceEvent> const& bounces() const;
// ingest(): a k_bounce event is ignored (never received from a well-formed peer).
```

`app/sound_feed.hpp` (namespace `unbound`):

```cpp
/// \brief Moved unchanged from session_feed.hpp.
[[nodiscard]] double carveWork(Vec3d const& prev_vel, Vec3d const& curr_vel);

/// \brief This iteration's scene of `world`.
/// \detail tape and stamp_ns as given. Per agent, in world order, in this order: k_jet when
///   body.jetting; k_attach when ui::isFaceGripLoaded (carve_work = carveWork against the agent's
///   entry in `prev_velocity`, 0 when absent); k_ski when body.skiing; k_overcharge when
///   vitals.overcharge_remaining_ns > 0; k_spin when spinRotorCount(weapon in slots.current) > 0,
///   spin_levels = chaingunSpinLevels(agent, current slot), weapon = that chaingun. All with
///   source_id = owner = agent_id, position = body.position (mm), velocity = body.velocity (mm/s).
///   Then per projectile, in world order, with motion k_free and hasFlyby(weapon): k_flyby with
///   source_id = id, owner, weapon, position, velocity. `prev_velocity` is replaced by this
///   world's agent velocities.
/// \pre prev_velocity is non-null.
[[nodiscard]] SoundScene collectSoundScene(WorldState const& world, TapeState tape,
                                           std::int64_t stamp_ns,
                                           std::map<std::uint64_t, Vec3d>* prev_velocity);

/// \brief The sim's spin level of the chaingun in `slot`, per barrel cluster, in [0, 1]: 0 still,
///   1 fully spun up (the CSV spin-up of continuous fire reached), as the sim's spin-up state
///   (the developer's commit, see "Prerequisite") says, normalised by the sim's own spin-up
///   constant. With one sim value for both clusters of the large chaingun, both entries carry it;
///   entry [1] is 0 for s and m. {0, 0} when the weapon in `slot` is not a chaingun. The only code
///   that reads the sim's spin field. Pure.
/// \pre slot < k_inventory_slot_count.
[[nodiscard]] std::array<double, 2> chaingunSpinLevels(PlayerState const& state, InventorySlot slot);

/// \brief The body velocity (mm/s) of agent `owner` in `agents`; zero when absent.
[[nodiscard]] SoundVec3 ownerVelocity(std::vector<PlayerState> const& agents, std::uint64_t owner);

/// \brief clamp(|velocity| / weapon::describe(weapon).launch_speed, 0, 1); 1 when that launch
///   speed is <= 0. Pure.
[[nodiscard]] double bounceIntensity(weapon::WeaponType weapon, SoundVec3 const& velocity);

/// \brief The authoritative paths' one-shots of one tick, all origin k_local, play_at now_ns,
///   epoch `epoch_ns`.
/// \detail One k_fire per FireEvent (source_id owner, position muzzle, velocity
///   ownerVelocity(agents, owner)); one k_melee_swing per MeleeSwingEvent (weapon k_none, same
///   source rules); one k_explosion per ExplosionEvent whose projectile_id is not in
///   `scheduled_explosions` (an id found there is erased and yields nothing: the look-ahead
///   already queued it); one k_bounce per BounceEvent (velocity the event's, intensity
///   bounceIntensity). Order: fires, swings, explosions, bounces.
/// \pre scheduled_explosions is non-null.
[[nodiscard]] std::vector<SoundEvent> authoritativeEventSounds(
    WorldStepEvents const& events, std::vector<PlayerState> const& agents, std::int64_t now_ns,
    std::int64_t epoch_ns, std::unordered_set<std::uint64_t>* scheduled_explosions);

inline constexpr std::int64_t k_max_remote_spread_ns = 100'000'000;
/// \brief A joined client's one-shots of one delivered k_game_events batch, origin k_remote.
/// \detail k_fire and k_explosion whose owner != local_agent; every other kind (k_attach,
///   k_despawn, a k_bounce from a malformed peer) yields nothing. play_at = now_ns + min((tick - the earliest tick in `events`), 
///   k_max_remote_spread_ns). Source rules as authoritativeEventSounds. Empty in, empty out.
[[nodiscard]] std::vector<SoundEvent> liveNetEventSounds(std::vector<NetGameEvent> const& events,
                                                         std::uint64_t local_agent,
                                                         std::vector<PlayerState> const& agents,
                                                         std::int64_t now_ns, std::int64_t epoch_ns);

/// \brief One k_bounce per element of `bounces` (a joined client's PredictedTick::bounces with
///   origin k_local, its RemoteProjectileReconstructor::bounces() with k_remote): source_id
///   owner, position and velocity the event's, intensity bounceIntensity, play_at now_ns, epoch
///   `epoch_ns`. Empty in, empty out. Pure.
[[nodiscard]] std::vector<SoundEvent> bounceSoundEvents(std::vector<BounceEvent> const& bounces,
                                                        SoundOrigin origin, std::int64_t now_ns,
                                                        std::int64_t epoch_ns);

/// \brief k_flag_taken -> k_flag_grab, k_flag_dropped -> k_flag_drop (dropped or thrown),
///   k_flag_captured -> k_flag_capture, every other kind -> nullopt. Pure.
[[nodiscard]] std::optional<SoundKind> flagCueFor(MatchEventData const& event);

/// \brief The playback one-shots due while the tape moved from `from` to `to` (recording ns).
/// \detail Empty when tape.rate == 0 or from == to. Sources: each k_game_events datagram's
///   k_fire, k_explosion, k_bounce (source rules as authoritativeEventSounds, origin k_local when
///   the event's owner == viewer, else k_remote) and each k_match_event datagram with a
///   flagCueFor cue (origin k_local); undecodable datagrams and other types are skipped. Each
///   event at recording time t: forward (from < to) it is due when from < t <= to, play_at =
///   now_ns + (t - from) / |tape.rate|; reverse (to < from) it is due when
///   to <= t + lead < from with lead = reverseLeadNs(cueDurationNs(event), tape.rate), play_at =
///   now_ns + (from - (t + lead)) / |tape.rate|. tape_epoch_ns = tape.epoch_ns. Order: messages
///   order, then events order.
[[nodiscard]] std::vector<SoundEvent> playbackSoundEvents(
    std::vector<replay::TimedMessage> const& messages, NanosecondI64 from, NanosecondI64 to,
    std::optional<std::uint64_t> viewer, std::vector<PlayerState> const& agents, TapeState tape,
    std::int64_t now_ns);

/// \brief How critical a hit was, in [0, 1] (D4): amount <= 0 -> 0; else pool_after <= 0 -> 1;
///   otherwise amount / (amount + pool_after), the share of the remaining shield + armor the hit
///   took. The single home of the severity rule: hurtSoundEvent is its only caller, so a
///   different rule replaces this body and its test only. Pure.
[[nodiscard]] double hurtSeverity(std::int32_t amount, std::int32_t pool_after);
/// \brief k_crash for source k_environment or k_collision, k_hurt otherwise; origin k_local,
///   intensity hurtSeverity(amount, pool_after), no source_id, the given play_at and epoch.
[[nodiscard]] SoundEvent hurtSoundEvent(DamageTakenData const& taken, std::int64_t play_at_ns,
                                        std::int64_t epoch_ns);

/// \brief A feedback one-shot of `kind` at play_at_ns: origin k_local, no source_id, zero
///   velocity, the given epoch. A joined client calls it with k_hit_local when
///   PredictedTick::local_hit and with k_hit_confirmed on each k_hit_confirm. Pure.
/// \pre kind is k_hit_local or k_hit_confirmed.
[[nodiscard]] SoundEvent hitSoundEvent(SoundKind kind, std::int64_t play_at_ns, std::int64_t epoch_ns);
/// \brief The authoritative duo (D5: local detection and confirmation are the same fact here):
///   when `events` holds a DamageEvent with source_owner == local_agent, target_agent !=
///   local_agent and amount > 0: {hitSoundEvent(k_hit_local, now_ns), hitSoundEvent(
///   k_hit_confirmed, now_ns)}, both at now_ns, once per call however many hits; empty otherwise.
///   Pure.
[[nodiscard]] std::vector<SoundEvent> authoritativeHitSounds(WorldStepEvents const& events,
                                                             std::uint64_t local_agent,
                                                             std::int64_t now_ns,
                                                             std::int64_t epoch_ns);
```

Changed elsewhere (Doxygen updated in place, no new functions): `SpoolPublisher::publish` takes `SoundSceneQueue*`; its step 3 becomes "tape = {paused ? 0 : percent / 100, epoch}, epoch = now_ns on the first publish since construction or reset, on `jumped`, and when the speed's sign differs from the last publish's; sounds: unless jumped and when p differs from the previous position, `playbackSoundEvents(reader.oneShotsBetween(prev, p'), prev, p, viewerAt(p), world.agents, tape, now_ns)` with p' = p forward and p − k_max_cue_duration_ns in reverse; scene: `collectSoundScene(world, tape, now_ns, ...)` with its loops emptied while paused". `runReplayThread`, `runPhysicsThread`, `runHostThread`, `runClientThread` take `SoundSceneQueue*`. `ui::listenerPose`: the followed branch also sets `velocity` = followed `body.velocity` and `agent_id` = followed id; `main.cpp`'s ego pose sets `velocity` = the published ego `body.velocity` and `agent_id` = `local.state.agent_id` while `local.has_body` (nullopt otherwise); the fly pose keeps zero velocity and no agent. `LiveSpool` keeps `live_epoch_ns` (thread start, then now on every return to live), live events and the live scene carry it.

## Acceptance criteria

1. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass; `audio` has no dependency on `physics` and `scripts/dependency_rules.txt` no longer lists `audio -> physics`; no new package edge; no new third-party dependency.
2. `k_kernel_identity_hash` is unchanged; `stepWorld` reads no clock and no RNG; `bounced_this_tick` is not serialized.
3. `src/unbound/audio/sound.hpp` and `sound.cpp` no longer exist; `ToneSpec`, `synthesize`, `renderTone`, `retimeTone`, `LoopQueue`, `SoundEvent::playback_rate`, `LoopSource::rate` and `collectLoops` are gone; `ui:spectate` depends on `audio:sound_types` only.
4. On the host and in local play, a bot's shot and every explosion are placed (attenuated by distance, panned); the ego's own shots and swings are centred; on every path feedback and announcer cues are centred.
5. Every positional voice is pitched by `dopplerFactor` against the listener's velocity and its source's velocity; a fly camera has zero velocity.
6. In replay and spooling, playing voices follow the speed within one chunk; at every negative speed one-shots play reversed and end at their event time (within one 10 ms iteration); pause holds one-shots silent and resumes them; a jump, a speed sign change, entering spooling and returning live fade every playing voice within 10 ms.
7. For each chaingun size (s, m, l): the fire cue is at most 0.6 × that weapon's cooldown; the spin loop's level equals the sim's spin level (`chaingunSpinLevels`) within the 10 ms smoothing, so it is full exactly when the sim reports the spin-up complete and silent when the sim reports still; the large chaingun sounds two rotors, one per barrel cluster. `chaingunSpinLevels` is the only code reading the sim's spin field.
8. With one source pushing fire events without pause, that source never holds more than `k_max_voices_per_source` voices; with the pool full of fire voices, every explosion, mine, feedback and announcer cue that is audible is admitted; `k_hit_local` and `k_hit_confirmed` each never hold more than one voice and are never dropped for being too frequent.
9. At most `loopCap(kind)` loop voices of each kind sound; the listener's own rounds never get a fly-by voice; rail slugs, grapple hooks, flags and mines never get one.
10. A loop absent from the scene for less than 150 ms is not released or restarted (live play).
11. Every bouncing kind (`k_bouncy`, `k_hover`, `k_landing` rounds) emits `BounceEvent`s on surface reflections at or above 2 m/s into the face and none while resting or rolling; local play and host sound them from `stepWorld`'s events; a joined client sounds its own rounds' from `PredictedTick::bounces` and remote rounds' from `RemoteProjectileReconstructor::bounces()` with no bounce on the network (`toNetEvents` unchanged, nothing new in `joiner.pending_events`); server-role and client-role replay files carry them as `k_bounce` and playback sounds them forward and reversed; each body (grenade, mine, ball, flag, other) has its own bounce cue.
12. The thump plays on every local hit detection (prediction on a joined client, the authoritative sim on host and local) and the pling on every confirmation (`k_hit_confirm` on a joined client, the same tick on host and local), with no added offset and no rate limit; on host and local both start together; a pling without a thump still plays; the pling's fundamental is 32 × the thump's settled fundamental.
13. For each suit, taking damage plays the hurt cue (crash cue for environment or collision damage) on every live path, joined client via `k_damage_taken`; a larger severity is never quieter or shorter; the severity rule exists only in `hurtSeverity`.
14. Flag taken, dropped (dropped or thrown) and captured play their announcer cue on every path including replay.
15. Ski hum while `body.skiing`, overcharge buzz while overcharged, jet and attach unchanged in timbre, for every agent in range on every path.
16. The game stays playable and silent without an audio device (unchanged).

## Test contract

Tests are written against the headers above; tuning values (frequencies, gains, durations in the cue table, caps beyond what the Doxygen states) must not be asserted as literals. Relations and documented constants (`k_max_*`, `k_loop_grace_ns`, clamp bounds, `k_bounce_event_min_speed_mm_s`, the 32 × duo relation) may be. The sim's spin-up numbers are not this plan's and must not be asserted here.

- `spatialize`, `stereoGainFrom`: existing tests kept (moved).
- `dopplerFactor`: both at rest → 1; perpendicular motion → 1; source approaching / listener approaching → > 1, receding → < 1; increasing closing speed is non-decreasing; supersonic approach → `k_doppler_max`; very fast opening → `k_doppler_min`; coincident positions → 1; result always within [min, max].
- `flybyGain`: 1 at 0 and at `k_flyby_near_mm`; non-increasing over a sweep; > 0 just below `k_flyby_max_mm`; 0 at and beyond it; negative → 1.
- `extrapolatePosition`: elapsed 0 → position; negative elapsed → position; elapsed beyond the cap equals the cap; rate −1 moves backwards; rate 0 → position.
- `closestApproachMm`: point at an end, beyond an end (distance to that end), off the middle (perpendicular distance), degenerate segment.
- `tapeSpeed`: 0 → 0; 1 → 1; 0.05 → 0.25; −0.05 → −0.25; 8 → 4; −1 → −1. `reverseLeadNs`: in-band rate → duration; rate 0.05 → 0.2 × duration; duration 0 → 0. Precondition violations (rate 0, negative duration): undefined, not tested.
- `renderRecipe`: deterministic (two renders equal); length matches `recipeDurationNs`; no layers → empty; recipe gain 0 → all zeros; every sample within [−1, 1]; first sample 0 with attack > 0; a single layer is 0 after its end. `recipeDurationNs`: max over layers.
- `cueRecipe`/`cueDurationNs`: every `SoundKind` × every `WeaponType` × both origins × intensities {−1, 0, 0.5, 1, 2} yields 1..6 layers and 0 < duration ≤ `k_max_cue_duration_ns`; the family partition yields pairwise different fire recipes across families; s > m > l nominal pitch within each sized family; each chaingun's duration ≤ 0.6 × its cooldown; explosion payloads pairwise different; load monotonicity over two weapons of one payload with different peak damage; mine alert = 1.5 × armed; bounce bodies pairwise different and gain monotone in intensity; confirm nominal = 32 × local; every k_hit_local layer frequency ≤ 8 × its nominal and every k_hit_confirmed layer frequency ≥ its nominal; hurt ≠ crash at each tested intensity; hurt/crash gain and duration non-decreasing in intensity; intensity −1 equals 0 and 2 equals 1; drop = grab with start/end swapped; remote below local for the four kinds, origin ignored for the others.
- `isPositional`: each feedback/announcer kind false; own fire/swing false; another agent's fire true; own explosion and own bounce true; no listener agent → fire true; event without source_id → by kind.
- `voiceClass`: one assertion per kind. `hasFlyby`, `spinRotorCount` per weapon.
- `admitOneShot`: zero gain → drop; empty pool → admit; a k_hit_local (and separately a k_hit_confirmed) arriving while one of its kind plays → steal that one, in an otherwise empty and in a full pool; a k_hit_local does not steal a k_hit_confirmed; per-source cap → steal the oldest of that source and kind (and a different kind of the same source is not counted); full pool with a lower class → steal the lowest; full pool of equal class and higher gain → drop; full pool, equal class, lower gain → steal; ties by started_ns then index. `selectLoops`: per-kind cap respected for every kind; zero gain never picked; highest gains picked; tie-break by source_id; indices ascending.
- `OneShotVoice`: at tape speed 1 and placement {1,1} the output equals the PCM; reversed at speed 1 it equals the reversed PCM; speed 2 finishes in about half the samples; speed 0 holds (not finished, output silent after the ramp) and resumes; stop(0) finishes at once, stop(10) within 10 ms of samples. `LoopVoice`: existing envelope/pan/revive tests kept; k_spin: after setSpinLevels({a, b}) and 50 ms of rendering, spinLevel(0) ≈ a and (large chaingun) spinLevel(1) ≈ b; out-of-range levels clamp; spinLevel(1) is 0 for s and m; a released voice with both targets 0 finishes, one with a target above 0 does not; non-spin kinds report 0.
- `SoundMixer`: one unplaced cue at rate 1 renders exactly `renderRecipe(cueRecipe(e))` on both channels and its voice disappears after; an event with an older epoch is not admitted; a scene with a newer epoch removes playing one-shots within 10 ms of samples; rate −1 plays the reversed PCM; rate 0 keeps the voice and is silent; 100 fire events of one source leave ≤ 3 voices; a full pool admits an explosion; loops: a jet source yields one voice, absent for < grace stays non-releasing, absent for > grace releases; rate 0 releases at once; own-owner fly-by never appears in `loopVoices()`; a k_spin source with levels {0, 0} and no voice gets none; two k_hit_local pushes leave one voice; at most `loopCap` per kind with 20 sources.
- `SoundSceneQueue`: default before publish; latest wins.
- Physics: a `k_bouncy` grenade dropped onto flat ground emits a `BounceEvent` on its first impact, none once it rests; a `k_impact` round emits none; the event's velocity has a positive into-face (up) component; `stepWorld` with null events behaves identically (state equality); kernel identity hash test unchanged.
- Net: `toNetEvents` unchanged (a tick with bounces yields no k_bounce); `bounceNetEvents` copies every field in order; a `k_bounce` datagram round-trips through encode/decode; decoder rejects kind 5; `encodeDamageTaken`/`decodeDamageTaken` round-trip every source, reject wrong tag, truncation, source byte 5; `damageTakenBy`: none → nullopt, zero-amount ignored, sum and largest-source with ties, other targets ignored, negative pool → 0.
- `GameClient::predict`: a scenario where the local agent's round hits a remote agent sets `local_hit` on exactly the predicting step; a reconcile that replays that tick does not report it again; a remote's hit on the local agent does not set it. An own bouncy grenade onto flat ground reports its bounce in `bounces` on exactly the predicting step, not again after a reconcile over that tick; a remote round in the client world never appears there.
- `RemoteProjectileReconstructor::bounces()`: empty before any step; a remote bouncy grenade ingested late enough that its first ground bounce falls inside one catch-up `step()` reports that bounce from that call; the next step without a bounce reports none; `reset()` clears; a k_bounce in `ingest` changes nothing; the same round stepped by `stepWorld` on the server produces a `BounceEvent` at the same tick and position (flat map, no agents).
- `chaingunSpinLevels`: non-chaingun slot → {0, 0}; a freshly spawned chaingun agent → {0, 0}; after firing continuously for the sim's full spin-up (driven through `stepWorld`) → 1 on every cluster the size has, [1] = 0 for s and m; values always in [0, 1]. (The tester reads the sim's spin-up time from the sim's own constant, never from the CSV.)
- `app/sound_feed`: `collectSoundScene` per loop kind and the fly-by filter (k_free only, `hasFlyby` only), order, velocities and `prev_velocity` replacement; `ownerVelocity` absent → zero; `bounceIntensity` clamp and zero launch speed; `authoritativeEventSounds` per event kind, look-ahead dedup erases the id; `liveNetEventSounds` skips own fire/explosion, ignores k_bounce/k_attach/k_despawn, spreads by tick and caps the spread; `bounceSoundEvents` origin, fields, empty; `flagCueFor` per kind; `playbackSoundEvents` forward due-window and play_at spread, reverse due-window with lead, rate 0 empty, viewer origin, undecodable skipped; `hurtSeverity` classes (zero/negative amount, zero/negative pool, normal fraction, monotone in amount for a fixed pool); `hurtSoundEvent` kind by source and intensity = `hurtSeverity`; `hitSoundEvent` fields; `authoritativeHitSounds` self-hit and zero-amount ignored, two hits in one tick give one duo, both events at now.
- Smoke (`replay_thread_smoke_test` / `live_spooling_smoke_test`, extended): a recorded host file (server role) and a recorded client file (client role) with fires, a bouncing grenade and a flag capture, each played at 100 %, pushes their k_fire, k_bounce and k_flag_capture events and publishes scenes with tape rate 1; at −100 % every pushed one-shot of a crossed explosion arrives only after the position passed below its time plus its cue duration, and the scene's tape rate is −1 with a new epoch; paused publishes rate 0 and no loops. Plus a pure smoke in `sound_mixer_test`: `collectSoundScene` over a world with a firing large chaingun, ten rounds aloft and a bouncing grenade, `authoritativeEventSounds` of a real `stepWorld` tick, one second of `renderChunk`: output finite and within [−1, 1], not all zero, every count within its cap.
- Not tested: exact recipe values, sound quality, SDL device behaviour, `runSoundThread` timing.

## Playtest steps

All with headphones, `master_volume_percent` default, 3D view.

1. **Placement (host).** server config `bots = 6`, `game_mode = tdm`, `./play --host`. Correct: bots' shots and explosions get quieter with distance and come from their side; your own shots stay centred; a disc you fire far away explodes faint. Wrong: everything equally loud and centred (the old defect).
2. **Doppler.** Ski at > 60 m/s past a bot that fires a chaingun at you, and stand still while a disc flies past. Correct: pitch drops noticeably as sources pass; never a squeal or a click. Over-corrected: a siren-like octave jump on slow passes (report; tuning `k_doppler_exaggeration`).
3. **Chaingun.** Heavy suit, large chaingun, hold fire 3 s, release, repeat; then medium suit with chaingun M and light with S. Correct: the spin sound rises exactly as the barrels spin up in the sim (~0.75 s L, ~0.5 s M, ~0.25 s S), the first shot falls where the spin sound reaches full, it holds while firing and winds down as the sim spins down; on L two slightly beating rotors; the per-shot sound reads as a fast minigun rattle, not a smear. Also on a joiner watching another heavy fire: same wind-up.
4. **Many rounds.** `bots = 7`, `max_players = 8`, plus a joined second player holding fire with a large chaingun past you; stand in the crossfire. Correct: whiz-bys from several directions, explosions and your hit sounds stay audible over the rattle; no crackle or dropouts.
5. **Hit duo.** `./play --host` on one machine, `./play --connect <ip>` on another with 50-150 ms ping. On the joiner, hit a bot with a disc and with a chaingun. Correct: thump at once, pling one round-trip later, and the gap grows audibly when the ping is raised (e.g. a server further away); a chaingun stream gives a thump train and a pling train offset by the ping, each hit a clean onset, not a smear; a predicted hit the host rejects gives a lone thump. On the host: thump and pling together, heard as one chord, never as a clash.
6. **Getting hit.** Take a chaingun graze, a direct disc and a near-lethal mortar; fall from a height onto flat ground; ski into another player. Correct: louder, longer, harsher with severity; fall and crash give an "oomph", not the hit sound; same on the joiner.
7. **Bounces.** Bouncy grenades onto rock and onto a structure, a thrown flag against a wall, a hover mine before it settles. Correct: one tock per bounce, louder for harder bounces, silent once rolling. On a joiner: your own grenade's bounces with no delay; another player's grenade bounces where it visibly bounces.
8. **Loops.** Ski on a long slope, ride an attach face (structure map), dash into overcharge (and get shocked). Correct: low warm ski hum, steady attach hum without breaks over 10 s, a low electric buzz while overcharged; jet noise as before.
9. **Flags.** `game_mode = ctf` on a map with flag stands: grab, drop (die carrying), throw, capture. Correct: rising swoosh, falling swoosh (also for a throw), fanfare; centred.
10. **Replay tape.** Record 2 minutes with fights (`./play --host`, F9), `./play --replay replays/<file>`. Keypad − to 50 %, 25 %, 5 %: lower and slower, a sound already playing bends with the key press. Keep pressing into −5 %… −100 %: explosions swell backwards and end as the fireball collapses, fire rattles reversed. Keypad / mid-explosion: silence; again: the explosion continues. Right (jump): instant silence, no stuck sounds. Keypad + to 400 %: high, short, no pile-up. Wrong: doubled sounds after a direction change, sounds that keep playing after a jump.
11. **Spooling.** Join with `spectator_rewind_buffer = true`, watch, Left to rewind, End to go live: the switch cuts old sounds cleanly both ways.
12. **Windows.** Steps 1, 3 and 10 on the Windows portable build (`WINDOWS.md`): same result, no extra latency.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own; existing tests that stop compiling because an API moved are updated in the same step (mechanical renames, moved tests), tests for removed APIs are deleted with them. The tester adds the contract tests after the coder.

1. **Audio data split + scene queue (mechanical).** Add `audio/sound_types.hpp` (`:sound_types`) and `audio/sound_queue.hpp` (`:sound_queue`) holding today's data types and queues; rename `LoopQueue` → `SoundSceneQueue` carrying `SoundScene` (`TapeState` with epoch 0 for now); move `LoopSource::rate` into `scene.tape.rate` (`SpoolPublisher` sets it; `sound_player` applies `setRate(scene.tape.rate)` to every loop); `sound.hpp` includes both; `ui:spectate` → `:sound_types`; every thread main, `main.cpp`, `replay_thread`, tests renamed.
2. **Bounce event (physics, client deduction, recordings).** `bounced_this_tick`, `k_bounce_event_min_speed_mm_s`, `BounceEvent`, `WorldStepEvents::bounces`, emission in `world_step.cpp`; `PredictedTick::bounces`; `RemoteProjectileReconstructor::bounces()`; record-only `NetEventKind::k_bounce`, `bounceNetEvents`, decoder bound, `ingest` ignores it; `GameHost` adds bounces to the record feed only; the joined client feeds its deduced bounces to `RecordingSession::clientMessage`. Kernel hash unchanged. Independent of steps 1, 3-6.
3. **Damage taken + local hit (net, server, client).** `DamageTakenData`, `k_damage_taken = 41`, encode/decode, `damageTakenBy`; `GameHost` sends it per joiner per tick (pool from the server state); `PredictedTick::local_hit`. No sound consumer yet.
4. **Spatial math.** `audio/spatial.hpp/.cpp`: move `spatialize`, `stereoGainFrom`, `Spatialization`, `StereoGain`; add Doppler, fly-by gain, extrapolation, closest approach, tape speed, reverse lead.
5. **Synth, cues, budget.** `synth.hpp/.cpp`, `sound_cues.hpp/.cpp`, `voice_budget.hpp/.cpp`; extend `SoundKind`, `LoopKind`, `SoundEvent` (`source_id`, `source_velocity`, `intensity`, `tape_epoch_ns`), `ListenerPose` (`velocity`, `agent_id`), `LoopSource` (`weapon`, `owner`, `velocity`, `spin_levels`), all defaulted. Until step 6 the old `synthesize()` maps new kinds to its neutral blip and the old `LoopVoice` renders new loop kinds as the attach hum (both deleted in step 6).
6. **Voices, mixer, sound thread.** `voice.hpp/.cpp`, `sound_mixer.hpp/.cpp`, `sound_player` rewired; delete `sound.hpp/.cpp`, `SoundEvent::playback_rate` (producers stop setting it), `retimeTone`; drop `audio` → `physics:types`, edit `scripts/dependency_rules.txt`. From here existing events sound with the new recipes, placement and tape.
7. **`app:sound_feed` part 1 (scene, placement, chaingun, fly-bys, bounces, Doppler).** First look up the sim's spin field ("Prerequisite"). `sound_feed.hpp/.cpp` with `carveWork` (moved), `chaingunSpinLevels`, `collectSoundScene`, `ownerVelocity`, `bounceIntensity`, `authoritativeEventSounds`, `liveNetEventSounds`, `bounceSoundEvents`; wire all live paths (replace `collectLoops`, `pushEventSounds`, the joined client's event loop; joined client plays `predict().bounces` as k_local and `remote_reconstructor.bounces()` after each `step()` as k_remote; `SoundDiffer` sets `source_id` = round owner; look-ahead explosions and `pushMineSoundCues` carry the live epoch), `LiveSpool::live_epoch_ns`, `main.cpp`/`ui::listenerPose` velocity and agent id.
8. **Tape in replay and spooling.** `flagCueFor`, `playbackSoundEvents`; `SpoolPublisher` epoch, reverse query window, scene via `collectSoundScene`; delete `pushPlaybackSounds`; update `SpoolPublisher::publish` and `runReplayThread` Doxygen.
9. **Feedback and announcer cues on live paths.** `hurtSeverity`, `hurtSoundEvent`, `hitSoundEvent`, `authoritativeHitSounds`; local/host: duo (both at now), hurt from `damageTakenBy(events, k_ego_agent_id, pool)`, flags from `matchEvents()`; joined client: `predict().local_hit` → thump, `k_hit_confirm` → pling, `k_damage_taken` → hurt, `k_match_event` → flag cue (all through `spool.liveSounds`).

Prerequisite: the developer's sim spin-up commit is on main before step 1 (D3); if it is not, stop and report rather than guessing a field. Parallelism: steps 2 and 3 touch only physics/net/server/client/replay wiring and may run beside steps 4-6 (audio only). The plan as a whole conflicts with any plan editing `app/session*.cpp`, `app/main.cpp`, `app/replay_thread*`, `physics/projectile*`, `physics/world_step.cpp`, `net/game_events*`, `net/messages*`, `server/game_host.cpp` or `client/game_client*`; run it alone there.

## Out of scope / follow-ups (for ISSUES or backlog when the plan lands)

- Proximity voice chat (verdict above) and a Mumble Link positional-audio writer (`csvs/unbound - core features.csv` "positional audio for coms, e.g. mumble interface") as a new backlog item.
- WAV sample override per cue (`SDL_LoadWAV` + `SDL_ConvertAudioSamples`, no new dependency, plus a `sounds/` directory in `dist/`), D1.
- Bounces off agents and other rounds (resolved outside `stepProjectile`).
- Kill/death sounds; `NetGameEvent` melee kind; mine and melee cues in playback; hit/hurt in replay (would need `k_damage_taken` recorded and the host's own hits in host files); team-aware flag cues and a flag-return cue; occlusion; speed-modulated ski hum; dev time scale as tape rate; ALSA-only Linux SDL build; ISSUES "Attach hum" (b) (physics-published dissipation).
- The `SoundOrigin` timbre still differs between host (`k_local`) and joiner (`k_remote`) for the same bot shot; unify if playtest notices.

## Open questions

None. Resolved with the developer on 2026-10-02 (D1-D6 in the header).

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (today's code for the kept laws; the sim's own constant for spin-up; the rest marked as engineering choices with their reason).
- [x] No new dependency edge violates MAP.md; no include cycle (`audio -> physics` removed; `app:sound_feed` uses only edges `app` already has).
- [x] Simulation invariants in GUIDELINES.md hold (one new event in the side channel from a transient flag; kernel hash unchanged).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
