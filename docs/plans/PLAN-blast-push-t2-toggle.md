# PLAN-blast-push-t2-toggle: dev toggle between today's agent blast push and the Tribes 2 rule (branch only)

Status: on branch blast-push-t2 (gate green, not merged); waiting for P-WPN-100/101 and the developer's rule decision
Pair: normal
Backlog source: docs/issues/nit-26-12-08-13-agent-blast-falloff-at-feet.md (no backlog draft; developer decision: a playtest branch with a dev config toggle)
Concept sources: guidance/unbound - numbers - weapons.csv row 6 "... Explosive damage falloff linear or invers quadratic in radius." (the falloff shape is unchanged; only where it is measured differs). guidance/deviation-armor-damage-reduction.md counts full splashes (falloff 1); a burst at the feet keeps falloff 1 under both rules.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

**Branch only.** The orchestrator runs coder, tester and reviewer and the merge gate as usual on branch `blast-push-t2`. It does **not** merge into `main`, and it leaves the branch and its build for the developer. The toggle is a process-wide flag, which breaks GUIDELINES "stepWorld is pure" (the rule is not in state, input or map), and that is why it stays off `main`. When the developer decides, the chosen rule comes to `main` in a later plan, either as the only rule or as a session rule. Issue 26-12-08-13 stays open: its file and its `\todo` link stay.

## Goal

The developer can play today's agent blast push and the Tribes 2 push side by side and decide issue 13 on feel, by flipping one config key and restarting `./play`.
Tribes 2 rule: falloff at the nearest point of the agent's capsule, push toward the capsule centre. Today: falloff and direction both from the feet.

## Scope

- In:
  - `BlastPushRule` {`k_feet`, `k_tribes2`} as a process-wide setting (new leaf target `//src/unbound/physics:blast_push_rule`).
  - `agentBlastDistanceMm` (capsule surface distance).
  - `applyExplosionForce` agent pass branches on the rule.
  - Config key `dev_blast_push_t2` (game domain, default `false`), applied once in `main.cpp` right after the config is loaded. That covers every mode `./play` runs: local, `--host`, `--connect`, `--serve`.
