# Plan: sound system — spatial, per-source, continuous

Proposed, phased. **Deliberately orthogonal**: sound is a local side-channel
that consumes the existing `WorldStepEvents` stream plus per-agent `PlayerState`
flags and the ego's pose. It adds **no** simulation state, touches **no** wire
format (sounds are never serialized), and needs no determinism guarantees (the
sim is deterministic; audio hangs off it read-only). So this plan can run fully
in parallel with physics/render/netcode work — the only shared edit is the
`SoundEvent` struct + the one producer bridge (`pushEventSounds`), which Phase 0
settles once.

## Where the system is today

- `physics/events.hpp`: `FireEvent` and `ExplosionEvent` each already carry a
  `ProjectileKind kind` and a world `position` (mm). The data for per-weapon and
  per-load, positioned sound **already exists** at the source.
- `audio/sound.hpp`: the audio-layer `SoundEvent` carries only
  `{SoundKind (fire|explosion), SoundOrigin (local|remote), play_at_ns}` — it
  **drops** kind and position at the bridge. `synthesize(SoundEvent)->ToneSpec`
  is a pure kind/origin→tone map. `SoundMixer` schedules fixed-length **mono**
  PCM onto a timeline and mixes overlaps; pure and unit-tested.
- `audio/sound_player.cpp` (`runSoundThread`): owns one SDL audio stream, drains
  the `SoundQueue`, renders a tone per event. Mono out. No listener, no
  position.
- Producers split by authority (STATUS "Sound"): host/local push from the
  once-per-tick `stepWorld` event stream; the predicted client uses the
  idempotent `SoundDiffer`. Origin tags local (crisp) vs remote (dull).
- Gaps already logged (ISSUES): kill/death sounds unwired; look-ahead lead is
  authoritative-only; tones are synthesized, not samples.

## Phase 0 — widen the event, settle the bridge (do first, small)

Everything else builds on a `SoundEvent` that keeps what the source knows.
Extend it to carry: the **source world position** (`Vec3` mm), the
**`ProjectileKind`** (or a broader `SoundSourceId` once loops arrive), and keep
origin + `play_at_ns`. Update the single bridge (`pushEventSounds` /
`SoundDiffer`) to fill them from `FireEvent`/`ExplosionEvent`. No audible change
yet — this is the data conduit the next phases consume. *Acceptance:* existing
sound tests still pass with the widened struct; the bridge forwards position +
kind (unit-checked).

## Phase 1 — 3D placement (distance + pan)

The headline "properly placed in 3D". Independent of timbre.

- **Listener pose to the sound thread.** Add a `SnapshotBuffer<ListenerPose>`
  (ego world position + facing yaw), published each frame from `main.cpp` like
  the existing HUD buffers, read by `runSoundThread`. (Local ego pose; on the
  networked client the same predicted ego.)
- **Pure spatializer.** `spatialize(ListenerPose, source_pos) -> {gain, pan}`:
  gain from a distance-attenuation curve (inverse / inverse-square with a
  near-clamp and a max-audible cutoff, `k_sound_*` constants); pan in [-1, +1]
  from the source bearing relative to the listener's facing. Unit-tested (source
  dead-ahead → center; hard left → pan -1; far → gain ≈ 0).
- **Stereo mixer + output.** `SoundMixer` schedules with a `{gain, pan}` and
  renders **two** interleaved channels (equal-power pan law); `runSoundThread`
  opens a stereo stream. Mono tone in, stereo placed out.
- Origin's local/remote timbre split stays; local ego-origin sounds (your own
  shots) may bypass attenuation (always full, centered) since they're "you".

*Acceptance:* spatializer unit tests; mixer stereo-render test (a hard-left
source has silent right channel); a far source is inaudible. *Playtest:* shots
and blasts pan and fade with where they happen.

## Phase 2 — per-weapon fire, per-load explosion (timbre)

Independent of placement; both read the `kind` Phase 0 now carries.

- **Per-weapon fire.** `synthesize` maps each `ProjectileKind` (chaingun/disc/
  grenade/mortar/…) to a distinct fire timbre (freq/duration/envelope). Keep it
  a pure table so it stays unit-tested.
