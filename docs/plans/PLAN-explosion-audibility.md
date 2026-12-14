# PLAN-explosion-audibility: explosions louder than shots, own shots a notch down

Status: ready
Pair: low
Backlog source: none; from the developer's report that blasts 20 m away are not heard in local play or on a listen host.
Concept sources: guidance/unbound - weapons - public summary.csv row "boom blaster (special slowly expanding projectile of pure knockback, very loud)" (it stays the loudest *shot*; this plan only puts every blast above it).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A blast must be the loudest event in the mix: louder at its source than any shot, and still clearly heard 20-50 m away. Today a fight near you plays as gunfire and fly-bys with blasts nearly silent, which reads as eerie and hides the most important event a jetpack shooter has: where splash is landing. The listener's own shots drop by 10 % to leave room.

## Scope

- In:
  - Explosions use their own distance curve: full volume within 10 m, then inverse distance; the 150 m cutoff and the taper are unchanged.
  - Explosion recipes are louder per payload, have a quieter sub-bass sine (explosive payload) and a mid-band "crack" layer (explosive and impulse payloads), so they stay audible on small speakers.
  - The listener's own shots (non-positional `k_fire` one-shots) play at 0.9 times their level.
- Out:
  - Occlusion, samples, reverb, a limiter or compressor on the master bus (ISSUE 26-07-09-03 stays open for samples and occlusion).
  - Any change to other kinds' gains, to fly-bys, to loops, to the remote timbre scale (`k_remote_gain_scale` stays 0.7) or to config keys. No new config key: the user did not ask for a slider.
  - Re-rendering already published advent videos.

## Current state

Read for this plan at `BASE` 1139924:

- No event is lost. `local_session.cpp:780` and `host_session.cpp:494` both call `produceAuthoritativeSounds` (`session/session_sounds.cpp:191`), which queues every explosion either ahead from the look-ahead (`lookAheadExplosions`) or from the step's events (`authoritativeEventSounds`, `session/sound_feed.cpp:289`), both with origin `k_local`. The one-shot budget (`audio/voice_budget.hpp`, 32 voices) does not drop them; `SoundKindVolumes` (`audio/sound_types.hpp:45`) has no explosion entry.
- Distance: `spatialize` (`audio/spatial.cpp:33`) gives `3 m / d` beyond 3 m (`k_sound_near_mm`, file-local), times a linear taper to 0 over the last 40 m before 150 m (`k_sound_max_mm`, `k_sound_taper_mm`). At 20 m: 0.15 (-16.5 dB). All one-shots share it; `SoundMixer::push` (`sound_mixer.cpp:210`, audible gain for the budget) and `SoundMixer::renderChunk` (`sound_mixer.cpp:266`, stereo placement) call it. Lines 88, 135 and 290 are loops and fly-bys and are untouched.
- Recipe: `explosionRecipe` (`audio/sound_cues.cpp:243`): `scale = clamp(blastCentreHitpoints(w) / 500, 0.25, 2.5)`, `gain = min(0.6, 0.3 * (0.5 + 0.5 * scale))`; explosive (and default) payload = low-pass noise 2000->300 Hz (layer gain 0.8) + sine 60->35 Hz (layer gain 0.6); impulse = sine 90->40 Hz (1.0) + low-pass noise 300 Hz (0.4); shock = high-pass 3 kHz crackle with tremolo (0.6) + saw 220 Hz (0.4). Every layer's decay and sweep are then multiplied by `0.6 + 0.7 * scale` and every frequency by `1 / sqrt(scale)`.
- Own shots: `isPositional` (`sound_cues.cpp`) returns false for `k_fire` whose `source_id` is the listener's agent; the mixer then plays it centred at gain 1. Kind volumes are applied per one-shot in `renderChunk` (`kind_volume`, `sound_mixer.cpp` after line 270).
- Measurement (inline throwaway test at `BASE`, not kept under `probes/`): every cue rendered by `renderRecipe` at 48 kHz, then a 2nd-order 100 Hz high-pass (RBJ, Q 0.707, standing in for small speakers), then the loudest 50 ms RMS window. Shots (local origin): loudest is the boom blaster at -20.3 dB, disc M -21.7 dB, grenade launcher M -24.8 dB. Explosions (local) today: -23.0 dB (impulse) down to -31.2 dB (shock grenade), explosive discs about -28 dB. So above 100 Hz every blast is 3-11 dB *below* the loudest shot at its source, and a further 16.5 dB down at 20 m.
- STATUS: `docs/status/presentation.md`, "Audio".