- Out:
  - Projectiles, flags, deployables, ropes: unchanged under both rules.
  - Tools (`route_search`, `scene_replay`, `course_dims`, tests) never set the rule, so they run `k_feet`.
  - No wire, snapshot, rules or replay field: a replay records no rule.
  - No HUD indicator.
  - The tutorial catch (pillar B's stopper and tube), which the developer finds too low even today: not touched here (see follow-ups).

## Current state

- `applyExplosionForce` agent pass (src/unbound/physics/explosion.cpp:87-96):
  - `open_falloff = explosionFalloff(explosion, toVec3d(agent.live.body.position))`, measured at the feet.
  - `coverage = blastCoverage(*cover_map, coverCentre(explosion), agentCoverColumn(agent))` when `cover_map` is set and `open_falloff > 0`, else 1.
  - `delta = explosionVelocityDelta(explosion, peak_impulse, agent_position, agent_mass, coverage)`: along `unit(feet - centre)`, `+z` within 1e-6 mm.
  - Then `falloff = open_falloff * coverage` drives damage and the shock overcharge.
  - Its Doxygen (explosion.hpp:30-31) says f is measured "to `AgentLive::body.position` (the feet point)".
- `agentCoverColumn` (src/unbound/physics/explosion_cover.hpp): bottom = feet + (0,0,r), top = feet + (0,0,h−r), half_width = r. `bucklerCentreMm(agent)` (unbound/kinematics/buckler.hpp:46) is the capsule centre, feet + h/2.
- Suit capsules (unbound/common/suit/suits.hpp): light r 300 / h 1800 / 100 kg, medium 500 / 2000 / 300 kg, heavy 700 / 2200 / 700 kg.
- Config:
  - `GameConfig` in src/unbound/config/game_config.hpp (target `//src/unbound/config:config`).
  - One descriptor row per key in src/unbound/config/game_config_fields.cpp (for example `{"third_1_enabled", ConfigSection::k_game, BoolField{&GameConfig::third_1_enabled}}`, :474). `FieldDescriptor::help` holds tooltip text.
  - `default_config_files_test` requires every key exactly once in its domain's `configs/default.<domain>.cfg`; `k_game` keys live in `configs/default.game.cfg`.
  - `main.cpp` loads the config at src/unbound/app/main.cpp:531 (`loadGameConfigFromDomains`), before every mode dispatch; the binary is `//src/unbound/app:main`.
- Probe `generated/probe/blast-cover-rest-1/` (BASE fed58c974acd), the Tribes 2 rule as below, disc S (radius 4500 mm):

  | suit | ground burst at | today Δv, elevation | Tribes 2 Δv, elevation |
  |---|---|---|---|
  | light | 1 m beside | 40.0 m/s, ~0° | 40.0 m/s, 41.9° |
  | light | 0.3 m beside | 40.0 m/s, ~0° | 40.0 m/s, 71.5° |
  | light | 3 m beside | 26.7 m/s | 31.7 m/s, 16.7° |
  | heavy | 5 m beside | 0 | 0.4 m/s, 12.4° |

  Sanity: a burst 2 mm below the feet gave the full impulse straight up under both rules (40000 / 13333 / 5714 mm/s), matching `peak_impulse / mass`.
  - With the rule hard-wired to Tribes 2, these failed: `tutorial_map_test`, `director_test`, `scene_replay_route_smoke_test` (manual), 7 `explosion_test`, 2 `physics_world_test`, `buckler_block_smoke_test` and `kernel_identity_test`.
  - With the default `k_feet` none of them sees a change, so the branch stays green.

## Design

Modules: `physics` (new leaf target plus the explosion change), `config` (one key), `app` (one call). New edges: `//src/unbound/physics:sim` → `:blast_push_rule`, and `//src/unbound/app:main` → `//src/unbound/physics:blast_push_rule`. Both are allowed (`app -> *`; within physics).

### The rule

With c the blast centre (mm), R = `explosionRadius(explosion)`:
- `k_feet`: exactly today's code path, byte for byte (same calls, same order).
- `k_tribes2`:
  - f_open = `explosionFalloffAt(R, agentBlastDistanceMm(agent, c) * mm)`.
  - coverage as today, but only when f_open > 0, with the same `agentCoverColumn`.
  - direction = `unit(bucklerCentreMm(agent) − c)`, or `+z` when that distance is ≤ 1e-6 mm.
  - delta = f_open · coverage · `peak_impulse / mass` along direction (zero when the product is 0), rounded per component to whole mm/s on the write as today.
  - Damage, shock and overcharge use f = f_open · coverage, exactly where today's code uses its f.
  - Events, buckler vectors and the damage yaw: unchanged.
  - This is the probe's code (`probe.patch`, explosion.cpp block), with the distance moved into `agentBlastDistanceMm`.

The feet point lies on the capsule surface, so `agentBlastDistanceMm ≤ |c − feet|`. f under `k_tribes2` is therefore ≥ f under `k_feet` for every centre, and equal for a centre straight below the feet.

The flag is a `std::atomic<BlastPushRule>` with relaxed loads. `main.cpp` writes it once before any session thread starts, and the sim thread reads it per agent per blast.

### Public API sketch

New `src/unbound/physics/blast_push_rule.hpp` (target `//src/unbound/physics:blast_push_rule`, srcs `blast_push_rule.cpp`, no first-party deps):

```cpp
/// \brief Which rule applyExplosionForce uses for an agent's blast falloff and push direction.
enum class BlastPushRule : std::uint8_t {
    k_feet,     ///< falloff and direction measured at the feet (live.body.position)
    k_tribes2,  ///< falloff at the capsule surface (agentBlastDistanceMm), push toward the
                ///< capsule centre (bucklerCentreMm)
};

/// \brief Sets the process-wide agent blast push rule. A development toggle: the rule is not part
///   of the world state, so every process of one match must set the same value.
/// \detail Thread-safe (atomic). Meant to be called once at startup, before any session runs;
///   a change while a session runs takes effect at the next blast. Default before any call:
///   k_feet.
void setBlastPushRule(BlastPushRule rule);

/// \brief The process-wide agent blast push rule last set by setBlastPushRule (k_feet before any
///   call). Thread-safe.
[[nodiscard]] BlastPushRule blastPushRule();
```

`src/unbound/physics/explosion_cover.hpp`:

```cpp
/// \brief The distance (mm) from `centre_mm` to the surface of `agent`'s upright capsule; 0 when
///   `centre_mm` lies on or inside it.
/// \pre Every coordinate of `centre_mm` finite.
/// \detail With col = agentCoverColumn(agent) and q = (col.bottom_mm.x, col.bottom_mm.y,
///   clamp(centre.z, col.bottom_mm.z, col.top_mm.z)), the nearest point of the capsule axis,
///   the result is max(0, |centre − q| − col.half_width_mm). So:
///   - beside the body between the axis ends: horizontal distance to the axis minus r;
///   - below the bottom or above the top axis end: distance to that end minus r; straight below
///     the feet, the distance to the feet;
///   - never more than the distance to the feet (live.body.position), which lies on the surface.
///   Translation invariant (agent and centre moved together). Pure.
[[nodiscard]] double agentBlastDistanceMm(PlayerState const& agent, Vec3<double> const& centre_mm);
```

`src/unbound/physics/explosion.hpp`, `applyExplosionForce` (signature unchanged). The Agents paragraph's first sentence becomes:

```cpp
/// \detail Agents (`agents`, every dynamic capsule): the rule is blastPushRule()
///   (physics/blast_push_rule.hpp).
///   - k_feet: f is measured from `explosion.position` to `AgentLive::body.position` (the feet
///     point), and the push runs along the unit vector from the centre to the feet.
///   - k_tribes2: f = explosionFalloffAt(explosionRadius(explosion),
///     agentBlastDistanceMm(agent, explosion.position)) (physics/explosion_cover.hpp), the falloff
///     at the capsule surface (1 on or inside the capsule), and the push runs along the unit
///     vector from the centre to bucklerCentreMm(agent): a burst below the capsule centre pushes
///     up, one level with it horizontally, one above it down. f is never smaller than k_feet's.
///   Either way `+z` when centre and target point coincide within 1e-6 mm, and the velocity
///   changes by `f·peak_impulse / suit mass` along that direction, rounded to mm/s. [the rest of
///   the paragraph -- damage, shock, events, buckler -- unchanged, "f" meaning the rule's f]
```

The Cover paragraph's agent bullet reads "f (the rule's falloff) * c". The `\todo ISSUE 26-12-08-13` line stays.

