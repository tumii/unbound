# PLAN-buckler-block-event: the sim reports buckler blocks (event and presentation stamp)

Status: ready
Pair: normal
Backlog source: docs/backlog/hold-buckler-balance.md ("Buckler follow up: Blocks still give no feedback (no flash, sound or hit marker).")
Concept sources: guidance/unbound - numbers - weapons.csv row "buckler,"no dmg, but absorbs frontal dmg at cost of energy""; guidance/unbound - hud.csv and gunplay.csv have no buckler row. No deviation or under-playtest file touches the buckler.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A block is invisible today. A hit the buckler absorbs whole raises no `DamageEvent` (by design: no hitpoints left the body). So neither the attacker's hit marker, nor any sound, nor any flash can know it happened. This plan is the first of three for block feedback (decided with the developer: an attacker marker and cue, a wielder cue and dome flash, and the dome flashing for every viewer, joiners included). Here the sim reports every block as its own `BucklerBlockEvent` and stamps the wielder's presentation, as the shield flash does. The two follow-up plans consume it (see "Out of scope / follow-ups"). On its own this plan changes nothing a player sees.

## Scope

- In:
  - `applyFrontalDamage` reports what the buckler absorbed and whether the hit dropped it (`FrontalDamage`);
  - the three emitters append one `BucklerBlockEvent` per damage instance with `absorbed > 0` (direct hits, blasts of rounds and mines, shockwave parts);
  - `WorldStepEvents::buckler_blocks`;
  - `PresentationSample::buckler_blocked`, `AgentPresentation::last_buckler_block` and their fold.
- Out: every consumer, which belongs to the follow-up plans. That covers hit markers, sounds, the dome flash, the wire, stats, the kill feed, the tutorial and `tools/scene_viewer` event lines.
- Out: making a blocked hit a `DamageEvent` with amount 0. Rejected: `rules/stats.cpp`, `rules/match_stats.cpp`, `tutorial/course.cpp`, `physics/flag_step.cpp`, `session/session_sounds.cpp` and `tools/scene_viewer/scene_runner.cpp` all walk `events.damage`, and each would need an audit.
- Out: any change to what the buckler blocks or costs.

## Current state

- `src/unbound/physics/buckler_block.hpp`/`.cpp`: `std::int32_t applyFrontalDamage(PlayerState&, std::int32_t damage, Vec3<double> const& toward_source_mm, TickPoint now)` returns the body hitpoints removed. Its Doxygen steps:
  1. `damage <= 0` or spawn-held: returns 0.
  2. Not blocking or not covered: returns `applyDamage`.
  3. Otherwise `b = bucklerBlock(damage, energy)`: energy loses `b.energy_spent`, and `rest = damage - b.absorbed`. When `rest > 0` or the energy is now 0, `deployed` becomes false. Returns `applyDamage(state, rest, now)`.

  `src/unbound/physics/buckler_block_test.cc` calls it 8 times and reads the `int`.
- Callers, each inside its `damageLands` gate:
  - `src/unbound/physics/projectile.cpp` (`resolveProjectileCollisions`, the direct hit: `removed = applyFrontalDamage(agent, direct_hit_damage, toward_shooter_mm, now)`, then a `DamageEvent` when `removed > 0 || flag_drop != k_none`);
  - `src/unbound/physics/explosion.cpp` (`applyExplosionForce`, the splash at `explosion.spawn_timestamp`, a `k_explosion` `DamageEvent` when `removed > 0`);
  - `src/unbound/physics/shockwave.cpp` (internal `pushAgents`, called from `applyShockwavePushes`, a `k_projectile` `DamageEvent` with `part.spawn.weapon` when `removed > 0`).