- **Explosion oomph by explosive load.** The blast size already varies by kind
  (projectile blast/damage params — one source of truth in the projectile data,
  not a duplicated table): map a larger load to lower fundamental + longer decay
  + higher amplitude (more "oomph"), a small load to a tight crack. Derive the
  scale from the projectile's own blast radius / damage so it can't drift from
  the sim.
- Enrich the tone model as needed (a `ToneSpec` with an amplitude envelope /
  a couple of partials) so "bassy" and "oomph" are expressible; keep
  `synthesize` pure.

*Acceptance:* `synthesize` table tests (each weapon distinct; explosion
amplitude/decay monotonic in load). *Playtest:* weapons sound different; a
mortar lands heavier than a disc.

## Phase 3 — continuous sounds (jet thruster, attach hum)

The one real architectural addition: sustained, looping voices driven by
**state**, not one-shot events.

- **State, not events.** `PlayerState` already carries `jetting` and
  `structure_supported` (attach). Each frame the producer samples them per
  audible agent (ego + nearby remotes) and maintains a small set of **active
  loops** `{jet, attach}` with the agent's position, handing the sound thread a
  "these loops are on, here" update (edge-triggered start/stop, or a replace-set
  each frame).
- **Sustained voices in the mixer.** Add a looping/sustained voice type
  (an oscillator with attack/release) alongside the one-shot scheduled PCM, so a
  loop starts, tracks its moving source's `{gain, pan}` (Phase 1) each chunk,
  and **cross-fades out** on stop (no click). Jet = a bassy thruster (low
  fundamental + noise), attach = a low steady hum.
- Remote agents' loops are driven by their snapshot/interpolated `jetting`/
  `structure_supported` + interpolated position, so you hear someone else jet
  past you — fits the existing local/remote model (no wire change: the flags
  already ride snapshots).

*Acceptance:* voice attack/release unit test (no discontinuity at start/stop); a
loop follows a moving source's pan. *Playtest:* jetting rumbles, attaching hums,
both fade in/out cleanly and pan with the agent.

## Phase 4 (low priority, gated) — occlusion, then reflections

Only if it stays cheap; explicitly stop-if-hard.

- **Occlusion (cheap first).** One ray listener→source against structures +
  terrain; if blocked, apply a muffle (gain cut + a one-pole low-pass) rather
  than silence. Reuses the structure/terrain contact machinery read-only.
- **Reflections / proper modelling (stretch).** A few probe rays to nearby
  reflective surfaces feeding delayed, attenuated echoes / a small reverb sized
  by the enclosing geometry. High cost; **do not start unless Phase 4a proved
  cheap and the feel wants it** — otherwise leave as a documented non-goal.

*Acceptance:* occlusion unit test (a source behind a box is quieter + low-passed
than in the open). *Playtest gate:* muffling reads right; reflections (if built)
don't smear transients.

## Determinism / netcode (non-issues, stated)

- Sound is **never** in `WorldState` or on the wire; it hangs off the local
  event stream + local pose. No snapshot, no reconcile, no determinism bar.
- The local/remote **origin** split already models "my predicted action" vs
  "server-confirmed"; loops extend it via remote agents' snapshot flags. No new
  wire fields.

## Touch list

- `audio/sound.hpp` — widen `SoundEvent` (Phase 0); richer `ToneSpec` +
  `spatialize`/voice types (1–3); stereo `SoundMixer`.
- `audio/sound.cpp` — `synthesize` per-weapon/per-load table; stereo render;
  sustained voices.
- `audio/sound_player.{hpp,cpp}` — stereo stream; consume `ListenerPose`; drive
  loops.
- `app/session.cpp` / the producer bridge (`pushEventSounds`, `SoundDiffer`) —
  fill position/kind; sample `jetting`/`structure_supported` for loops.
- `app/main.cpp` — publish the `ListenerPose` buffer each frame.
- `physics/projectile_kind.hpp` (read-only) — the blast/load figure the
  explosion timbre scales from (one source of truth).
- `audio/sound_test.cc` — spatializer, stereo mix, synth table, voice envelope,
  occlusion tests.
- `audio/BUILD.bazel` — any new deps (structure/terrain query for Phase 4).

## Parallelism note

Phases 1 (placement) and 2 (timbre) are independent and can be built
concurrently once Phase 0 lands the widened struct. Phase 3 depends on Phase 1
(loops want placement). Phase 4 is optional and last. None of it blocks or is
blocked by physics/render/netcode work.