## Design

All in module `audio` (`//src/unbound/audio:sound`). No new dependency edge, no sim, net, wire or config change.

1. `audio/spatial.hpp` / `spatial.cpp`
   - Make the near radius public: `inline constexpr double k_sound_near_mm = 3'000.0;` (moved from the .cpp; same value).
   - Add `inline constexpr double k_explosion_near_mm = 10'000.0;` (engineering choice: from the measurement, at 20 m a blast lands about level with the listener's own disc shot and within 10 m clearly above it; blasts carry farther than gunfire).
   - `spatialize` gains a third parameter `double near_mm = k_sound_near_mm`; `atten = d <= near_mm ? 1 : near_mm / d`; taper and cutoff unchanged.
   - Add `nearRadiusMm(SoundKind kind)`: `k_explosion_near_mm` for `k_explosion`, else `k_sound_near_mm`.
2. `audio/sound_mixer.cpp`: the one-shot calls at line 210 (`push`) and 266 (`renderChunk`) pass `nearRadiusMm(event.kind)`. Loops and fly-bys keep the default.
3. `audio/sound_mixer.hpp` / `.cpp`: `inline constexpr float k_own_fire_gain = 0.9F;` (the developer's "10 %"). In `renderChunk`, a one-shot whose kind is `k_fire` and that is not positional is multiplied by `k_own_fire_gain` together with its kind volume. Positional shots (anyone else's, and any shot when there is no listener agent) are unchanged. Update the `renderChunk`/`push` Doxygen that states the per-sample gain.
4. `audio/sound_cues.cpp` `explosionRecipe`:
   - `gain = base(payload) * (0.95 + 0.05 * scale)`; base: explosive and default `1.3`, impulse `0.45`, shock `0.95`. Delete `k_explosion_gain_cap`. (Flattened load scaling: the old 0.5..1.75 spread put the mortar's peak into the clamp before the small blasts were loud enough; gain still rises with load, so the existing "larger load gives gain not lower" contract holds.)
   - Explosive/default: the sine layer's gain `0.6 -> 0.2` (`tone(k_sine, 60, 35, 220, 220, 0.2, 3.0)`); the sub-bass carried the peak but almost none of the audible energy.
   - Explosive/default and impulse: append a third layer, the crack, `noise(FilterKind::k_bandpass, 1500.0, 1500.0, 0.0, 100.0, 1.0, 0.9, 0.5)`. It goes through the same length and pitch scaling loop as the other layers. Shock keeps its two layers (its crackle already sits at 3 kHz).
   - Constants live as named `constexpr` in the anonymous namespace: `k_explosion_base_gain_explosive`, `k_explosion_base_gain_impulse`, `k_explosion_base_gain_shock`, `k_explosion_load_share = 0.05`, `k_explosion_crack_hz = 1500.0`.
   Measured with these exact values (same method as above): explosions -16.2 to -17.4 dB (explosive -16.2..-16.8, impulse -16.2..-16.3, shock -17.4), rendered peak at most 0.91 (shock grenade; mortar 0.89). Loudest shot -20.3 dB: every blast is at least 2.9 dB above it, about 5 dB above a disc shot. With the 10 m near radius a disc blast at 20 m is about -22.7 dB, level with the listener's own disc shot after the 0.9 (-22.6 dB); at 10 m about 6 dB above it; at 50 m about -30.7 dB where it used to be about -43 dB.
5. `audio/sound_cues.hpp`: extend the `k_explosion` bullet of `cueRecipe`'s Doxygen with the loudness relation in the Public API sketch.

### Public API sketch

```cpp
// audio/spatial.hpp
/// \brief Full-gain radius of the default distance curve, mm.
inline constexpr double k_sound_near_mm = 3'000.0;
/// \brief Full-gain radius of an explosion's distance curve, mm.
inline constexpr double k_explosion_near_mm = 10'000.0;

/// \brief Distance attenuation + stereo pan of `source` heard from `listener` (reads its
///   position and facing_yaw only).
/// \detail Gain is an inverse-distance curve with a near-clamp (1 within `near_mm`, near_mm / d
///   beyond) times a linear taper to exactly 0 at 150 m over its last 40 m (nothing pops at the
///   cutoff); 0 at and beyond 150 m whatever `near_mm`. Pan is the source bearing projected onto
///   the listener's right vector (+1 right, -1 left, 0 straight ahead/behind/above). Pure and
///   total (a source coincident with the listener gives gain 1, pan 0). Gain is non-decreasing in
///   `near_mm` at every distance.
/// \pre near_mm > 0.
[[nodiscard]] Spatialization spatialize(ListenerPose const& listener, SoundVec3 const& source,
                                        double near_mm = k_sound_near_mm);

/// \brief The full-gain radius a one-shot of `kind` is placed with: k_explosion_near_mm for
///   k_explosion, k_sound_near_mm for every other kind. Pure.
[[nodiscard]] double nearRadiusMm(SoundKind kind);

// audio/sound_mixer.hpp
/// \brief The factor a non-positional k_fire one-shot (the listener's own shot) is rendered
///   with, on top of its kind volume; every other one-shot renders at 1.
inline constexpr float k_own_fire_gain = 0.9F;
```

`SoundMixer::push` Doxygen: audible gain = `spatialize(listener, event.source_position, nearRadiusMm(event.kind)).gain` when positional, else 1. `renderChunk`: a positional one-shot is placed with the same near radius; a non-positional `k_fire` one-shot's samples are multiplied by `k_own_fire_gain`.

`cueRecipe` Doxygen, `k_explosion` bullet, add: "Loudness: for every weapon w with blastCentreHitpoints(w) > 0, the local-origin k_explosion cue of w, rendered by renderRecipe at 48 kHz and high-passed at 100 Hz (2nd order), has a loudest 50 ms RMS at least 2 dB above that of the local-origin k_fire cue of every weapon, and its rendered peak stays below 0.95."

### Blast radius

- `audio/spatial.hpp`, `audio/sound_cues.hpp`, `audio/sound_mixer.hpp`: all in `//src/unbound/audio:sound`, 81 reverse dependencies (`bazel query 'rdeps(//..., //src/unbound/audio:sound)' | wc -l`). The `spatialize` change is source compatible (defaulted parameter), so no caller outside the mixer is edited.
- Expected size: 6 source files (3 headers, 3 .cpp) plus their tests, one module, about 30-40 coder turns.

### Derived data

None in the simulation: no kernel hash, snapshot version, baked map or hold table is touched. Audio rendered by `capture_audio` from replays (advent footage) sounds different from now on; already published videos are not re-rendered. Existing tests checked against the new numbers: `RemoteIsLowerAndQuieterForTheFourWorldKinds` (remote scale unchanged, holds), the load relation test at `sound_cues_test.cc:257` (gain still rises with load, nominal_hz and duration unchanged in form, holds), `EventsArePlacedAgainstTheListenerOfTheSameCall` (uses k_fire, default near, holds), `FullPoolAdmitsAnExplosion` (class order unchanged, holds).

## Acceptance criteria

- `spatialize(l, s)` returns exactly what it returned at `BASE` for every input (default near 3 m).
- `spatialize(l, s, k_explosion_near_mm).gain` is 1 for 0 <= d <= 10 m, 10/d (m) for 10 m < d <= 110 m (0.5 at 20 m, 0.2 at 50 m), tapers linearly to 0 at 150 m, and is 0 at and beyond 150 m.
- `nearRadiusMm(k_explosion) == 10'000.0`; every other `SoundKind` gives `3'000.0`.
- The mixer places and budgets explosion one-shots with the 10 m radius, every other one-shot with 3 m; loops and fly-bys are unchanged.
- A non-positional `k_fire` one-shot renders at 0.9 times what it rendered at `BASE` (same kind volumes); a positional `k_fire` one-shot and every other kind render as at `BASE`.
- For every weapon with `blastCentreHitpoints(w) > 0`, the local explosion cue's 100 Hz high-passed loudest 50 ms RMS is at least 2 dB above every weapon's local fire cue, and its rendered peak is below 0.95.
- The explosive and impulse explosion recipes hold three layers, the shock recipe two; `k_explosion_gain_cap` is gone.
- Every existing contract in the `cueRecipe` Doxygen still holds (payloads differ, load monotonicity, remote lower and quieter, layer count and duration bounds).
- `tools/run_tests.sh`, `unused_deps.py --check`, `dependency-graph.sh --check` and `check_docs_refs.py --check` pass.

## Test contract

- `spatialize` with `near_mm`: distances 0, just inside and outside `near_mm`, 20 m, 50 m, inside the taper (120 m), exactly 150 m, beyond; `near_mm` of 3 m and 10 m. Assert the gain formula, gain 0 at 150 m for both, gain non-decreasing in `near_mm` at a fixed distance, pan independent of `near_mm`. The default argument equals passing `k_sound_near_mm`.
- `nearRadiusMm`: every `SoundKind` enumerator (explosion vs the rest).
- `SoundMixer`: push an explosion and a k_fire from another agent at the same 20 m point; the explosion's `audible_gain` equals `spatialize(..., k_explosion_near_mm).gain` and exceeds the shot's. Render a listener-owned k_fire and the same shot pushed from another agent at the listener's position (gain 1, centred): the own shot's chunk is 0.9 times the other's, sample by sample (same PCM, same kind volumes). Render a positional k_fire: unchanged by `k_own_fire_gain`.
- `cueRecipe` loudness relation exactly as documented (renderRecipe at 48 kHz, 2nd-order RBJ 100 Hz high-pass Q 0.707, 50 ms windows; the hop is the tester's choice, at most 5 ms). Iterate `allWeapons()`; explosion side over weapons with `blastCentreHitpoints > 0`.
- Smoke: none new; `//:smoke` already exercises the sound feed.
- Do not test: the base gains, the crack layer's frequency or Q, the sine layer gain, the 0.05 load share, exact dB values beyond the documented 2 dB margin and 0.95 peak.

## Playtest steps

Replace P-AUD-01 with P-AUD-20 (and point P-WIN-01 at P-AUD-20 in place of P-AUD-01).

- P-AUD-20 Blast loudness: headphones, then laptop speakers (name them), default `master_volume_percent`, `./play --host`, `bots = 6`, `game_mode = tdm`, a disc launcher. (1) Fire discs at a wall 10 m away, then 20 m, then 50 m: each blast is louder than your own shot at 10 m, about as loud at 20 m, quieter but plainly heard at 50 m, with a short bright crack on top of the boom on laptop speakers too. (2) Stand 20-40 m from bots fighting: their blasts stand out over their shots and the fly-bys, from their side. (3) Bot shots and blasts still get quieter with distance and come from their side; own shots centred. Wrong: blasts still lost under gunfire, or a blast at 50 m inaudible. Over-corrected: a blast within 10 m crackles or distorts, masks the hit pling, or blasts 80 m away are as loud as your own shot.

## Sequencing

1. `spatial.hpp`/`.cpp`: public `k_sound_near_mm`, `k_explosion_near_mm`, `near_mm` parameter, `nearRadiusMm`.
2. `sound_mixer.hpp`/`.cpp`: pass `nearRadiusMm` at the two one-shot call sites; `k_own_fire_gain` in `renderChunk`; Doxygen.
3. `sound_cues.cpp`/`.hpp`: the new explosion recipe and the loudness relation in the Doxygen.

Steps 1-3 touch only `src/unbound/audio/`; they can run in parallel with any plan that does not edit that directory. The orchestrator updates `docs/status/presentation.md` "Audio" when it lands.

## Open questions

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Measured premises carry their numbers and `BASE` (inline measurement, not kept under `probes/`).
- [x] Playtest steps hold only what a human must hear, in absolute terms, and name the step they supersede.
- [x] Playtest ID P-AUD-20 is free; no issue IDs created.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants untouched (audio only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