`src/unbound/config/game_config.hpp`, next to the other game-domain keys:

```cpp
    // Development toggle: true plays agent blast pushes by the Tribes 2 rule (falloff at the
    // capsule surface, push toward the capsule centre), false by the feet rule. Read once at
    // startup (restart to apply); every process of one match (host and joiners) must set the
    // same value, or joiners mispredict blasts until the server corrects them.
    bool dev_blast_push_t2 = false;
```

In `game_config_fields.cpp`:
- descriptor row `{"dev_blast_push_t2", ConfigSection::k_game, BoolField{&GameConfig::dev_blast_push_t2}},` after the `third_*` rows;
- add `"dev_blast_push_t2"` to `k_advanced_keys`, and add it to the advanced-key list in the `FieldDescriptor::advanced` comment in `game_config_fields.hpp`;
- add `{"dev_blast_push_t2", "Development: agent blast push by the Tribes 2 rule. Restart to apply."}` to `k_field_help` and raise its array size by one.

`configs/default.game.cfg` gains `dev_blast_push_t2 = false` at the matching place.

`src/unbound/app/main.cpp`, directly after the config warnings loop (:532-534): `unbound::setBlastPushRule(config.dev_blast_push_t2 ? unbound::BlastPushRule::k_tribes2 : unbound::BlastPushRule::k_feet);` plus the dep `//src/unbound/physics:blast_push_rule` on `//src/unbound/app:main`.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `physics/blast_push_rule.hpp` (new) | `//src/unbound/physics:blast_push_rule` | new; after the plan, the same set as `:sim` |
| `physics/explosion_cover.hpp` | `//src/unbound/physics:explosion_cover` | 354 |
| `physics/explosion.hpp` | `//src/unbound/physics:sim` | 353 |
| `config/game_config.hpp` | `//src/unbound/config:config` | 118 |

