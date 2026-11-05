# PLAN-session-split-2-sounds: the session's sound and hit feedback helpers out of `session.cpp` into `session/session_sounds`

Status: ready
Pair: normal
Backlog source: docs/backlog/ZZZ-housekeeping.md, "arch pass: do same for session as was done for main". Series and developer decisions: PLAN-session-split-0-package.md "Series" (the table there was cut once more: PLAN-runway.md lists plans 0 to 8).
Concept sources: none (architecture only, no behaviour change).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

About 220 lines of `src/unbound/app/session.cpp` turn a tick's events into sounds and the hit marker:
- the predicted path's diffing producer `SoundDiffer`;
- the authoritative paths' event sounds, with a look-ahead explosion lead;
- mine cues;
- the hit-marker publish.

Most of it sits at namespace scope with no declaration in any header, so no test reaches it. This plan moves it into a new leaf `//src/unbound/session:session_sounds`, with one Doxygen contract per function. `session.cpp` shrinks by that block, and the five helpers that were unreachable become testable. Plan 2 of the session split (series in PLAN-runway.md: 0 to 8).

## Scope

- In:
  - New `src/unbound/session/session_sounds.{hpp,cpp}`, target `//src/unbound/session:session_sounds`. Moved from `session.cpp`, bodies unchanged:
    - `SoundDiffer`;
    - `heldInputForEgo`, `lookAheadExplosions`;
    - `k_mine_alert_double_beep_gap_ns`, `pushMineSoundCues`;
    - `isLocalConfirmedHit`, `pushAuthoritativeFeedback`, `publishHitConfirmation`, `produceAuthoritativeSounds`;
    - the constant `k_lookahead_ticks` (renamed, see Design).
  - Moved from `session.hpp`: `PredictedExplosion` and the declarations (with Doxygen) of `isLocalConfirmedHit`, `lookAheadExplosions`, `heldInputForEgo`.
  - `session.cpp` includes the new header.
  - `app:session` and `app:session_test` depend on the new target.
  - `session_test.cc` gains one include line.
  - Rules line `session -> physics`.
  - The `static_assert` of the Design.
- Out:
  - Any other part of `session.cpp`: `spawnRequestFor`, `worldHasAgent`, `duelSpawnState`, `identityColor`, `toAgentIdentity`, `scoresFromServer` stay (plans 3 and 7).
  - Any change to a moved function body beyond the one constant name and the one tick constant (Design).
  - `sound_feed` itself.
  - Behaviour changes.
  - The docs (orchestrator).

## Current state

At `main` bd27cd2 (sessions 0 and 1, the input-lead fix and step-split 1 to 3 merged).

- `src/unbound/app/session.cpp` (3584 lines). Its anonymous-namespace tuning block (l.84-123):
  - `k_tick_ns = 10'000'000` (l.87);
  - `k_lookahead_ticks = 3` (l.111), with the comment l.107-110 "How many ticks ahead the throwaway look-ahead sim runs to lead explosion sounds ...";
  - `k_lookahead_ticks` is used only at l.1225.
- The block that moves, l.1036-1249, all at `namespace unbound` scope, outside any anonymous namespace, none `static`:
  - l.1036-1089: the comment, then `class SoundDiffer` with `emit(projectiles, explosions, agents, origin, play_at_ns, epoch_ns, queue)` and `reset()`, both defined in the class. `emit` skips a projectile whose `projectileBody` is `k_flag` before remembering it. Every other projectile id is inserted into the seen-set before `ShotCueFilter::admits` is asked, so a non-admitted id is still remembered. The explosion key is `toNanos(e.spawn_timestamp) * 31 + toMillimeters(e.position.x)`. Both seen-sets are cleared when above 4096 entries, after the loops.
  - l.1091-1103 `heldInputForEgo`; l.1105-1120 `lookAheadExplosions` (calls `stepWorld`, `physics/world_state.hpp`, target `//src/unbound/physics:types`);
  - l.1122-1126: the double-beep comment and `constexpr std::int64_t k_mine_alert_double_beep_gap_ns = 120'000'000;`;
  - l.1127-1153 `pushMineSoundCues` (k_armed: one `k_mine_armed`; otherwise two `k_mine_alert`, the second at `play_at_ns + k_mine_alert_double_beep_gap_ns`);
  - l.1155-1158 `isLocalConfirmedHit`;
  - l.1160-1163: a `//` comment ("Scans this tick's damage events for one confirming the local player's own shot landed, and publishes it as the hit-marker timestamp ...") that describes `publishHitConfirmation` but sits above `pushAuthoritativeFeedback`'s Doxygen (l.1164-1170);
  - l.1171-1199 `pushAuthoritativeFeedback`; l.1201-1209 `publishHitConfirmation` (no doc);
  - l.1211-1217: the comment, then l.1218-1249 `produceAuthoritativeSounds`. It uses `k_lookahead_ticks` (l.1225) and `k_tick_ns` (l.1234: `.play_at_ns = now_ns + static_cast<std::int64_t>(pe.ticks_ahead) * k_tick_ns`).
