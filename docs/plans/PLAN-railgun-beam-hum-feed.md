# PLAN-railgun-beam-hum-feed: every visible rail beam feeds a hum source

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-sound-effects.md (series `docs/plans/PLAN-RUNWAY-musical-sound-effects.md`, piece MS-5c; branch `feature/musical-sound-effects`)
Concept sources: none.
Depends on: MS-5b `PLAN-railgun-beam-hum-voice.md` merged (`LoopKind::k_beam_hum`, `LoopSource::path_end`, `LoopSource::level`).

## Goal

Every railgun beam that is still drawn hums for as long as it shows: the session adds one `k_beam_hum` loop source per such beam to each sound scene, with the beam's fade as its level, using one shared beam-timing rule with the renderer.

## Scope

- In: a leaf header for the beam timing shared by render and session; `beamHumLoops` in `session/sound_feed`; the four places that publish a sound scene append its result.
- Out: the hum's sound and placement (MS-5b), the stroke (MS-5a).

## Current state

- `src/unbound/render/visuals.hpp` (target `//src/unbound/render:visuals`, 102 dependents): `k_beam_hold_ns = 1'300'000'000`, `k_beam_fade_ns = 200'000'000`, and `beamTrailAlpha(kind, age_ns)`: `trailHeadAlphaForProjectile(kind)` for age ≤ hold (negative ages included), then linear to 0 at hold + fade, 0 at and beyond, 0 for a non-beam kind.
- `scripts/dependency_rules.txt`: `session` may use `render:api`, `render:faction_style`, `render:timeline_marker`, not `render:visuals`.
- Ended rounds: `SessionViewBuilder` (`session/session_view.hpp`) keeps a `RoundLedger`; `publish` copies its `ended()` into `SessionView::ended_rounds` (`shell/session_datums.hpp`, `std::shared_ptr<std::vector<EndedRound> const>`, never null). `EndedRound` (`unbound/state/ended_round.hpp`, target `//unbound/state:ended_round`): `id`, `weapon`, `muzzle`, `spawn_tick`, `end_position`, `end_tick`, `owner`, `owner_team`.
- `isBeamProjectile(ProjectileType)` is in `unbound/common/weapon/projectile_properties.hpp` (`//unbound/common:weapon`, already a dep of `//src/unbound/session:sound_feed`).
- Scene publishers: `client_session.cpp` (`collectSoundScene(withSnapshotLoopFields(...))`), `host_session.cpp` (`collectSoundScene(host.state(), ...)`), `local_session.cpp` (`collectSoundScene(rendered_world(), ...)`), `session_feed.cpp` (replay, `collectSoundScene(world, tape, now_ns)`); each thread has its `SessionViewBuilder` (`session_view`, or `view` in `session_feed.cpp`).

## Design

1. New leaf `src/unbound/render/beam_timing.hpp`, target `//src/unbound/render:beam_timing` (header only, no deps beyond `<cstdint>`): `k_beam_hold_ns` and `k_beam_fade_ns` move here unchanged, plus `beamFadeLevel(age_ns)`. `visuals.hpp` includes it and drops its own two constants; `beamTrailAlpha`'s body stays as it is (its float arithmetic unchanged, so the existing visuals tests stay green), now reading the moved constants. Rule `session -> render:beam_timing` in `scripts/dependency_rules.txt`, with a comment line ("the beam hum fades with the drawn beam").
2. `beamHumLoops(rounds, now)` in `session/sound_feed.hpp/.cpp`: one `k_beam_hum` source per round of `rounds` whose `weapon::projectile(weapon)` is a beam (`isBeamProjectile`) and whose age `toNanos(now) − toNanos(spawn_tick)` gives `beamFadeLevel > 0`, in `rounds` order: `source_id = id`, `owner`, `weapon`, `position = muzzle`, `path_end = end_position` (mm, as `SoundVec3`), `velocity` zero, `level = beamFadeLevel(age)`.
3. Each of the four publishers appends `beamHumLoops(*<its builder>.current().ended_rounds, <the scene world's tick>)` to the scene's `loops` before publishing (the replay's paused branch still clears all loops afterwards).

### Public API sketch