Header edits are steps 1 and 3, kept apart so a step-1 failure doesn't cost the config rebuild.
Size: 13 small files (2 new, `explosion_cover.hpp/.cpp`, `explosion.hpp/.cpp`, physics `BUILD.bazel`, `game_config.hpp`, `game_config_fields.hpp` (one comment) and `.cpp`, `configs/default.game.cfg`, `main.cpp`, app `BUILD.bazel`); just over the dozen, accepted because four of them are one-line edits; three modules, each touched lightly (one key and one call outside physics); about 40–60 coder turns.

### Derived data

- With the default `k_feet`, nothing changes: kernel hash, tutorial, routes, snapshot version and existing tests stay as they are. `kernel_identity_test` must pass unchanged, which proves the default path is byte-identical.
- Under `k_tribes2`, the tutorial pillar-B and disc-jump tests and the raindance route would fail (probe above). They run with the default, so they are not updated.

## Acceptance criteria

1. With no config change, `tools/run_tests.sh` passes with `kernel_identity_test`'s constant unchanged and no existing test edited for behaviour.
2. `blastPushRule()` returns `k_feet` before any `setBlastPushRule` call, and the last value set after one.
3. `agentBlastDistanceMm` matches its Doxygen for all three suits.
4. Under `k_tribes2`, for every suit:
   - a burst 2 mm below the feet gives the full `peak_impulse / mass` straight up;
   - a burst level with the capsule centre pushes with z component 0;
   - a burst above the capsule centre pushes with z < 0;
   - a burst at head height beside the body at horizontal distance in (R/2 + r, R) pushes harder than `k_feet`.
5. `dev_blast_push_t2` parses, serializes and appears once in `configs/default.game.cfg` (`default_config_files_test` passes), and `main.cpp` calls `setBlastPushRule` from it right after loading.
6. Branch `blast-push-t2` passes the merge gate checks (`unused_deps`, `dependency-graph`, `check_docs_refs`) and is not merged into `main`. The issue file 26-12-08-13 still exists.

## Test contract