- Callers, all in `session.cpp`:
  - `SoundDiffer` at l.1421 (local play) and l.2783 (client);
  - `publishHitConfirmation`/`pushAuthoritativeFeedback`/`pushMineSoundCues`/`produceAuthoritativeSounds` at l.1976-1993 (local) and l.2397-2403 (host);
  - `pushMineSoundCues` at l.2813 (client).
- `src/unbound/app/session.hpp` l.80-125 declares `isLocalConfirmedHit`, `PredictedExplosion`, `lookAheadExplosions`, `heldInputForEgo`, each with Doxygen. Its `<unordered_set>` include (l.9) serves `lookAheadExplosions` only.
- Names the moved code calls:
  - `src/unbound/session/sound_feed.hpp`: `ShotCueFilter`, `ownerVelocity`, `toSoundVec3`, `authoritativeHitSounds`, `hurtSoundEvent`, `flagCueFor`, `killSoundEvents`, `observeAgentPositions`, `authoritativeEventSounds`;
  - `net/game_events.hpp`: `damageTakenBy`;
  - `session/mine_sound_edges.hpp`: `MineSoundCueOut`, `MineSoundCue::{k_armed, k_alert}`;
  - `unbound/kinematics/projectile.hpp`: `projectileBody`;
  - `session/session_view.hpp`: `SessionViewBuilder::setHit`;
  - `unbound/game/match_event.hpp`: `MatchEventData`;
  - `audio/sound_queue.hpp`, `audio/sound_types.hpp`;
  - `unbound/state/world.hpp`: `k_ego_agent_id`.
- `k_physics_tick_ns` (`unbound/kinematics/tuning.hpp` l.23) is `constexpr`, `0.01 s` in ns, the same value as `k_tick_ns`.
- Tests in `src/unbound/app/session_test.cc`:
  - `LookAheadExplosionsTest` (4, l.146-191), `HeldInputForEgoTest` (3, l.193-252), `IsLocalConfirmedHitTest` (4, l.254-280);
  - helpers `freshAgent`, `makeFlatMap`, `worldWithImminentDisc` (l.103-145).
  - No test reaches the other five.
- `rdeps(//..., //src/unbound/app:session)` holds 6 targets (`main`, `server_main`, `session`, `session_test`, the two `dist` targets).
- Rules: the `session` block of `scripts/dependency_rules.txt` (l.488-500) has `audio`, `game`, `kinematics`, `net`, `profile`, `render:api`, `render:ended_round`, `replay`, `shell`, `state`, `sync`, `ui`, `world`, and no `physics`.
  - `physics` is below `session`: it reaches no session label, and assertions 11 and 15 do not name `session`.
- Issue 26-09-02-07 names `SoundDiffer` by name only; no issue file names a moved path.

## Design

- `src/unbound/session/session_sounds.hpp`/`.cpp`, target in `src/unbound/session/BUILD.bazel`:
  - `cc_library(name = "session_sounds", srcs = ["session_sounds.cpp"], hdrs = ["session_sounds.hpp"], visibility = ["//visibility:public"], deps = [...])`.
  - Its deps are exactly the targets its files include:
    - `:mine_sound_edges`, `:session_view`, `:sound_feed`;
    - `//src/unbound/audio:sound_queue`, `:sound_types`;
    - `//src/unbound/net:game_events`;
    - `//src/unbound/physics:types`;
    - `//src/unbound/world` (`GameMap`);
    - `//unbound/common:units`, `:vec3`, `:weapon`;
    - `//unbound/game:match_event`;
    - `//unbound/kinematics:projectile`, `:tuning`;
    - `//unbound/state:agent`, `:controls`, `:events`, `:projectile`, `:world`;
    - plus what the compiler or `unused_deps.py` adds.
  - BUILD comment: "# The session threads' per-tick sound and hit feedback: the predicted path's diffing producer, the authoritative paths' event sounds with the look-ahead explosion lead, mine cues and the hit-marker publish."