- Signatures (trailing defaulted pointers already exist):
  - `resolveProjectileCollisions(agents, now, projectiles, damage_out = nullptr, friendly_fire = false, attach_out = nullptr, flags = {})` (`projectile.hpp`);
  - `applyExplosionForce(explosion, peak_impulse, explosive_damage, source_owner, source_team, agents, projectiles, damage_out = nullptr, friendly_fire = false, deployables = nullptr, deployable_damage_out = nullptr)` (`explosion.hpp`);
  - `applyShockwavePushes(projectiles&, agents&, flags, rules, now, late_sweeps, shot_recoils, damage_out&, planted_out&)` (`shockwave.hpp`).

  Each is called once from `src/unbound/physics/world_step.cpp` (lines 554, 558, 634 for round blasts, 689 for mine blasts), in that order within a tick. `resolveMeleeHits` and `resolveSpeedLanceHits` run before them and never reach the buckler (melee bypasses it).
- `world_step.cpp` collects `local_damage` always. After the death pass it ORs `DamageEvent::shield_blocked` into each agent's `PresentationSample` and copies `source_yaw`. It pushes one sample per surviving agent into `events_out->presentation`, then moves `local_damage` into `events_out->damage`. The stepWorld Doxygen for this is in `src/unbound/physics/world_state.hpp` ("`events_out->presentation` receives one `PresentationSample` per agent ...").
- `unbound/state/events.hpp` `WorldStepEvents` holds:
  - `damage`, `deaths`, `fires`, `attaches`, `explosions`, `despawns`, `melee_swings`;
  - `deployable_damage`, `deployable_destroyed`, `flags`, `bounces`;
  - `actions`, `rejected_actions`, `presentation`, `flag_presentation`.

  No code merges two `WorldStepEvents` field by field (checked with `grep deployable_destroyed`).
- `unbound/state/agent_presentation.hpp`: `AgentPresentation` has `last_shield_block`, `last_dash_at` (optional ticks) and more. `PresentationSample` has `shield_blocked`, `dashed`, `damage_yaw`.
- `unbound/kinematics/presentation_fold.hpp` `foldPresentation` stamps `last_dash_at`/`last_shield_block` with `now` from the sample. It clears `last_shield_block` when `after.live.vitals.last_damage` is empty and `last_dash_at` when `after.live.vitals.spawn_hold_remaining_ns > 0`. `src/unbound/client/game_client.cpp` folds its predicted steps through `foldWorldPresentation`, so a joined client's own predicted blocks stamp automatically once this lands.
- Presentation is never serialized (header comment of `agent_presentation.hpp`).

## Design

- Modules: `state` (`events.hpp`, `agent_presentation.hpp`), `kinematics` (`presentation_fold.hpp`), `physics` (`buckler_block.*`, `projectile.*`, `explosion.*`, `shockwave.*`, `world_step.cpp`, `world_state.hpp` Doxygen). No new dependency edge: physics already reads both state headers, and kinematics reads `agent_presentation.hpp`.
- Event position: the wielder's `bucklerCentreMm` (`unbound/kinematics/buckler.hpp`, the capsule centre), rounded to whole mm, taken right after `applyFrontalDamage`. It is one anchor for every hit kind, and the follow-ups put the flash and the spatial cue there. A blast has no single impact point, so the direct hit's impact point is deliberately not used.
- `dropped` and `weapon` ride on the event although no follow-up strictly needs them yet. They let a later "buckler broke" cue or a weapon-specific sound read the event without editing `events.hpp` again (319 dependents).
- An event needs `absorbed > 0`. A blocking buckler with 1 energy left absorbs 0 and drops (`bucklerBlock`: `energy < k_buckler_energy_per_hitpoint` gives `{0, 0}`). That case raises no `BucklerBlockEvent`, only the `DamageEvent` for the full hit.
- `world_step.cpp`:
  - collect `std::vector<BucklerBlockEvent> local_blocks` always (like `local_damage`) and pass `&local_blocks` to all four emitter calls;
  - in the sample pass, `sample.buckler_blocked = true` when any `local_blocks` entry has `target_agent == sample.agent_id`;
  - move it into `events_out->buckler_blocks` beside `damage`.
  - An agent that died this tick gets no sample (existing rule), so no stamp.