Every test that sets the rule restores `k_feet` before it ends (a fixture's `TearDown`), since the rule is process-wide and gtest runs one binary's tests in one process. Relations only; no radius, impulse, mass or speed literal.

- `setBlastPushRule` / `blastPushRule`: default `k_feet`; set `k_tribes2`, read `k_tribes2`; set back, read `k_feet`.
- `agentBlastDistanceMm`, for each suit:
  - centre at the capsule centre: 0; on the surface: 0 (within 1e-6);
  - beside at axis height, horizontal x > r: x − r;
  - straight below the feet at depth d: d;
  - above the head at height e over the top axis end: e − r for e > r;
  - over a sweep of centres: ≤ distance to the feet;
  - translation invariance.
- `applyExplosionForce` agents:
  - `k_feet` (default): every existing `explosion_test` case passes unchanged, which is the regression net.
  - `k_tribes2`, per suit:
    - the four cases of acceptance 4;
    - a burst inside the capsule deals the same damage as one at the feet (f = 1);
    - a burst beside the body farther than R + r horizontally: no push, no damage, no event;
    - over a sweep of burst positions, the `k_tribes2` push magnitude is ≥ the `k_feet` magnitude for the same position (each run on a fresh agent copy);
    - a covered agent (a wall map, as in `explosion_cover_test`): `k_tribes2` with coverage 0 gives no push and no damage.
- Config: `dev_blast_push_t2` round-trips `true` and `false`; a non-bool value warns and defaults to `false`, as other `BoolField`s do.
- Smoke: through `stepWorld`, on a flat floor, a light agent standing still and a disc bursting on the floor 1 m beside it.
  - Under `k_feet`, the next tick's velocity is near-horizontal (|v.z| < |v_horizontal|).
  - Under `k_tribes2`, it rises (v.z > 0).
- Do not test: tuning values, exact speeds or angles (the probe's numbers are a briefing, not a contract), tutorial or route outcomes under `k_tribes2`.

## Playtest steps

IDs P-WPN-100 and P-WPN-101 (P-WPN-98/99 are taken by PLAN-blast-cover-rest; take the next free ones if that has changed). These run on the `blast-push-t2` branch build only.

- P-WPN-100 Disc jumps, feet vs Tribes 2: `./play` local on `raindance_t1`, disc launcher. Play light, medium and heavy, once with `dev_blast_push_t2 = false` and once with `true` (configs, game domain; restart between).
  - Do a running disc jump at your feet, a standing burst 1 m and 3 m beside you, and a burst on a wall at head height.
  - Expected under `true`: beside-bursts lift you (at 1 m beside, a light leaves at roughly 40° up); a head-height wall burst pushes you level or slightly down, not into the ground; mid-range bursts hurt and push more.
  - Decide: which rule plays better, and whether `true` makes disc jumps too vertical or too strong for any suit.
- P-WPN-101 Splash fights and the tutorial under Tribes 2: with `true`, `./play --host` with bots, a few minutes of disc and grenade fights: does splash damage at 2–4 m feel fair or too generous? Then run the tutorial's disc-jump leg (A to B). Expected: the light overshoots B's catch (the probe found the tutorial's disc-jump test failing under this rule).

## Sequencing

1. Physics leaf:
   - New `blast_push_rule.hpp/.cpp` and its `cc_library` in `src/unbound/physics/BUILD.bazel` (visibility as the neighbouring libraries).
   - `agentBlastDistanceMm` declared and defined in `explosion_cover.*`.
   - The `explosion.hpp` Doxygen.
   - `:sim` deps add `:blast_push_rule`.
   - Commit.
2. `explosion.cpp`: the `k_tribes2` branch in the agent pass; `k_feet` keeps today's statements unchanged. Commit; `kernel_identity_test` must still pass.
3. Config: the field in `game_config.hpp`, the descriptor row, the line in `configs/default.game.cfg`. Commit.
4. `main.cpp` call and the app BUILD dep. Commit.

Each step builds. Steps 1–2 must land before 4, and step 3 before 4.
Parallel: conflicts with PLAN-blast-cover-rest on `explosion.hpp/.cpp` and `explosion_cover.hpp/.cpp`. Run this branch from `main` after that plan has merged, so the branch carries the cover changes too and the developer playtests the current game.

## Out of scope / follow-ups

- Decide issue 13 after P-WPN-100/101. Then a `main` plan:
  - either make one rule the only rule (with Tribes 2: retune tutorial pillar B and the disc-jump tests, re-search the raindance route, update the 7 `explosion_test`, 2 `physics_world_test` and `buckler_block_smoke_test` cases and the kernel hash);
  - or carry the rule as a session rule (`SessionRules` with wire and snapshot, about 20 files, split).
- The tutorial catch is too low even today, by the developer's report: pillar B's stopper and tube in `src/unbound/tutorial`, sized from the light disc-jump apex (`map_test.cc` `PillarBsStopperIsAtLeastALightDiscJumpApexTall`, `PillarBsTubeIsTwiceALightDiscJumpApexPlusTheSuit`). The orchestrator files it as an issue; Tribes 2 would raise the apex further.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where real.
- [x] Every number has a source (suits.hpp, the probe with its BASE and a passed sanity line).
- [x] Current state cited from code read for this plan.
- [x] The geometric premise was probed (`blast-cover-rest-1`, sanity passed, no fixes).
- [x] Playtest IDs free (pending PLAN-blast-cover-rest's two); issue 26-12-08-13 exists; no "with tests".
- [x] New edges allowed (`app -> *`, within physics).
- [x] Blast radius filled in; 13 small files; three modules, two of them touched lightly.
- [x] Simulation invariants: deliberately broken by the process-wide flag, so the plan is branch-only and never merged.
- [x] Acceptance and test contract cover every "In" line.
- [x] Open questions empty.