- **Header:** the declarations of the sketch, in the sketch's order, with its Doxygen. `SoundDiffer` is declared in the header with its two private seen-sets. `emit` and `reset` are defined in the .cpp with their bodies' text unchanged.
- **.cpp:** the moved definitions, in their `session.cpp` order, with bodies unchanged except two lines:
  - `k_lookahead_ticks` at the `lookAheadExplosions` call becomes `k_explosion_sound_lookahead_ticks`. The constant is public now and needs a name that says what it leads.
  - `k_tick_ns` in `produceAuthoritativeSounds`' `play_at_ns` becomes `k_physics_tick_ns`, which has the same value.
  - The `//` comments inside function bodies stay.
  - The `//` comments above each moved definition (l.1036-1045, 1122-1125, 1160-1163, 1211-1217) are not copied: their content is in the header Doxygen.
- **`session.cpp`:**
  - Delete l.1036-1249 and the `k_lookahead_ticks` definition with its comment (l.107-111).
  - Add `#include "src/unbound/session/session_sounds.hpp"`.
  - After `constexpr std::int64_t k_tick_ns = 10'000'000;` add `static_assert(k_tick_ns == k_physics_tick_ns);`. It states the equality the two substitutions rely on.
  - No other line changes.
- **`session.hpp`:** delete l.80-125 (the four declarations and their Doxygen; they move to the new header). Delete includes only `session.hpp` itself no longer uses (`<unordered_set>`, and others clang-tidy names).
- **BUILD and rules:**
  - `app/BUILD.bazel`: `:session` and `:session_test` gain `//src/unbound/session:session_sounds`. Drop deps that `unused_deps.py --check` then reports unused.
  - `src/unbound/app/session_test.cc`: one added line, `#include "src/unbound/session/session_sounds.hpp"`, so its existing suites compile until the tester moves them.
  - `scripts/dependency_rules.txt`, in the `session` block: `session -> physics`.

### Public API sketch