- Fold: `last_buckler_block = now` when `sample->buckler_blocked`. Cleared when `after.live.vitals.spawn_hold_remaining_ns > 0`, as `last_dash_at` is. A full block never stamps `last_damage`, so the shield flash's clearing rule would not work here.
- Kernel and snapshot: events and presentation are not part of `WorldState`, and the event changes no state. `k_kernel_identity_hash` must stay as it is.

### Public API sketch

```cpp
// unbound/state/events.hpp

/// \brief A raised buckler absorbed hitpoints of one weapon damage instance this tick.
/// \detail Emitted once per damage instance whose `applyFrontalDamage` (physics/buckler_block.hpp)
///   result has `absorbed > 0`. The emitters are `resolveProjectileCollisions` (a direct hit),
///   `applyExplosionForce` (a blast's splash, of a round or a mine) and `applyShockwavePushes`
///   (a shockwave part's push). Melee never reaches the buckler and never raises one.
///   `source_owner` is credited as the same hit's `DamageEvent` would be: the round's owner, the
///   blast's `source_owner`, the part's owner. It equals `target_agent` for one's own splash.
///   `target_agent` is the wielder. `absorbed > 0` is the hitpoints the buckler took; the wielder
///   paid `absorbed * k_buckler_energy_per_hitpoint` energy for them (game/buckler.hpp).
///   `position` is the wielder's `bucklerCentreMm` (kinematics/buckler.hpp) rounded to whole mm,
///   at the hit. `weapon` is what the same hit's `DamageEvent::weapon` names: the round's weapon,
///   `Explosion::source_weapon`, or the part's weapon. `dropped` is true when this hit made the
///   buckler fall (the rest reached the body, or the pool reached 0).
///   A hit the buckler takes in part raises this event AND a `DamageEvent` for the hitpoints that
///   reached the body. A hit it takes whole raises this event alone, unless the hit also forces
///   a flag drop, which keeps its own zero-amount `DamageEvent`. A blocking buckler that absorbs
///   0 (pool below `k_buckler_energy_per_hitpoint`) raises none.
struct BucklerBlockEvent {
    std::uint64_t source_owner = 0;
    std::uint64_t target_agent = 0;
    std::int32_t absorbed = 0;
    Vec3Point<ExactLength> position;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    bool dropped = false;
};

struct WorldStepEvents {
    // ... existing fields ...
    /// \brief One BucklerBlockEvent per damage instance a raised buckler absorbed > 0 hitpoints
    ///   of, in stepWorld's damage order: direct hits (`resolveProjectileCollisions`), then
    ///   shockwave pushes (`applyShockwavePushes`), then round blasts, then mine blasts
    ///   (`applyExplosionForce`). Never read by stepWorld.
    std::vector<BucklerBlockEvent> buckler_blocks;
};
```

```cpp
// unbound/state/agent_presentation.hpp

struct AgentPresentation {
    // ... existing fields ...
    /// The tick of the latest buckler block (a `BucklerBlockEvent` on this agent); empty until
    /// the first, and cleared while the agent is spawn-held.
    std::optional<TickPoint> last_buckler_block;
};

struct PresentationSample {
    // ... existing fields ...
    /// The agent's raised buckler absorbed > 0 hitpoints this step (any `BucklerBlockEvent` with
    /// this `target_agent`).
    bool buckler_blocked = false;
};
```

`foldPresentation`'s `\detail`, added to the stamp list and the clear list: "sets `last_buckler_block = now` when `buckler_blocked`"; "`last_buckler_block` is cleared when `after.live.vitals.spawn_hold_remaining_ns > 0` (a respawned body does not show the previous life's block)". Without a sample it keeps `prev`'s.

