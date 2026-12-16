# PLAN-own-jet-pan: your jets sound from the side the exhaust points to

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-12-16.md ("sound locality: if you jet to the side, the sound seems to first come from that side and then move over, user was very confused (it feels like if my jets point right, the sound should come from the right, not the other way around)")
Concept sources: none (audio presentation).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Strafing on jets must not throw your own jet sound hard into the ear you move toward. Decided with the developer: your own jet loop is centred and panned toward the exhaust side by at most half (move left: thrust left, exhaust right, sound right of centre); and every source within 3 m pans less the closer it is, so a sound at your own position can no longer jump to one ear.

## Scope

- In: a near-field pan fade in `spatialize`; own loops (the listener's own agent) placed at the listener with no Doppler; the own jet loop panned by its exhaust direction; `LoopSource` carries the jet thrust direction.
- Out: remote jets' exhaust panning, sample or level changes, occlusion (ISSUE 26-07-09-03).

## Current state

- `session/sound_feed.cpp` `collectSoundScene`: every jetting agent, the local one included, gets a `LoopKind::k_jet` `LoopSource` at its body position with its velocity (`agentLoop`).
- `audio/sound_mixer.cpp` `renderChunk` loop pass: each loop is placed at `extrapolatePosition(source.position, source.velocity, tape rate, cursor - scene stamp)` (up to `k_max_extrapolation_ns` = 50 ms ahead), then `spatialize(m_listener, position)`, then Doppler against the listener.
- The listener (`shell/cameras.cpp` `updateListener`) for a player with a body sits at the body position of the frame (`last_ego_pos_mm`), not extrapolated, facing the look yaw; its `agent_id` is the local agent.
- `audio/spatial.cpp` `spatialize`: `pan = clamp((d.x*rx + d.y*ry) / horiz, -1, 1)` with `(rx, ry) = (sin yaw, -cos yaw)` (the right vector) and `horiz` the horizontal distance; the pan depends only on the bearing, not on the distance.
- So the own jet, extrapolated a few centimetres along the velocity while the listener stays put, pans fully (±1) toward the direction of motion as soon as the strafe builds speed: the reported "comes from the side I move to". With `jet_thrust_dir` the exhaust points the other way.
- `state/agent.hpp` `BodyState::jet_thrust_dir`: unit thrust direction on a 1/10000 grid, zero when not jetting; "rides the snapshot so every viewer ... can point the exhaust opposite it". Hover = `(0, 0, 1)` at rest.
- One-shots already treat the listener's own events as non-positional (`isPositional`, `audio/sound_cues.hpp`).

## Design

Modules: `//src/unbound/audio:sound_types`, `//src/unbound/audio:sound` (spatial, sound_mixer), `//src/unbound/session:sound_feed`. No new edge (sound_feed already depends on audio).

- `LoopSource` gains `SoundVec3 thrust_dir;` (zero unless k_jet). `agentLoop` for `k_jet` copies `body.jet_thrust_dir` (x, y, z as doubles).
- `spatial.hpp` constants: `k_pan_full_mm = 3000.0` (engineering choice: the default near radius; within it the bearing of a source is no longer a useful cue) and `k_own_jet_pan_max = 0.5` (developer: half pan at most).
- `spatialize`: after today's pan, `pan *= min(1, dist / k_pan_full_mm)` with `dist` the 3D distance. Gain unchanged.
- `ownJetPan(listener, thrust_dir)`: `clamp(-k_own_jet_pan_max * (thrust_dir.x * rx + thrust_dir.y * ry), -k_own_jet_pan_max, k_own_jet_pan_max)` with the same right vector; the horizontal part is not renormalised, so a vertical thrust pans less, a hover not at all.
- Mixer loop pass: a loop is *own* when `listener.agent_id` is set and equals `source.owner` and the kind is not `k_flyby`. An own loop gets `Spatialization{1.0, kind == k_jet ? ownJetPan(m_listener, source.thrust_dir) : 0.0}` and pitch factor `|tapeSpeed(rate)|` (Doppler 1). Others are unchanged. Selection (`setScene`'s audible gain) treats an own loop's gain as 1.

### Public API sketch

```cpp
// audio/sound_types.hpp, LoopSource:
/// The jet thrust direction of the agent (unit, world frame) for k_jet; zero for every other
/// kind. The exhaust points the opposite way.
SoundVec3 thrust_dir;

// audio/spatial.hpp
/// \brief Distance, mm, from which a source pans by its full bearing; nearer sources pan by
///   distance / k_pan_full_mm of it.
inline constexpr double k_pan_full_mm = 3'000.0;
/// \brief The largest pan of the listener's own jet loop.
inline constexpr double k_own_jet_pan_max = 0.5;

/// spatialize \detail change: "... Pan is the source bearing projected onto the listener's right
///   vector (+1 right, -1 left, 0 straight ahead/behind/above), multiplied by
///   min(1, distance / k_pan_full_mm) with the 3D distance: a source at the listener pans 0, one
///   at k_pan_full_mm or farther by its full bearing. ..."

/// \brief The pan of the listener's own jet loop: the exhaust (-thrust_dir) projected onto the
///   listener's right vector (sin facing_yaw, -cos facing_yaw), times k_own_jet_pan_max,
///   clamped to [-k_own_jet_pan_max, k_own_jet_pan_max].
/// \detail Thrust to the listener's left (exhaust right) pans right (> 0); thrust straight up or
///   zero pans 0; the horizontal part is not renormalised, so a thrust tilted up pans by its
///   horizontal share. Reads listener.facing_yaw only. Pure.
[[nodiscard]] double ownJetPan(ListenerPose const& listener, SoundVec3 const& thrust_dir);

// sound_mixer.hpp, renderChunk \detail addition:
///   A loop whose source.owner equals listener.agent_id (set) and whose kind is not k_flyby is
///   the listener's own: it is placed with gain 1 and pan ownJetPan(listener, source.thrust_dir)
///   for k_jet, 0 for the other kinds, and pitched by |tapeSpeed(rate)| alone (no Doppler).
// sound_mixer.hpp, setScene \detail: an own loop's audible gain for selection is 1.

// sound_feed.hpp, collectSoundScene \detail addition: a k_jet loop carries the agent's
//   body.jet_thrust_dir as thrust_dir.
```

### Blast radius

- `//src/unbound/audio:sound_types`: 131 dependents (one field with a default): its own first step.
- `//src/unbound/audio:sound` (spatial.hpp, sound_mixer.hpp): 82; `//src/unbound/session:sound_feed`: 69.
- Changed files: sound_types.hpp, spatial.hpp, spatial.cpp, sound_mixer.hpp, sound_mixer.cpp, sound_feed.hpp, sound_feed.cpp. Modules: audio, session. About 35 coder turns.

### Derived data

None (no wire: `jet_thrust_dir` is already in the snapshot; no kernel change; the capture-run audio of scene scripts changes, which nothing pins).

## Acceptance criteria

- `spatialize`: a source 1 m to the right pans 1/3, 3 m and 10 m to the right pan 1, one at the listener pans 0; gains unchanged from today for every distance.
- `ownJetPan`: thrust (0, 1, 0) with facing yaw 0 (thrust to the left, exhaust right) gives +0.5; thrust (0, -1, 0) gives -0.5; (0, 0, 1) and zero give 0; (0, 0.6, 0.8) gives +0.3.
- In the mixer, the listener's own jet loop renders with left/right gains `stereoGainFrom({1, ownJetPan})` whatever its extrapolated position; a remote agent's jet at the same position is placed by `spatialize`.
- Own loops of kinds other than k_jet render centred (`stereoGainFrom({1, 0})`).

## Test contract

- `spatialize`: pan fade classes: distance 0, below 1 mm (coincident: pan 0, gain 1), 1 m, k_pan_full_mm - 1 mm (pan just under full), k_pan_full_mm, beyond; bearing ahead/behind/above (0); near_mm variants do not change the pan.
- `ownJetPan`: the four directions relative to the facing (left, right, forward, back: forward/back thrust pans 0), vertical, zero, tilted; facing yaw rotated by 90 degrees rotates the result accordingly; the bound is never exceeded.
- `SoundMixer`: own vs remote k_jet at an offset of 5 cm along +right: the own loop's channel gains equal `stereoGainFrom({1, ownJetPan})`, the remote one's equal `stereoGainFrom(spatialize(...))`; listener without agent_id: every loop is remote.
- `collectSoundScene`: a jetting agent's k_jet source carries its `jet_thrust_dir`; non-jet loops carry zero.
- Smoke: a SoundMixer fed a scene with the local agent jetting left at 10 m/s (velocity along +y, thrust (0,1,0), facing yaw 0) for 200 ms of chunks: the right channel's energy exceeds the left's in every chunk, and their ratio is that of `stereoGainFrom({1, 0.5})`.
- Do not test: the constants' values beyond the relations above.

## Playtest steps

- P-AUD-21 Own jet side (headphones, `./play`, first person, default volumes, flat ground). Hover, then strafe left on jets for 3 s, then right. Correct: hover sounds centred; strafing left the jet sits clearly right of centre (never only in the right ear) and stays there for the whole strafe, strafing right mirrors it. Wrong: the jet swings into the left ear when you strafe left, or wanders between ears during one strafe. Over-corrected: you cannot hear any side at all while strafing. Then let a bot jet past you within 2 m: its sound passes from one side to the other without a jump at the closest point.

Supersedes: none.

## Sequencing

1. `sound_types.hpp`: `LoopSource::thrust_dir`. Build `//src/unbound/...`.
2. `spatial.hpp/.cpp`: constants, near fade, `ownJetPan`. Build `//src/unbound/audio/...`.
3. `sound_mixer.hpp/.cpp`: own-loop placement and selection gain. Build `//src/unbound/audio/...`.
4. `sound_feed.hpp/.cpp`: fill `thrust_dir`. Build `//...`.

Disjoint from every other plan of this backlog.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch Doxygen complete.
- [x] Numbers sourced (3 m: the near radius; 0.5: developer).
- [x] Current state cited from code (sound_feed, mixer, spatial, cameras listener, agent.hpp).
- [x] No geometric probe needed: the pan rule is a pure function with asserted values.
- [x] Playtest only audio perception, absolute.
- [x] P-AUD-21 free; ISSUE 26-07-09-03 exists.
- [x] No new edge.
- [x] Blast radius; the 131-dependent header is step 1 alone.
- [x] Simulation untouched.
- [x] Criteria cover the scope; open questions empty.