```cpp
// src/unbound/session/session_sounds.hpp
// The session threads' per-tick sound and hit feedback: what a tick's world and events sound
// like, and when the local player's own shot is confirmed.

/// \brief How many ticks the look-ahead explosion lead steps a copy of the world
///   (produceAuthoritativeSounds): about 30 ms of audio lead at 100 Hz. Kept short, only far
///   enough to cover the sound thread's own latency, since the further it reaches the more often
///   held-input drift mispredicts.
inline constexpr int k_explosion_sound_lookahead_ticks = 3;

/// \brief The gap between the two beeps of a mine's alert cue (pushMineSoundCues).
inline constexpr std::int64_t k_mine_alert_double_beep_gap_ns = 120'000'000;

/// \brief The predicted path's sound producer: sounds every projectile and explosion it has not
///   seen before, so a world it is shown again (a reconciliation replays stepWorld many times)
///   sounds nothing twice.
/// \detail Authoritative paths, which step each tick once, use produceAuthoritativeSounds
///   instead. A fresh SoundDiffer has seen nothing.
class SoundDiffer {
   public:
    /// \brief Pushes to `queue`, in order:
    ///   - for each projectile of `projectiles` not seen before and not a flag
    ///     (`projectileBody(p) == k_flag` never sounds and is not remembered), a k_fire
    ///     SoundEvent when a ShotCueFilter fresh for this call admits (weapon, owner, spawn
    ///     tick);
    ///   - then for each explosion of `explosions` not seen before, a k_explosion SoundEvent.
    ///   Each with `origin`, `play_at_ns` and tape epoch `epoch_ns`.
    /// \pre queue is non-null.
    /// \detail A fire carries the projectile's weapon, its owner as source_id, its position
    ///   (toSoundVec3) and the owner's velocity from `agents` (ownerVelocity). An explosion
    ///   carries its source weapon and position and no source_id.
    ///   A projectile is "seen" by its id once offered, whether or not the filter admitted it.
    ///   An explosion is seen by the key `toNanos(spawn_timestamp) * 31 + x in mm`, so two
    ///   explosions with the same spawn time and x sound once.
    ///   After the call, a seen-set holding more than 4096 entries is cleared.
    void emit(std::vector<ProjectileState> const& projectiles,
              std::vector<Explosion> const& explosions, std::vector<PlayerState> const& agents,
              SoundOrigin origin, std::int64_t play_at_ns, std::int64_t epoch_ns,
              SoundQueue* queue);
    /// \brief Forgets every projectile and explosion seen (a world reset: respawn or rejoin).
    void reset();

   private:
    std::unordered_set<std::uint64_t> m_seen_projectiles;
    std::unordered_set<std::int64_t> m_seen_explosions;
};

/// (moved from app/session.hpp with its Doxygen unchanged)
bool isLocalConfirmedHit(DamageEvent const& event, std::uint64_t local_agent_id);

/// (moved from app/session.hpp with its Doxygen unchanged)
struct PredictedExplosion { /* ... */ };

/// (moved from app/session.hpp with its Doxygen, plus this line:)
/// \pre already_scheduled is non-null.
std::vector<PredictedExplosion> lookAheadExplosions(
    WorldState world, WorldInput const& held_input, GameMap const& map, int lookahead_ticks,
    std::unordered_set<std::uint64_t>* already_scheduled);

/// (moved from app/session.hpp with its Doxygen unchanged)
[[nodiscard]] WorldInput heldInputForEgo(std::span<PlayerState const> agents,
                                         std::uint64_t ego_agent_id,
                                         PlayerInputState const& ego_input);

/// \brief Pushes the sounds of `cues`, in order, each at its mine's position (toSoundVec3),
///   weapon k_none, with `origin` and tape epoch `epoch_ns`. A k_armed cue is one k_mine_armed
///   event at `play_at_ns`. A k_alert cue is two k_mine_alert events, at `play_at_ns` and at
///   `play_at_ns + k_mine_alert_double_beep_gap_ns`.
/// \pre queue is non-null.
/// \detail The one place a mine cue's event shape lives: the local and host paths call it once
///   per tick, a joined client once per applied snapshot.
void pushMineSoundCues(std::vector<MineSoundCueOut> const& cues, SoundOrigin origin,
                       std::int64_t play_at_ns, std::int64_t epoch_ns, SoundQueue* queue);

/// (moved from session.cpp l.1164-1170 with its Doxygen unchanged)
/// \brief The authoritative paths' feedback and announcer cues of one tick, pushed to `queue`:
///   ...
/// \pre last_positions and queue are non-null.
void pushAuthoritativeFeedback(WorldStepEvents const& events, WorldState const& world,
                               std::vector<MatchEventData> const& match_events, std::int64_t now_ns,
                               std::int64_t epoch_ns,
                               std::map<std::uint64_t, SoundVec3>* last_positions,
                               SoundQueue* queue);

/// \brief Publishes the hit marker when this tick confirms the local player's own shot: at the
///   first DamageEvent of `events.damage` for which isLocalConfirmedHit(event, local_agent_id)
///   holds, one `session_view->setHit(HitConfirmation{true, now_ns})`. With no such event,
///   nothing is called (the builder keeps its last HitConfirmation, which the render thread
///   ages out by its time).
/// \pre session_view is non-null.
void publishHitConfirmation(WorldStepEvents const& events, std::uint64_t local_agent_id,
                            std::int64_t now_ns, SessionViewBuilder* session_view);

/// \brief The authoritative paths' (local play without a simulated ping, the listen host)
///   sounds of one tick, pushed to `queue` in three parts, in this order:
///   1. The look-ahead lead: for each PredictedExplosion of `lookAheadExplosions(world,
///      heldInputForEgo(world.agents, k_ego_agent_id, held_ego_input), map,
///      k_explosion_sound_lookahead_ticks, scheduled_explosions)`, one k_explosion, origin
///      k_local, its weapon and position, `play_at_ns = now_ns + ticks_ahead *
///      k_physics_tick_ns`, tape epoch `epoch_ns`.
///   2. Every SoundEvent of `authoritativeEventSounds(events, world.agents, now_ns, epoch_ns,
///      scheduled_explosions)`, in its order. That erases and skips an explosion the lead
///      already queued.
///   3. Every id of `scheduled_explosions` that is not the id of a projectile in
///      `world.projectiles` is erased.
/// \pre scheduled_explosions and queue are non-null.
/// \detail `world` is the state after the tick that produced `events`. The ego's input is
///   matched by k_ego_agent_id, not by position (heldInputForEgo). A led explosion whose
///   projectile is later deflected and never detonates still plays: an accepted, rare,
///   mistimed sound, never a sim effect. Step 3 is what clears such a projectile's id once it is
///   gone.
void produceAuthoritativeSounds(WorldState const& world, WorldStepEvents const& events,
                                PlayerInputState const& held_ego_input, GameMap const& map,
                                std::int64_t now_ns, std::int64_t epoch_ns,
                                std::unordered_set<std::uint64_t>* scheduled_explosions,
                                SoundQueue* queue);
```

### Blast radius

| Changed header | Target | rdeps |
|---|---|---|
| `session/session_sounds.hpp` (new) | `//src/unbound/session:session_sounds` | `app:session` (6 rdeps) + the new test |
| `app/session.hpp` (declarations removed) | `//src/unbound/app:session` | 6 |

- Size: 7 files: `session_sounds.hpp`/`.cpp` (new), `session/BUILD.bazel`, `app/session.cpp`, `app/session.hpp`, `app/BUILD.bazel`, `app/session_test.cc` (one include line), and `scripts/dependency_rules.txt`, one line. Modules: `session`, `app`.
- About 25 to 40 coder turns; the new Doxygen is the careful part.

### Derived data

None (no format, version or kernel hash change).

### Docs (orchestrator, on landing)

MAP.md `### session`: add `session_sounds.hpp` (`SoundDiffer`, `lookAheadExplosions`, `produceAuthoritativeSounds`, `pushAuthoritativeFeedback`, `pushMineSoundCues`, `publishHitConfirmation`: a tick's sounds and hit marker).

## Acceptance criteria

- `src/unbound/session/session_sounds.hpp` declares the names of the sketch with its Doxygen. Every function has a `\brief`, and the four with pointer parameters have their `\pre`.
- `grep -n 'class SoundDiffer\|lookAheadExplosions(\|heldInputForEgo(\|isLocalConfirmedHit(\|pushMineSoundCues(\|pushAuthoritativeFeedback(\|publishHitConfirmation(\|produceAuthoritativeSounds(\|k_lookahead_ticks\|k_mine_alert_double_beep_gap_ns' src/unbound/app/session.cpp` shows only call sites, no definition. Same check for `src/unbound/app/session.hpp`, which shows nothing.
- `session.cpp` contains `static_assert(k_tick_ns == k_physics_tick_ns);`.
- Each moved function body differs from its `session.cpp` original only in `k_lookahead_ticks` becoming `k_explosion_sound_lookahead_ticks` and `k_tick_ns` becoming `k_physics_tick_ns`. The reviewer compares with `git show main:src/unbound/app/session.cpp`.
- `scripts/dependency_rules.txt` has `session -> physics`.
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.
- In the coder's commits, `session_test.cc` changes by exactly the one include line.

## Test contract

New file `src/unbound/session/session_sounds_test.cc`, `cc_test(name = "session_sounds_test")` in `src/unbound/session/BUILD.bazel`.
- It links `//src/unbound/physics:sim` for `stepWorld`. Add the matching allowlist line to `scripts/unused_deps_allow.txt`, in the existing `link:` pattern.
- It must not depend on `//src/unbound/app:*` (assertion 20).

- **Moved suites.** `LookAheadExplosionsTest`, `HeldInputForEgoTest` and `IsLocalConfirmedHitTest` move out of `src/unbound/app/session_test.cc` with their bodies unchanged. Copy the helpers they need (`freshAgent`, `makeFlatMap`, `worldWithImminentDisc`); delete them from `session_test.cc` only if no remaining suite uses them. Drop the include line the coder added to `session_test.cc` once nothing there needs it.
- **`SoundDiffer::emit`:**
  - Classes: a new projectile sounds one k_fire with `origin`, `play_at_ns`, epoch, weapon and source_id.
  - The same projectile offered again (same id) sounds nothing.
  - A flag projectile sounds nothing, on every offer.
  - A new explosion sounds one k_explosion; the same explosion again sounds nothing.
  - Two explosions with the same spawn time and x position sound once.
  - Two projectiles of a shockwave weapon (a weapon with a `weapon::Shockwave` row, found from the table, not by name) with the same owner and spawn tick in one call give one fire. The second, offered again in a later call, still sounds nothing.
  - Event order: every fire before every explosion.
  - `reset()` makes a seen projectile and a seen explosion sound again.
  - Do not test the 4096 bound or the explosion key's formula.
- **`pushMineSoundCues`:**
  - An armed cue gives one k_mine_armed at `play_at_ns`.
  - An alert cue gives two k_mine_alert events, the second's `play_at_ns` minus the first's equal to `k_mine_alert_double_beep_gap_ns`.
  - Several cues: events in cue order.
  - Empty cues: nothing pushed.
  - Position is the cue's (toSoundVec3); origin and epoch are passed through.
- **`publishHitConfirmation`:**
  - No damage events: the builder's published HitConfirmation stays as it was.
  - Only self-damage or another source's damage: unchanged.
  - One confirming event: `{true, now_ns}` is published.
  - Read the result through the builder's public publish path, as `session_view_test` does.
- **`produceAuthoritativeSounds`:**
  - Nothing aloft and no events: nothing pushed, `scheduled_explosions` unchanged.
  - A disc that detonates within `k_explosion_sound_lookahead_ticks` ticks (build it as `worldWithImminentDisc` does): one k_explosion, origin k_local. Its `play_at_ns − now_ns` is a positive whole multiple of `k_physics_tick_ns`, at most `k_explosion_sound_lookahead_ticks` ticks. Its id is now in `scheduled_explosions`.
  - The same call repeated on the same world: no second lead for that id.
  - An id in `scheduled_explosions` with no matching projectile in `world.projectiles` and no event is erased.
  - A fire event in `events` gives the k_fire that `authoritativeEventSounds` documents, after any lead.
- **`pushAuthoritativeFeedback`:**
  - A match event that `flagCueFor` maps to a cue pushes that cue at `now_ns`.
  - After the call, `last_positions` holds every agent of `world` at its position.
  - Smoke only; the parts are `sound_feed`'s own tested functions.
- **Smoke:** one authoritative tick on a flat map, using the same calls as the host loop.
  - A GameServer with an ego that fires one disc at the ground, through whichever public GameServer input path the existing server tests use to fire; fire is pressed for one tick only.
  - Over the ticks until it detonates: `produceAuthoritativeSounds` with the server's world and events, and `pushAuthoritativeFeedback`.
  - Assert exactly one k_explosion for that disc across all ticks (the lead and the event never both sound it), and one k_fire.
- Do not test:
  - the values of `k_explosion_sound_lookahead_ticks` or `k_mine_alert_double_beep_gap_ns`;
  - the seen-set bound;
  - the explosion key formula;
  - the order of sounds within `authoritativeEventSounds` (its own test covers it).

## Playtest steps

None (no behaviour change).

## Sequencing

Each step builds and passes `tools/run_tests.sh` and `scripts/dependency-graph.sh --check`.

1. **New leaf.**
   - Add `session_sounds.hpp`/`.cpp` and the target, with the moved code.
   - In `session.cpp`: delete the moved block and `k_lookahead_ticks`, include the new header, and add the `static_assert`.
   - In `session.hpp`: delete the four declarations.
   - Add the `app:session`/`app:session_test` deps and the `session_test.cc` include line.
   - Add the rules line.
2. **Includes and deps tidy.** Drop the includes `session.hpp` and `session.cpp` no longer use, and the `app:session` deps `unused_deps.py --check` names.

Parallel runs:
- Runs alongside the step-split series (`physics/` only; this plan adds no physics file).
- Must not run alongside another session-split plan or any plan that edits `session.cpp` l.1036-1249 or the tuning block.

## Out of scope / follow-ups

- Plans 3 to 8 (PLAN-runway.md).
- Plan 3 (world and commands) finds `spawnRequestFor`, `worldHasAgent` and `duelSpawnState` next to where this block was. They belong with the client and promotion code (plans 7 and 8), not with plan 3's bot spawning; plan 3 should leave them.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (`emit`, `pushMineSoundCues`, `publishHitConfirmation`, `produceAuthoritativeSounds`, `lookAheadExplosions` (added), `pushAuthoritativeFeedback` (existing).)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers. (The sketch's sentences were read against the bodies at l.1046-1249: insertion before `admits`, flag skip before insertion, cleanup after the loops, lead before events before prune.)
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (None of the first kind.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle. (`session -> physics`; `physics` reaches nothing in `session`.)
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold. (`lookAheadExplosions` steps a copy; nothing authoritative changes.)
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