```cpp
// src/unbound/physics/buckler_block.hpp

/// \brief What one damage instance did against a raised buckler and the body behind it.
struct FrontalDamage {
    std::int32_t removed = 0;   ///< hitpoints removed from the body (shield plus armour)
    std::int32_t absorbed = 0;  ///< hitpoints the buckler took, paid in energy
    bool dropped = false;       ///< this hit made the buckler fall (`deployed` became false)
};

/// \brief Applies one damage instance ... (existing brief, "Returns the hitpoints removed ..."
///   becomes "Returns the body hitpoints removed, the buckler's share and whether it fell").
/// \detail In order:
///   1. `damage <= 0` or spawn-held: `{0, 0, false}`, `state` untouched.
///   2. Not (`bucklerBlocking` and `bucklerCovers`): `{applyDamage(state, damage, now), 0,
///      false}`; energy and `deployed` untouched.
///   3. Otherwise, with `b = bucklerBlock(damage, state.live.vitals.energy)`: the energy loses
///      `b.energy_spent`, `rest = damage - b.absorbed`, `dropped = rest > 0 || energy now 0`
///      (and then `deployed` becomes false), result `{applyDamage(state, rest, now), b.absorbed,
///      dropped}`. So `absorbed == damage` and `removed == 0` while the pool covers the hit;
///      `absorbed == energy_before / k_buckler_energy_per_hitpoint` and `dropped` when it does
///      not.
///   (Remaining existing text unchanged.)
/// \pre `state.live.vitals.energy >= 0`.
FrontalDamage applyFrontalDamage(PlayerState& state, std::int32_t damage,
                                 Vec3<double> const& toward_source_mm, TickPoint now);
```

Emitters: each gains a trailing `std::vector<BucklerBlockEvent>* block_out = nullptr`. Each Doxygen gets one sentence: "`block_out` (optional) receives one `BucklerBlockEvent` (state/events.hpp) per hit whose `applyFrontalDamage` absorbed > 0, appended in the same order as its `DamageEvent`s; nullptr skips it. Never changes the agents." Signatures:

```cpp
void resolveProjectileCollisions(std::vector<PlayerState>* agents, TickPoint now,
                                 std::vector<ProjectileState>* projectiles,
                                 std::vector<DamageEvent>* damage_out = nullptr,
                                 bool friendly_fire = false,
                                 std::vector<AttachEvent>* attach_out = nullptr,
                                 std::span<FlagState const> flags = {},
                                 std::vector<BucklerBlockEvent>* block_out = nullptr);
void applyExplosionForce(..., std::vector<DeployableDamageEvent>* deployable_damage_out = nullptr,
                         std::vector<BucklerBlockEvent>* block_out = nullptr);
void applyShockwavePushes(..., std::vector<PlantedFlagPush>& planted_out,
                          std::vector<BucklerBlockEvent>* block_out = nullptr);
```

`world_state.hpp` stepWorld Doxygen, in the `events_out->presentation` paragraph: add "`buckler_blocked` = this tick's `events_out->buckler_blocks` hold one with that `target_agent`". Add a line: "`events_out->buckler_blocks` receives every emitter's `BucklerBlockEvent`s in the order `WorldStepEvents::buckler_blocks` states."

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `unbound/state/agent_presentation.hpp` | `//unbound/state:agent_presentation` | 528 |
| `unbound/state/events.hpp` | `//unbound/state:events` | 319 |
| `unbound/kinematics/presentation_fold.hpp` | `//unbound/kinematics:presentation_fold` | 118 |
| `src/unbound/physics/buckler_block.hpp`, `projectile.hpp`, `explosion.hpp`, `shockwave.hpp` | `//src/unbound/physics:sim` | 241 |
| `src/unbound/physics/world_state.hpp` (Doxygen) | `//src/unbound/physics:types` | 249 |

Of 1263 targets, `agent_presentation.hpp` rebuilds nearly half the tree. Step 1 therefore holds only the additive state edits (new struct, new fields, the fold), kept API-stable, so the physics steps after it rebuild only the physics subtree.

Size: 14 files:
- `events.hpp`, `agent_presentation.hpp`, `presentation_fold.hpp`;
- `buckler_block.hpp`, `buckler_block.cpp`, `buckler_block_test.cc` (mechanical `.removed`);
- `projectile.hpp`, `projectile.cpp`, `explosion.hpp`, `explosion.cpp`, `shockwave.hpp`, `shockwave.cpp`;
- `world_step.cpp`, `world_state.hpp`.

Three modules. Most of the edits are a parameter and a push. About 70 coder turns. That is slightly over the dozen files only because each emitter has a header and a source. They cannot be split without leaving an emitter that drops blocks.

### Derived data

- Kernel identity hash: unchanged (no state change; events and presentation are outside `WorldState`).
- Snapshot version, wire, replays: unchanged (`WorldStepEvents` and presentation are never serialized; the reliable stream is a follow-up).
- STATUS.md weapons bullet ("there is no block feedback yet"): the orchestrator adds that the sim reports blocks as `BucklerBlockEvent` and stamps `last_buckler_block`, and keeps "no block feedback yet" until the follow-ups land.

## Acceptance criteria

- `BucklerBlockEvent` and `WorldStepEvents::buckler_blocks` exist in `unbound/state/events.hpp` with the Doxygen above. `AgentPresentation::last_buckler_block` and `PresentationSample::buckler_blocked` exist in `agent_presentation.hpp`, and `foldPresentation` stamps and clears it as stated.
- `applyFrontalDamage` returns `FrontalDamage` with the three steps as documented. Every caller uses `.removed` where it used the int, and all existing `buckler_block_test` cases pass with `.removed`.
- For every suit as the wielder, a facing raised buckler past its setup:
  - a pistol direct hit gives exactly one `BucklerBlockEvent` (shooter, wielder, `absorbed > 0` equal to the energy the wielder lost divided by `k_buckler_energy_per_hitpoint`, `k_pistol`, `dropped` false) and no `DamageEvent` on the wielder;
  - a disc hit gives two in that tick: its direct hit's, then its contact blast's. Their `absorbed` sum equals the energy lost divided by `k_buckler_energy_per_hitpoint`. The contact blast lands in the same tick as the direct hit (`DamageEvent::midair` Doxygen);
  - the wielder's `PresentationSample::buckler_blocked` is true that tick, and folding the tick sets `last_buckler_block` to it.
- The same hit from behind, during the setup, with the buckler down, or on a teammate with friendly fire off gives no `BucklerBlockEvent`.
- A wielder whose pool covers only part of the hit gets one `BucklerBlockEvent` with `dropped` true and one `DamageEvent` with `amount > 0` in the same tick.
- An own disc blast at the feet while looking down gives a `BucklerBlockEvent` with `source_owner == target_agent`. A boom blaster part from the front gives one with `weapon == k_boom_blaster`.
- `kernel_identity_test` passes with `k_kernel_identity_hash` unedited.

## Test contract

`applyFrontalDamage` (retarget the existing 8 calls to `.removed`; then add):
- Classes:
  - `damage <= 0` → `{0, 0, false}`;
  - spawn-held → `{0, 0, false}`;
  - not blocking (buckler down, during setup) → `absorbed 0`, `dropped false`, `removed` as `applyDamage`;
  - not covered (from behind; `toward_source` shorter than 1 mm) → same as not blocking;
  - covered with energy above `damage * k_buckler_energy_per_hitpoint` → `absorbed == damage`, `removed == 0`, `dropped` false;
  - covered with energy exactly `damage * k_buckler_energy_per_hitpoint` → `absorbed == damage`, `dropped` true (pool now 0);
  - covered with less → `absorbed == energy_before / k_buckler_energy_per_hitpoint`, `dropped` true, `removed > 0` while the target has shield or armour;
  - covered with energy 1 (below `k_buckler_energy_per_hitpoint`) → `absorbed 0`, `dropped` true.
- Boundaries: energy at `damage * k - 1` and `damage * k`, with `k = k_buckler_energy_per_hitpoint`.

`foldPresentation`:
- a sample with `buckler_blocked` sets `last_buckler_block = now`;
- a later sample without it keeps it;
- no sample keeps it;
- `after` spawn-held clears it;
- the other fields behave as before.

`stepWorld` (the entry point), flat floor, two agents on opposite teams (reuse the setups of `buckler_block_smoke_test.cc`):
- Each emitter: a direct disc hit, a disc's splash, a mine blast, a boom blaster part. Facing and past the setup → one event each, with the fields as the Doxygen states (`position` equals `bucklerCentreMm(wielder)` rounded to mm at that tick; compare with the post-step wielder, which damage does not move).
- No event: from behind, during the setup (a hit within `k_buckler_setup` of the deploy), with friendly fire off on a teammate, or with a spawn-held target.
- Order: a disc's direct hit and its own contact blast in one tick → the direct hit's event first.
- Partial: both events, `dropped` true.
- Presentation: `events.presentation`'s sample for the wielder has `buckler_blocked` exactly on block ticks. A wielder killed in the tick has no sample.
- `events_out == nullptr`: the returned world equals the one with events (blocks never change the state).

Smoke scenario. B fires one pistol round at a raised, facing A after the setup (the setup of `APistolDirectHitFacingIsPaidInEnergyAndAwayReachesTheShield`). Expected:
- the impact tick's events hold one `BucklerBlockEvent` (B → A, `k_pistol`) and no `DamageEvent` on A;
- A's shield and armour are unchanged;
- A's folded presentation has `last_buckler_block` at that tick.

Do not test: absolute hitpoint or energy literals (derive them from `k_buckler_energy_per_hitpoint` and the observed energy drop), the 2 energy per hitpoint value, internal call order beyond the documented event order.

## Playtest steps

None. Nothing a player sees changes. The follow-up plans carry the playtests (they will extend P-WPN-69 and P-WPN-71).

## Sequencing

1. State, in a commit of its own:
   - `events.hpp` (`BucklerBlockEvent`, `WorldStepEvents::buckler_blocks`);
   - `agent_presentation.hpp` (the two fields);
   - `presentation_fold.hpp` (stamp and clear).

   Additive; the tree builds and every test passes unchanged.
2. `buckler_block.hpp`/`.cpp`: `FrontalDamage` and the new return. Update the three callers to `.removed` and `buckler_block_test.cc` to `.removed`. Behaviour unchanged.
3. The emitters' `block_out` parameter and the appends (`projectile.*`, `explosion.*`, `shockwave.*` with `pushAgents`). Defaults keep every caller compiling.
4. `world_step.cpp`: `local_blocks`, the four call sites, the samples, `events_out->buckler_blocks`. Then the `world_state.hpp` Doxygen. `tools/run_tests.sh` green.

Runs in parallel with PLAN-melee-toggle. Can run in parallel with PLAN-buckler-shot-drop (both in `physics`, disjoint files). If shot-drop lands first, this plan's merge is trivial.

## Out of scope / follow-ups

The next plans, in order. Each is to be planned once this one lands, from its API:
- **PLAN-buckler-block-feedback** (local and host play). Consumers of `WorldStepEvents::buckler_blocks` and `last_buckler_block`:
  - a dome flash: a pure alpha leaf like `render/shield_flash.hpp`, read by `render/entity_effects` `addBucklerDome`/`addBucklerViewDome` and the 2D half disc;
  - the attacker's block hit marker (the hit marker cross in the buckler's colour, from the session's hit datum to `renderer_api.hpp` `show_hit_marker`);
  - two cues in `audio/sound_cues` (a spatial block sound at `position` for every listener, and a feedback cue for the attacker), fed from `session/session_sounds`/`sound_feed`.
  - Modules: render, audio, session, app.
- **PLAN-buckler-block-net** (joiners):
  - a `NetEventKind::k_buckler_block` on the reliable game-event stream (`net/game_events.hpp`; carries owner = wielder, position, weapon), which the client folds into `last_buckler_block` and sounds;
  - `HitConfirmData` (`net/messages.hpp`, `k_hit_confirm`) gains `blocked`, so the attacker sees the blocked marker as a joiner.
  - STATUS: "Wire: no protocol version", so every peer must update together.
- A `tools/scene_viewer` event line `event buckler_block ...` (beside `scene_runner.cpp`'s damage lines) would help the follow-ups' art review. It belongs with the first follow-up.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here (event plumbing over the existing block rule).
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit (14 files, justified above).
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