```cpp
// src/unbound/render/beam_timing.hpp
/// \brief How long a drawn beam holds full bright, then fades to nothing (ns).
inline constexpr std::int64_t k_beam_hold_ns = 1'300'000'000;
inline constexpr std::int64_t k_beam_fade_ns = 200'000'000;
/// \brief A beam's visibility `age_ns` after it was fired: 1 for age_ns <= k_beam_hold_ns
///   (negative ages included), then linear down to 0 at k_beam_hold_ns + k_beam_fade_ns, exactly 0
///   at and beyond. Pure.
[[nodiscard]] constexpr double beamFadeLevel(std::int64_t age_ns);

// src/unbound/session/sound_feed.hpp
/// \brief The beam hum sources of `rounds` at world tick `now`.
/// \detail One LoopSource per round whose weapon fires a beam (isBeamProjectile(
///   weapon::projectile(round.weapon))) and whose age, toNanos(now) - toNanos(round.spawn_tick),
///   has beamFadeLevel(age) > 0, in `rounds` order: kind k_beam_hum, source_id = round.id,
///   owner = round.owner, weapon = round.weapon, position = round.muzzle, path_end =
///   round.end_position (both mm), velocity zero, thrust_dir zero, level = beamFadeLevel(age).
///   Every other round contributes nothing. Pure.
[[nodiscard]] std::vector<LoopSource> beamHumLoops(std::span<EndedRound const> rounds,
                                                   TickPoint now);
```

### Blast radius

`visuals.hpp` (102 dependents; values and names unchanged, include added). `beam_timing.hpp` new leaf. `sound_feed.hpp` (`bazel query 'rdeps(//..., //src/unbound/session:sound_feed)'` 70). Files: `render/beam_timing.hpp` (new), `render/BUILD.bazel`, `render/visuals.hpp`, `scripts/dependency_rules.txt`, `session/BUILD.bazel` (`sound_feed` deps `//src/unbound/render:beam_timing`, `//unbound/state:ended_round`; each publisher's target if it lacks them), `session/sound_feed.hpp/.cpp`, `client_session.cpp`, `host_session.cpp`, `local_session.cpp`, `session_feed.cpp`. Two modules plus the rules file, 11 files, about 45 coder turns.

### Derived data

None (no wire, replay record or snapshot field; ended rounds already exist on every path, including replays).

## Acceptance criteria

- `beam_timing.hpp`, `beamHumLoops` and their Doxygen as sketched; `visuals.hpp` no longer defines the two constants; `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.
- Each of the four publishers appends `beamHumLoops` (reviewer reads the four call sites).
- `tools/run_tests.sh` passes.

## Test contract

- `beamFadeLevel`: −1 → 1; 0 → 1; hold → 1; hold + 1 → just below 1; hold + fade/2 → 0.5; hold + fade − 1 → just above 0; hold + fade → 0; beyond → 0; non-increasing on a sweep.
- `beamTrailAlpha` (existing tests unchanged) equals `trailHeadAlphaForProjectile(k_rail_slug) × beamFadeLevel(age)` within 1e−6 at the ages above (hum and drawn beam fade together).
- `beamHumLoops`: an empty span → empty; a railgun round at ages 0, hold, hold + fade/2 → one source with level 1, 1, 0.5 and every field mapped as the Doxygen says; at age hold + fade → nothing; a negative age (spawn after now) → level 1; a disc round at age 0 → nothing; two railgun rounds → two sources in input order.
Do not test: the publishers' wiring (the reviewer reads it; P-AUD-27 hears it).
Smoke: a `SessionViewBuilder` fed one world with a railgun round that ends, published; `beamHumLoops(*current().ended_rounds, tick + 1 s)` yields one source whose `position`/`path_end` are that round's muzzle and end.

## Playtest steps

Held for the main merge with P-AUD-22..26.
- P-AUD-27 Rail beam hum: headphones, default volumes, `./play --host`, testbed, `bots = 2`. (1) Fire the railgun at a wall 30 m away, standing still: after the violin stroke, a low bowed hum sounds as long as the beam is drawn and fades out with it. (2) Fire, then jet sideways away from the beam at full speed: the hum fades within about 15 m and is gone before the beam vanishes. (3) Stand 3 m beside a beam a bot fires past you: its hum comes from the beam's side. Wrong: a hum that outlasts the drawn beam, a hum heard from 30 m away, or no hum on your own beam. Over-corrected: the hum masks footsteps, shots or the hit sounds within 5 m.

## Sequencing

1. `render/beam_timing.hpp` + BUILD target; `visuals.hpp` uses it. `bazel build //src/unbound/render:visuals`.
2. Rule line; `sound_feed` BUILD deps; `beamHumLoops`. `bazel build //src/unbound/session:sound_feed`; `scripts/dependency-graph.sh --check`.
3. The four publishers. `bazel build //...`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function has `\brief` and a full contract; none has a real precondition.
- [x] Numbers: beam timing from `visuals.hpp` (moved, not changed); the rest from MS-5b.
- [x] Current state cited from `visuals.hpp`, `dependency_rules.txt`, `session_view.hpp`, `session_datums.hpp`, `ended_round.hpp`, the four publishers at `4aa4536fd`.
- [x] Blast radius counted (visuals 102, sound_feed 70); new code in a new leaf header.
- [x] New edge `session -> render:beam_timing` named and added in the plan.
- [x] Audio and presentation only; no sim, wire or replay change.
- [x] Open questions empty.
