# PLAN-scene-aim-lead: lead aim and an outcome digest for scripted scenes

Status: ready
Pair: normal
Backlog source: docs/backlog/ZZZ-housekeeping.md (scratchpad line "hype trailers from generated recordings => video, all by ai"); runway part 2a. Part 2b (staged scores, clock, armor, carried flag, and `--digest` in `scene_replay`) is planned after PLAN-scene-replay lands, see PLAN-scene-staging.md.
Concept sources: none (tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Make faux-clutch scenes writable from a prompt with the scene tools that exist today. `aim_at` aims at the target's capsule centre, so rounds trail a moving target. Gravity rounds also drop below even a still one: the impaler misses a still target at 50 m with every shot (probe below). An authoring agent also has to read raw trace lines to learn whether the scripted kill happened. This plan adds:
- `aim_lead:<i>[:<lag_ms>]`, which aims where the held weapon's round meets the target, with an optional human-looking aim lag;
- `--digest <path>|-`, which writes one line per kill and flag event, per-pair hit totals and every agent's final armor.

## Scope

- In:
  - **The `aim_lead:<i>[:<lag_ms>]@<ms>` action:** grammar, parse errors, precedence against `aim_at` and `aim_point`, and resolution in `sceneInputsForTick`.
  - **A pure lead solver** in a new leaf, `tools/scene_viewer/scene_aim_lead.{hpp,cpp}`. `agentCapsuleCentre` moves into that leaf unchanged.
  - **The aim lag:** a first-order smoothing of the view toward the solved aim.
  - **The dumb-fire tap.** When the game's ballistic aim would re-aim a heavy's large gravity weapon onto the laser mark, `aim_lead` taps the laser key once. The large laser then goes dumb-fire, and the solver's aim stands.
  - **`--digest <path>|-`:** in the grammar; a new leaf `tools/scene_viewer/scene_digest.{hpp,cpp}`; written by `scene_trace`; refused by `scene_viewer`.
  - **A demo script,** `tools/scene_viewer/scenes/trace_g_aim_lead.sh`.
- Out:
  - **`--digest` in `scene_replay`** (part 2b). Until then `scene_replay` ignores the flag. PLAN-scene-replay's parser contract already ignores every flag except `--trace` and `--until`.
  - **Staged match state** (scores, clock, armor, energy, carried flags): part 2b.
  - **Near misses in the digest.** Developer decision: hits, kills and flags only.
  - **Lead for arm throws and melee** (grenades, railgun, grapple, melee). With those held, `aim_lead` faces the target as `aim_at` does.
  - **Fuse and lifetime.** The solver does not know that a grenade bursts short of a far target; issue 26-09-30-32 (a) is the game solver's version of this.
  - **Target acceleration.** The target is assumed to keep its current velocity (the probe shows the cost against a jetting target).
  - **Any change to `src/` or `unbound/`.**

## Current state

- **Aim actions.** In `tools/scene_viewer/scene_script.hpp`:
  - `SceneAction::Kind::k_aim_at`: grammar `aim_at:<i>@<ms>`, implemented in `scene_script.cpp` lines ~241-248 and ~1081-1085. Errors:
    - `"aim_at needs a target agent index"`;
    - `"aim_at: invalid target '<v>'"`;
    - at the end of the parse, `"aim_at: agent <i> does not exist"`.
  - `k_aim_point`: grammar `aim_point:<x>,<y>,<z>@<ms>`, error `"aim_point needs x,y,z"`.
  - **`aimAtTargetForTick`** returns the target of the agent's `aim_at` with the greatest `at_ms <= tick * 10`. A tie goes to the later action in script order (`>=`). It ignores `aim_point`.
  - **`aimPointForTick`** returns nullopt whenever an `aim_at` with `at_ms >=` the point's wins.
  - **Both are levels.** Once active they stay until replaced; nothing ends them.
  - **`inputForTick`** contributes nothing for either kind (`case k_aim_at: case k_aim_point: break;`).
  - **`agentCapsuleCentre`** is declared in `scene_runner.hpp` (line ~69) and defined in `scene_runner.cpp` (line ~164).
- **Resolution.** `tools/scene_viewer/scene_runner.cpp` `sceneInputsForTick` (lines ~347-404) works per agent:
  1. `inputForTick`.
  2. The `script.laser` rule for the ego. Its "held slot" is the pending `select_slot` if any, else the current slot.
  3. `aimPointForTick` first: the aim target is the point, and the view stays as scripted.
  4. Else an `aim_at` target that is live in `world.agents`. The aim target is `agentCapsuleCentre(target)`. The view faces it from `eyePoint(agent)`, using `yawToQuantum(atan2(dy, dx))` and `pitchToQuantum(atan2(dz, hypot(dx, dy)))`.
  5. Else `aimTargetFor(agent, view)`, at `k_aim_distance_mm` on the look ray.

  A dead agent is pruned from `world.agents`; `unbound/state/events.hpp` DeathEvent says "armor reached 0 this tick and it was pruned". So ids and indices diverge after a death.
- **How a round flies.**
  - **Origin.** `src/unbound/physics/action_gate.hpp` `fireLaunchBasis(author, aim_target, first_projectile_id, clamp)` takes its origin from the held weapon's muzzle point for that aim. Two-muzzle weapons alternate by the low half of `first_projectile_id = (agent_id << 32) | projectiles_spawned`.
  - **Direction and velocity.** `src/unbound/physics/projectile.hpp` `spawnFiredProjectile`:
    - the direction is `roundDirection(spawn position, aim point)`;
    - the velocity is the launch speed along it plus the author's whole velocity, rounded to mm/s;
    - the round takes its first `stepProjectile` in the tick it spawns.
  - **Launch point.** `stepWorld` launches from `tickStartLaunchBasis`, which moves the muzzle back to the tick-start body position. So the pre-step pose's muzzle is the launch origin, within the 1 mm rounding.
- **Flight model in doubles.** `src/unbound/physics/ballistic_aim.cpp` `ballisticFlight` steps once per tick:
  - `accel = v * (-air_drag * |v|) + (0, 0, -g if affected_by_gravity)`;
  - `v += accel * dt`;
  - `p += v * dt`;
  - with `dt = k_physics_tick` (0.01 s) and `g = k_gravity` (9810 mm/s²), both in `unbound/kinematics/tuning.hpp`.

  Bodies (`unbound/common/weapon/projectiles.hpp`):

  | Body | Gravity | Drag (per mm) |
  |---|---|---|
  | disc | no | 1e-8 |
  | bullets | yes | 5e-8 |
  | bolt | yes | 2e-8 |
  | launcher grenade | yes | 1e-6 |
  | mortar shell | yes | 4.5e-6 |

  Launch speeds (`unbound/common/weapon/weapons.hpp`), in mm/s:

  | Weapons | Launch speed |
  |---|---|
  | bullets | 833 333 |
  | disc and shuriken | 138 889 |
  | impaler and crossbow | 104 167 |
  | mortar | 100 000 |
  | grenade launcher and thumper | 69 444 |
  | ball launcher | 30 000 |

  Every ranged hand weapon fires a projectile; none is hitscan.
- **The game's own ballistic aim.**
  - **When it applies.** `src/unbound/physics/ballistic_aim.hpp` `ballisticAimApplies(author, slot, constraint)` holds when all of these do:
    - `large_laser_off` is not set;
    - the laser is warm;
    - heading is free;
    - the slot is one of `k_weapon_1..4`;
    - `carrierClass` is `k_large`;
    - the round falls under gravity.
  - **What it does.** `stepWorld` (`world_step.cpp`, ~line 299) then replaces the fire's aim target with `ballisticAimTarget`. That is a solve onto the wrist laser's mark along the view ray, and it ignores target motion.
  - **The latch.** In `physics_world.hpp`, `nextLargeLaserOff` flips `large_laser_off` on a press (`laser_held && !prev.live.look.laser_on`) while the large carrier is current. `physics_world.cpp` line 720 copies `laser_held` into `look.laser_on` every tick.
- **Trace.**
  - **Line formats.** `scene_runner.cpp` `appendTrace` prints `tick <ns>` with the stepped world's tick, plus:
    - `event damage <source_owner> <target> <amount> <source>`;
    - `event death <killer> <victim>`;
    - `event flag <kind> <agent> <flag_team> <agent_team>`.
  - **Time convention.** Stepping scene tick k (the tick `--do` times `k × 10` ms address) yields `tick <(k + 1) × 10 ms>`. Example: the PLAN-scene-replay demo's death happens in scene tick 472 (`--do` time 4720 ms), and the trace line reads `tick 4730000000`.
  - **Events.** `DeathEvent` (`unbound/state/events.hpp`) carries `killer`, `victim`, `cause`, `weapon` and `midair`, with `killer == victim` for a self or environment kill. `DamageEvent` carries `source_owner`, `target_agent`, `amount`, `source` and `weapon`.
  - **`scene_trace.cpp`** steps the scene only when `script.trace_path` is non-empty. `writeSceneTrace(tag, path, text)` writes a file or stdout.
- **scene_viewer** refuses `--verify-determinism` with exit 2 before SDL starts (`scene_viewer.cpp` ~line 340: `"scene_viewer: --verify-determinism needs scene_trace"`).
- **Parser.** A value flag without a value is `"'<flag>' needs a value"` (`scene_script.cpp` line ~564). `--verify-determinism` together with `--trace -` is refused after the whole argv (line ~1053).
- **Names.** `SceneAgentSpec::name` is optional, and `agents[0].name` is `--name`. Everywhere else the fallback is `botDisplayName(suit)` (`unbound/game/bot_name.hpp`).
- **Dependency rules.** `tools/scene_viewer -> physics, state, game, kinematics` are allowed (`scripts/dependency_rules.txt` lines 643-727), so no new edge is needed.
- **Issues touched:** none closed. 26-09-30-32 (the game's ballistic solver) is related but not changed.

## Probe

`generated/probe/scene-aim-lead-1/` (BASE `afe8b277217bbfe8d76ad046f7e33bf5a87da634`).

**Setup.** A test-side copy of the solver below drove the shooter's input through the real `sceneInputsForTick` and `stepWorld`:
- `--map flat`, shooter at the origin, a medium target at 20, 50 and 80 m;
- the target still, strafing (`move:l`), or jetting while strafing (an accelerating path);
- the shooter's slot 2 weapon held for 6 s;
- the target's armor restored every tick;
- a hit is a projectile `DamageEvent` from shooter to target.

**Sanity.** The PLAN-scene-replay demo through the plain runner died in the tick whose trace line is `tick 4730000000`, with 64 damage events. Today's `scene_trace` prints the same (re-run on the main checkout).

Direct hits over shots, summed over 20, 50 and 80 m:

| Weapon (suit) | Target | aim_at | lead, analytic | lead, 3 refinements | + laser tap |
|---|---|---|---|---|---|
| chaingun_m (medium) | still / strafe / jet | 329 / 219 / 154 of 333 | 329 / 328 / 325 | 329 / 328 / 325 | n/a |
| impaler_m (medium) | still / strafe / jet | 20 / 0 / 0 of 60 | 59 / 58 / 33 | 59 / 58 / 33 | n/a |
| disc_launcher_m (medium) | still / strafe / jet | 3 / 0 / 0 of 3 | 3 / 3 / 1 | 3 / 3 / 1 | n/a |
| grenade_launcher_m (medium) | still / strafe / jet | 2 / 0 / 0 of 3 | 2 / 2 / 0 | 2 / 2 / 0 | n/a |
| chaingun_l (heavy) | still / strafe / jet | 393 / 261 / 195 of 396 | 393 / 390 / 389 | 393 / 390 / 389 | 393 / 390 / 388 |
| grenade_launcher_l (heavy) | still / strafe / jet | 2 / 0 / 0 of 3 | 2 / 1 / 0 | 2 / 1 / 0 | 2 / 2 / 0 |
| mortar (heavy) | still / strafe / jet | 3 / 0 / 0 of 3 | 3 / 2 / 1 | 3 / 3 / 1 | 3 / 3 / 1 |

Notes on the table:
- Disc, grenade launcher and mortar fired once per run (one press), so their cells are single shots.
- The grenade launchers' 80 m shots burst short (splash only) in every variant.

**Decisions, from rules fixed before the run:**
- **Refinement.** For the mortar, the refined solve hits 1 more of its 6 strafe and jet shots than the analytic one (+16.7 points, at least the 5 the rule needed). Its median closest approach also shrinks (mortar strafing at 80 m: 1610 mm to 449 mm). So `k_lead_refine_passes = 3`.
- **No weapon listed as lead-unreliable.** With refinement and the tap, every weapon's strafe hit rate at 20 and 50 m equals its still-target rate.
- **Laser tap.** The ballistic gate applied in every heavy run. For grenade_launcher_l strafing at 20 m, only the tap hit: 0/1 became 1/1, and the closest approach went from 1751 mm to 530 mm. That is +11 points over its rows. Without the tap, the game re-aims onto wherever the view ray ends. So the tap is in.
- **Limit.** Against an accelerating (jetting) target the constant-velocity premise fails for slow rounds beyond 20 m:
  - impaler 11/20 at 50 m and 4/20 at 80 m;
  - disc, grenade launcher and mortar miss at 50 and 80 m.

  The grammar's Doxygen states this.

**Kill check (today's `scene_trace`).** A still medium at 20 m takes 400 per impaler hit from 2000 armor, so five hits kill. The demo below therefore kills: in the probe, aim_lead hit 20/20 impaler shots on the 50 m strafer.

## Design

### Grammar

`aim_lead:<i>[:<lag_ms>]@<ms>`, with the usual `<j>:` prefix for the acting agent.
- **`<i>`:** a decimal integer ≥ 0, checked after the whole argv like `aim_at`.
- **`<lag_ms>`:** a decimal integer in `[0, k_scene_aim_lag_max_ms]`; absent means 0. The maximum is 1000, an engineering choice: a second of lag is already a sleepy aim.
- **Errors**, in the order the parser meets them:
  - not 2 or 3 tokens: `"aim_lead needs a target agent index"`;
  - `<i>` not a decimal integer ≥ 0: `"aim_lead: invalid target '<v>'"`;
  - `<lag_ms>` not a decimal integer in range: `"aim_lead: invalid lag '<v>'"`;
  - at the end of the parse, `<i>` outside `0..agents.size()-1`: `"aim_lead: agent <i> does not exist"`;
  - at the end of the parse, `<i>` equal to the acting agent: `"aim_lead: agent <i> aims at itself"`.

**Precedence.**
- Among one agent's `aim_at`, `aim_lead` and `aim_point` actions with `at_ms <= tick * 10`, the one with the greatest `at_ms` is active.
- On equal `at_ms`, `aim_lead` beats `aim_at`, and `aim_at` beats `aim_point` (today's rule).
- Within one kind, the later action in script order wins a tie (today's `>=`).
- `aimAtTargetForTick` and `aimPointForTick` change to return nullopt when an `aim_lead` wins. The new `aimLeadForTick` returns nullopt when an `aim_at` or `aim_point` wins.

**`--digest <path>|-`** sets `SceneScript::digest_path`: `""` means none, `"-"` means stdout, and anything else is a file path (parent directories are created by the writer).
- **Missing value:** the parser's generic `"'--digest' needs a value"`.
- **`--digest -` together with `--trace -`:** `"--digest - and --trace - both write stdout"`. This is checked after the whole argv, right after the `--verify-determinism` check.
- **In `scene_viewer`:** a non-empty `digest_path` is refused with exit 2: `"scene_viewer: --digest needs scene_trace"`.

### Resolution in `sceneInputsForTick`

Per agent, after `inputForTick` and the laser rule, the aim is resolved in this order:
1. **`aim_lead`.** `aimLeadForTick` has a value and its target is live in `world.agents`, looked up by `agent_id`, never by index.
   1. `slot` is the input's pending `select_slot` if any, else `agent.live.slots.current`.
   2. `solved = leadAim(agent, slot, target)`. A nullopt result (melee, arm slot, empty slot, a weapon that launches nothing) gives today's `aim_at` facing of the capsule centre instead.
   3. `aim = laggedAim(agent, solved_or_facing, lag_ms)`. The input gets `aim.view_yaw`, `aim.view_pitch` and `aim.aim_target`.
   4. **The tap.** When `leadAim` had a value and `ballisticAimApplies(agent with slots.current = slot, slot, world.rules.constraint)` holds, the input's `controls.laser_held` is `!agent.live.look.laser_on`. That is one press on the next tick the key is up, which flips `large_laser_off` on. From then on the gate is false and no more taps happen. The latch survives slot switches, so the heavy's large laser stays dumb-fire for the rest of the scene. While the tap runs it overrides a scripted `laser:` hold.
2. **`aim_point`:** today's rule.
3. **A live `aim_at` target:** today's rule.
4. **The look-ray rule:** today's rule. A winning `aim_lead` whose target is dead or absent also ends up here, as `aim_at` does.

### Lead solver (`tools/scene_viewer/scene_aim_lead.{hpp,cpp}`, target `:scene_aim_lead`)

All quantities are doubles in mm, mm/s and s. The target point is `agentCapsuleCentre(target)` and its velocity is `target.live.body.velocity`. The round inherits the shooter's whole velocity, as in `spawnFiredProjectile`.

1. **Analytic intercept** (`interceptDirection`):
   - Start with `t_0 = |P - O| / s`.
   - Repeat `k_lead_fixed_point_steps` times: `R = P + (V_t - V_s) t + (0, 0, g t² / 2) - O`, then `t = |R| / s`.
   - The result is direction `R / |R|`, flight time `t`, and range `|P + V_t t - O|` (at least 1000 mm).
   - It is reachable when `t` is finite and below `k_lead_max_ticks × 0.01 s`. Otherwise the direction points at `P` and `reachable` is false.
2. **Refinement**, `k_lead_refine_passes` passes. Each pass:
   - `miss = simulatedMiss(O, V_s, d, P, V_t, flight)`;
   - `aim = aim + miss`;
   - `d = normalize(aim - O)`.

   `simulatedMiss` steps the round per tick with `ballisticFlight`'s model and moves the target on its straight path. It returns target minus round at the closest approach, minimising inside each tick over the linear relative motion.
3. **Muzzle passes** (`leadAim`). The muzzle depends on the aim, so there are two passes, as in `ballisticLaunch`. Start with `aim = P`. In each pass:
   - the author is the shooter with `slots.current = slot` and the view facing the current aim point from `eyePoint(shooter)`;
   - `O = fireLaunchBasis(author, aim, first_projectile_id).origin`;
   - solve, then `aim = O + d × range`.

   The result's `aim_target` is the last aim rounded to whole mm. Its view faces that point from the eye, with the `aim_at` facing convention.

Constants live in `scene_aim_lead.hpp`:
- `k_lead_fixed_point_steps = 30`, `k_lead_max_ticks = 1000` (as `k_ballistic_max_ticks`) and `k_scene_aim_lag_max_ms = 1000` are engineering choices; `k_scene_aim_lag_max_ms` lives in `scene_script.hpp`, because the parser checks it.
- `k_lead_refine_passes = 3` comes from probe scene-aim-lead-1.

### Aim lag (`laggedAim`)

- **`lag_ms == 0`** returns `solved` unchanged.
- **Otherwise** `α = 10 / (lag_ms + 10)`: a first-order low-pass with time constant `lag_ms` at the 10 ms tick. Let `y0, p0` be the shooter's current `look.view_yaw`/`view_pitch` (last tick's applied view), and `y1, p1` the solved ones.
  - `Δy` is `y1 - y0` as a signed 16-bit difference (the short way round).
  - `yaw = y0 + llround(α Δy)` (mod 2^16).
  - `pitch = p0 + llround(α (p1 - p0))`.
  - `aim_target = eyePoint(shooter) + aimDir(yaw, pitch) × |solved.aim_target - eye|`, rounded to whole mm.

A steady target at angular rate ω is trailed by about `ω × lag` radians. That is what makes a lagged aim miss a fast crossing target, which is intended.

### Digest (`tools/scene_viewer/scene_digest.{hpp,cpp}`, target `:scene_digest`)

**Line formats** (exact; the tester pins them from the Doxygen below):
- `kill t_ms=<int> killer="<name>" victim="<name>" weapon=<weapon::name> cause=<projectile|explosion|melee|environment|collision> distance_m=<%.1f> midair=<0|1>`
- `flag t_ms=<int> kind=<grabbed|dropped|thrown|returned|captured> agent="<name>" flag_team=<int> agent_team=<int>`
- `hits source="<name>" target="<name>" count=<int> damage=<int>`
- `final agent="<name>" alive=<0|1> armor=<int>`

**Order:**
1. All `kill` and `flag` lines in tick order. Within a tick, the tick's deaths come first in event order, then its flag events in event order.
2. `hits` lines by ascending (source id, target id).
3. One `final` line per script agent, in index order.

**Fields:**
- **`t_ms`** is the scene tick index × 10, the `--do` time base. So the demo death above reads `t_ms=4720`, while the trace's `tick` line of that step reads 4730 ms.
- **Kill distance** is between the killer's and the victim's feet positions in the world the tick started from, in metres with one decimal. It is 0.0 when killer equals victim or either is absent.
- **`hits`** counts the DamageEvents with `amount > 0` per (source_owner, target_agent) and sums their amounts. Self and environment damage appear under the ids the events name.
- **A name** is `script.agents[id].name`, else `botDisplayName(script.agents[id].suit)`, printed verbatim between double quotes. An id beyond `script.agents` prints as `agent<id>`, also quoted.

### Public API sketch

```cpp
// tools/scene_viewer/scene_script.hpp (additions and changed contracts)
namespace unbound::tools {

/// \brief Largest `aim_lead` lag, ms. Engineering choice.
inline constexpr std::int64_t k_scene_aim_lag_max_ms = 1000;

struct SceneAction {
    enum class Kind {
        // ... existing kinds ...
        /// The acting agent aims where the round of the weapon it holds meets `target_agent`,
        ///   with `aim_lag_ms` of first-order lag; level, latest-wins among `k_aim_at`,
        ///   `k_aim_lead` and `k_aim_point` (see `aimLeadForTick`). Grammar
        ///   `aim_lead:<i>[:<lag_ms>]@<ms>`. The target is assumed to keep its velocity: against
        ///   a running or skiing target every ranged hand weapon leads well to 50 m, against a
        ///   jetting or falling one only bullets and short ranges do. With melee, the arm or an
        ///   empty slot held it faces the target like `k_aim_at`. Not resolved by `inputForTick`;
        ///   see `sceneInputsForTick` (scene_runner.hpp).
        k_aim_lead,
    };
    // ... existing fields ...
    /// `k_aim_at` and `k_aim_lead`: the `SceneScript::agents` index `agent` aims at.
    int target_agent = 0;
    /// `k_aim_lead` only: the lag in ms, 0..k_scene_aim_lag_max_ms.
    std::int64_t aim_lag_ms = 0;
};

struct SceneScript {
    // ... existing fields ...
    /// `--digest <path>|-`: `""` (the default) writes no digest; `"-"` writes it to stdout;
    ///   anything else is a filesystem path (parent directories created by the writer, never
    ///   here). `--digest -` with `--trace -` is `"--digest - and --trace - both write stdout"`.
    ///   scene_trace writes it (format: scene_digest.hpp); scene_viewer refuses it with exit 2.
    std::string digest_path;
};

/// \brief The active `k_aim_lead` of one agent at one tick.
struct SceneAimLead {
    int target_agent = 0;     ///< the `SceneScript::agents` index aimed at
    std::int64_t lag_ms = 0;  ///< 0..k_scene_aim_lag_max_ms
};

/// \brief The active `k_aim_lead` of `agent_index` at `tick`, or nullopt.
/// \detail Among the agent's `k_aim_at`, `k_aim_lead` and `k_aim_point` actions with `at_ms <=
///   tick * 10`, the greatest `at_ms` wins; on equal `at_ms` `k_aim_lead` beats `k_aim_at` beats
///   `k_aim_point`; within one kind the later action in script order wins. Returns the winning
///   `k_aim_lead`'s target and lag when one wins, else nullopt (also with no aim action at all).
///   Pure.
/// \pre None.
[[nodiscard]] std::optional<SceneAimLead> aimLeadForTick(SceneScript const& script, int agent_index,
                                                         std::int64_t tick);

/// \brief (changed) The active `k_aim_at` target: as today, but nullopt whenever a `k_aim_lead`
///   wins under `aimLeadForTick`'s rule. `k_aim_point` does not affect it (as today). Pure.
[[nodiscard]] std::optional<int> aimAtTargetForTick(SceneScript const& script, int agent_index,
                                                    std::int64_t tick);

/// \brief (changed) The active `k_aim_point`: as today, but nullopt whenever a `k_aim_at` or a
///   `k_aim_lead` wins under `aimLeadForTick`'s rule. Pure.
[[nodiscard]] std::optional<Vec3d> aimPointForTick(SceneScript const& script, int agent_index,
                                                   std::int64_t tick);

}  // namespace unbound::tools
```

`parseSceneArgs`' Doxygen gains the `aim_lead` grammar and its five errors (Design, Grammar), plus `--digest` and its stdout refusal.

```cpp
// tools/scene_viewer/scene_aim_lead.hpp (new)
namespace unbound::tools {

/// \brief Fixed-point iterations of the analytic intercept. Engineering choice.
inline constexpr int k_lead_fixed_point_steps = 30;
/// \brief Refinement passes against the simulated flight (probe scene-aim-lead-1: they win the
///   mortar's strafing shots the analytic solve misses).
inline constexpr int k_lead_refine_passes = 3;
/// \brief Longest flight the solver considers, ticks (10 s, as k_ballistic_max_ticks).
inline constexpr int k_lead_max_ticks = 1000;

/// \brief (moved from scene_runner.hpp, unchanged) The capsule centre of `agent`: its feet
///   position raised by half its suit's height, rounded to whole mm.
[[nodiscard]] Vec3Point<ExactLength> agentCapsuleCentre(PlayerState const& agent);

/// \brief The flight model of the round a weapon fires, in raw doubles.
struct RoundFlight {
    double speed_mm_s = 0.0;     ///< `weapon::describe(weapon).launch_speed`
    double drag_per_mm = 0.0;    ///< the round body's `air_drag`
    double gravity_mm_s2 = 0.0;  ///< `k_gravity` when the body is `affected_by_gravity`, else 0
};

/// \brief The flight model of `weapon`'s round: its launch speed, and its projectile body's drag
///   and gravity (`weapon::describe(weapon::projectile(weapon))`). Pure.
/// \pre `weapon::describe(weapon).launch_speed > 0`.
[[nodiscard]] RoundFlight roundFlight(weapon::WeaponType weapon);

/// \brief A launch direction toward a moving target.
struct LeadSolution {
    Vec3d direction;         ///< unit
    double flight_s = 0.0;   ///< the analytic flight time to the intercept
    double range_mm = 0.0;   ///< |intercept - origin|, at least 1000
    bool reachable = false;  ///< false: direction points at `target`
};

/// \brief The direction a round launched from `origin` (inheriting `shooter_velocity`) must take
///   to meet a target at `target` that keeps `target_velocity`.
/// \pre `flight.speed_mm_s > 0`; `|target - origin| >= 1` mm; `refine_passes >= 0`.
/// \detail Analytic without drag: `t_0 = |target - origin| / speed`, then
///   `k_lead_fixed_point_steps` times `R = target + (target_velocity - shooter_velocity) t +
///   (0, 0, gravity t² / 2) - origin`, `t = |R| / speed`; direction `R / |R|`, `flight_s = t`,
///   `range_mm = max(|target + target_velocity t - origin|, 1000)`, `reachable = true`.
///   Unreachable (`t` not finite or `t >= k_lead_max_ticks × 0.01 s`): direction toward `target`,
///   `range_mm = max(|target - origin|, 1000)`, `reachable = false`, and no refinement. Then
///   `refine_passes` times, starting from `aim = origin + direction × range_mm`: `aim += simulatedMiss(
///   origin, shooter_velocity, direction, target, target_velocity, flight)`, `direction =
///   normalize(aim - origin)`. With zero drag, zero gravity, a still target and a still shooter
///   the direction points at the target. With zero drag and `refine_passes == 0`, `origin +
///   (shooter_velocity + direction × speed) t - (0, 0, gravity t² / 2)` equals `target +
///   target_velocity t` within 1 mm for every reachable input. Pure.
[[nodiscard]] LeadSolution interceptDirection(Vec3d origin, Vec3d shooter_velocity, Vec3d target,
                                              Vec3d target_velocity, RoundFlight const& flight,
                                              int refine_passes);

/// \brief Target minus round at the closest approach of a simulated flight, mm.
/// \pre `flight.speed_mm_s > 0`; `direction` unit.
/// \detail The round starts at `origin` with `shooter_velocity + direction × speed` and steps per
///   0.01 s tick: `a = v × (-drag × |v|) + (0, 0, -gravity)`, `v += a dt`, `x += v dt` (the model
///   of `ballisticFlight`). The target moves on `target + target_velocity × time`. Inside each tick
///   the relative motion is taken as linear and its closest point found; the result is the
///   relative vector at the overall closest point (the start counts), over at most
///   `k_lead_max_ticks` ticks, stopping once the round is more than twice the start distance plus
///   10 m from `origin`. A still target on a gravity-free, drag-free line through it gives a
///   length below 1 mm; the same line offset sideways by d gives a length within 1 mm of d. Pure.
[[nodiscard]] Vec3d simulatedMiss(Vec3d origin, Vec3d shooter_velocity, Vec3d direction,
                                  Vec3d target, Vec3d target_velocity, RoundFlight const& flight);

/// \brief An aim for one tick: the input's aim point and view.
struct SceneAim {
    Vec3Point<ExactLength> aim_target;
    std::uint16_t view_yaw = 0;
    std::int16_t view_pitch = 0;
};

/// \brief The lead aim of `shooter` holding `slot` at `target`, or nullopt when `slot` is not
///   one of `k_weapon_1..4` or its weapon launches nothing (empty, `launch_speed <= 0`).
/// \pre `slot < k_inventory_slot_count`; `shooter` and `target` are different agents of one world.
/// \detail Target point `agentCapsuleCentre(target)`, velocities the bodies'. Two muzzle passes:
///   starting from `aim = target point`, each pass sets the author (= shooter with
///   `slots.current = slot` and the view facing `aim` from `eyePoint(shooter)`), takes `origin =
///   fireLaunchBasis(author, aim rounded to mm, (agent_id << 32) | projectiles_spawned).origin`,
///   solves `interceptDirection(origin, ..., roundFlight(weapon), k_lead_refine_passes)` and sets
///   `aim = origin + direction × range_mm`. The result is that `aim` rounded to whole mm and the
///   view facing it from the eye (`yawToQuantum(atan2(dy, dx))`, `pitchToQuantum(atan2(dz,
///   hypot(dx, dy)))`). For a still target, a still shooter and a gravity-free round the view
///   equals `aim_at`'s facing of the capsule centre within one quantum; for a target moving
///   across the line of fire the aim point lies ahead of the capsule centre along the target's
///   velocity. Pure.
[[nodiscard]] std::optional<SceneAim> leadAim(PlayerState const& shooter, std::uint8_t slot,
                                              PlayerState const& target);

/// \brief `solved` reached through a first-order lag of `lag_ms` from `shooter`'s current view.
/// \pre `0 <= lag_ms <= k_scene_aim_lag_max_ms`.
/// \detail `lag_ms == 0`: `solved` unchanged. Else `α = 10 / (lag_ms + 10)`; yaw `y0 +
///   llround(α Δy)` with `Δy` the signed 16-bit difference `solved.view_yaw - y0` (the short way
///   round, wrapping mod 2^16), pitch `p0 + llround(α (solved.view_pitch - p0))`, where `y0, p0`
///   are `shooter.live.look.view_yaw`/`view_pitch`; `aim_target = eyePoint(shooter) + aimDir(yaw,
///   pitch) × |solved.aim_target - eye|` rounded to whole mm. Repeated each tick against a fixed
///   `solved`, the view converges to it until rounding stops it within `ceil(0.5 / α)` quanta.
///   Pure.
[[nodiscard]] SceneAim laggedAim(PlayerState const& shooter, SceneAim const& solved,
                                 std::int64_t lag_ms);

}  // namespace unbound::tools
```

```cpp
// tools/scene_viewer/scene_digest.hpp (new)
namespace unbound::tools {

/// \brief Per-pair hit totals of a digest.
struct SceneHitTotals {
    int count = 0;   ///< DamageEvents with amount > 0
    int damage = 0;  ///< sum of their amounts
};

/// \brief What a scene run has produced so far for its digest.
struct SceneDigest {
    std::vector<std::string> lines;  ///< `kill` and `flag` lines, in order, without newlines
    std::map<std::pair<std::uint64_t, std::uint64_t>, SceneHitTotals> hits;  ///< (source, target)
};

/// \brief The display name of agent `agent_id` in `script`: `agents[id].name`, else
///   `botDisplayName(agents[id].suit)`; `agent<id>` when the id is not an index of
///   `script.agents`. Pure.
[[nodiscard]] std::string sceneAgentName(SceneScript const& script, std::uint64_t agent_id);

/// \brief Adds scene tick `tick` (`before` stepped to `after` with `events`) to `digest`.
/// \pre `digest != nullptr`; `tick >= 0`; `after` and `events` come from stepping `before`.
/// \detail Appends one `kill t_ms=<int> killer="<name>" victim="<name>" weapon=<weapon::name>
///   cause=<projectile|explosion|melee|environment|collision> distance_m=<%.1f> midair=<0|1>`
///   line per DeathEvent in event order, then one `flag t_ms=<int> kind=<grabbed|dropped|thrown|
///   returned|captured> agent="<name>" flag_team=<int> agent_team=<int>` line per FlagEvent in
///   event order, with `t_ms = tick * 10` (the `--do` time base). `distance_m` is the distance
///   between killer's and victim's `live.body.position` in `before`, metres, one decimal; 0.0
///   when killer equals victim or either is absent from `before`. Names from `sceneAgentName`.
///   Every DamageEvent with `amount > 0` adds 1 to `hits[{source_owner, target_agent}].count`
///   and its amount to `.damage`; zero-amount events add nothing.
void accumulateDigest(SceneDigest* digest, SceneScript const& script, std::int64_t tick,
                      WorldState const& before, WorldState const& after,
                      WorldStepEvents const& events);

/// \brief The digest text: `digest.lines` in order, then `hits source="<name>" target="<name>"
///   count=<int> damage=<int>` per `hits` entry by ascending (source, target), then one `final
///   agent="<name>" alive=<0|1> armor=<int>` line per `script.agents` index in order, alive 1
///   when an agent with that id is in `final_world.agents` and armor its `live.vitals.armor`
///   (alive 0 and armor 0 when absent). Every line ends in `\n`. Pure.
[[nodiscard]] std::string formatDigest(SceneDigest const& digest, SceneScript const& script,
                                       WorldState const& final_world);

}  // namespace unbound::tools
```

`scene_runner.hpp` `sceneInputsForTick`'s Doxygen gains the resolution order above: aim_lead first, the slot rule, a nullopt `leadAim` facing as `aim_at` does, the lag, the tap, and a dead target falling to the look-ray rule. `scene_runner.hpp` includes `scene_aim_lead.hpp`, so every current user of `agentCapsuleCentre` compiles unchanged.

### Blast radius

| Changed file | Target | Dependents (`rdeps(//..., target)`) |
|---|---|---|
| `tools/scene_viewer/scene_script.hpp/.cpp` | `//tools/scene_viewer:scene_script` | 20 |
| `tools/scene_viewer/scene_runner.hpp/.cpp` | `//tools/scene_viewer:scene_runner` | 17 |
| `tools/scene_viewer/scene_aim_lead.hpp/.cpp` | new `:scene_aim_lead` | 0 |
| `tools/scene_viewer/scene_digest.hpp/.cpp` | new `:scene_digest` | 0 |
| `tools/scene_viewer/scene_trace.cpp`, `scene_viewer.cpp` | binaries | 0 |
| `tools/scene_viewer/BUILD.bazel`, `scenes/trace_g_aim_lead.sh` | n/a | n/a |

Everything is in `tools/scene_viewer`. There are no `src/` or `unbound/` header changes and no new module edge. The 20 and 17 dependents are tools, benches and scene tests.

Size: 12 files (6 changed, 6 new) in one module, about 70 to 100 coder turns.

### Derived data

None.
- No serialized field, snapshot version or replay format version changes.
- No map, table or layout changes.
- Existing scene scripts keep their behaviour: `aim_at` and `aim_point` resolve exactly as today unless a script uses `aim_lead`.

## Acceptance criteria

- `parseSceneArgs` accepts `aim_lead:<i>@<ms>` and `aim_lead:<i>:<lag>@<ms>`. It returns each of the five `aim_lead` errors and the `--digest`/`--trace` stdout error with the exact messages above.
- `aimLeadForTick`, `aimAtTargetForTick` and `aimPointForTick` follow the precedence rule, ties included.
- A scene with no `aim_lead` gives a byte-identical `scene_trace --trace -` output before and after the change (for example `tools/scene_viewer/scenes/trace_a_two_agents.sh`'s args).
- `trace_g_aim_lead.sh`'s args, run through `scene_trace --trace -`, produce `event damage 0 1 … projectile` lines and an `event death 0 1`. The same args with `aim_at:1` in place of `aim_lead:1` produce no damage event from 0 to 1 (probe: 0 of 20 impaler shots on a 50 m strafer).
- `scene_trace --digest -` on the same args prints a `kill … killer="Alpha" victim="Bravo" weapon=impaler_m cause=projectile …` line, a `hits source="Alpha" target="Bravo"` line, and one `final` line per agent, in the documented order and formats.
- `scene_viewer` with `--digest x` exits 2 with `scene_viewer: --digest needs scene_trace`.
- `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Tests live in `tools/scene_viewer/`. Add `data = ["//maps:all_ubdmaps"]` only where a catalogue map is loaded; `--map flat` needs none.

- **`parseSceneArgs` (aim_lead, digest).** Classes:
  - no lag; lag 0; lag at `k_scene_aim_lag_max_ms`; lag one above it; a negative lag; a non-integer lag;
  - a missing target; a non-integer target; a negative target; four tokens; a target beyond the agents;
  - a target equal to the acting agent, with and without a `<j>:` prefix;
  - `--digest` without a value;
  - `--digest -` with `--trace -`, in both argv orders;
  - `--digest -` with `--trace <file>` (accepted).
- **`aimLeadForTick` / `aimAtTargetForTick` / `aimPointForTick`.** For one agent:
  - only an aim_lead;
  - an aim_lead then a later aim_at, and an aim_at then a later aim_lead;
  - an aim_lead and an aim_at at the same ms (lead wins);
  - an aim_lead and an aim_point at the same ms (lead wins);
  - a tick before the first aim action (all nullopt);
  - another agent's actions never count;
  - two aim_leads at the same ms (the later in script order wins).
- **`roundFlight`.** The speed equals the weapon row's launch speed. Gravity is exactly `k_gravity` for gravity bodies and 0 for the disc. Drag equals the body row's. A violated precondition (a melee weapon) is undefined and not tested.
- **`interceptDirection`.** Classes:
  - still target, still shooter, no gravity: the direction points at the target;
  - crossing target, no drag: the documented 1 mm intercept identity, with and without gravity, and with a moving shooter;
  - a target faster than the round moving away: unreachable, so `reachable` is false and the direction points at the target;
  - drag and gravity of the grenade launcher's round against a crossing target at 50 m: refinement never makes `|simulatedMiss|` of the result worse than zero passes (a relation, not a number).
- **`simulatedMiss`.** A straight gravity-free, drag-free line through a still target gives a length below 1 mm; the same line offset sideways by d gives a length within 1 mm of d.
- **`leadAim`.**
  - nullopt for the melee slot, the arm slot and an empty slot;
  - a still pair with a disc: the view equals `aim_at`'s facing within one quantum;
  - a crossing target: the aim point lies ahead of the capsule centre along the target's velocity (positive dot product).
- **`laggedAim`.**
  - lag 0 returns the input unchanged;
  - lag > 0 moves the yaw by `llround(α Δy)` from the current view;
  - the yaw takes the short way across the 0/65535 seam;
  - repeated calls converge to within `ceil(0.5 / α)` quanta.
- **`sceneInputsForTick`.**
  - An aim_lead with a weapon held sets view and aim from `leadAim`.
  - With melee held it faces as `aim_at` does.
  - A pruned target gives the look-ray rule.
  - The tap: `laser_held` is set on a tick where a heavy holds `grenade_launcher_l` with the ballistic gate open and `laser_on` false. It is not set for a medium suit, or for a heavy holding `disc_launcher_l` (no gravity). After that tick's step, the next tick's agent has `large_laser_off` true and gets no tap.
- **`accumulateDigest` / `formatDigest` / `sceneAgentName`.** With hand-built events:
  - one kill line per DeathEvent, with names, the weapon token, the cause token, the distance from `before`, and midair;
  - a self kill gives distance 0.0;
  - `t_ms` equals `tick * 10`;
  - flag lines come after the tick's kills, in event order;
  - hits sums skip zero-amount events;
  - `final` shows alive 0 and armor 0 for a pruned agent;
  - names fall back to `botDisplayName`, and an unknown id prints `agent<id>`.
- **Smoke.** `--map flat`. A medium shooter holds `impaler_m` in slot 2. A medium target at x = 50 m faces the shooter and strafes (`move:l`) for 6.5 s, while the shooter holds fire from 500 ms. The run goes through `buildSceneSetup` and `stepScene`. Assert two relations:
  - direct projectile hits from 0 on 1 with `aim_lead:1` are more than with `aim_at:1`;
  - with `aim_lead:1`, the target dies.
- **Do not test:** the tuning constants' values, the probe's hit rates as literals, exact aim points.

## Playtest steps

`P-REP-19` (P-REP-18 is PLAN-scene-replay's):
1. Run `tools/scene_viewer/scenes/trace_g_aim_lead.sh` and read the digest.
2. Then, outside the sandbox, run `scene_viewer` with the script's args minus `--digest`, plus `--camera side --at 600,800,1000,1200`.
3. Again with `aim_lead:1:120`.

What to look for:
- **Correct:** the shooter's gun turns to a point ahead of the strafing target, and bolts meet the target's body. With `:120` the turn-in is visibly smoothed.
- **Wrong:** bolts pass behind the target, or the gun points at the body as with `aim_at`.
- **Over-corrected:** bolts pass in front of the target.

## Sequencing

1. **`scene_script.hpp/.cpp`:**
   - add `k_aim_lead`, `aim_lag_ms`, `k_scene_aim_lag_max_ms`, `SceneAimLead`, `aimLeadForTick` and `digest_path`;
   - change the precedence in `aimAtTargetForTick`/`aimPointForTick`;
   - add the parse rules and errors and the Doxygen;
   - `inputForTick` gets `case k_aim_lead: break;`.

   Builds alone.
2. **`scene_aim_lead.hpp/.cpp` and its `cc_library`:**
   - move `agentCapsuleCentre` here from `scene_runner.*`, unchanged;
   - `scene_runner.hpp` includes the new header, and `:scene_runner` depends on `:scene_aim_lead`;
   - `:scene_aim_lead` must not depend on `:scene_runner`;
   - deps by include, e.g. `//src/unbound/physics:sim` for `fireLaunchBasis`.

   Builds alone, and today's behaviour is unchanged.
3. **`scene_runner.cpp/.hpp`:** the resolution order, the lag, the tap, and the Doxygen.
4. **`scene_digest.hpp/.cpp` and its `cc_library`, then the two binaries:**
   - `scene_trace.cpp` steps the scene when `trace_path` or `digest_path` is set, and writes the digest with `writeSceneTrace("scene_trace", digest_path, …)`, exiting 5 on failure;
   - `scene_viewer.cpp` gets the refusal.
5. **`scenes/trace_g_aim_lead.sh`.** Same shape as `trace_a_two_agents.sh`, with a header comment stating the correct outcome (Bravo dies, `kill` line in the digest) and the wrong one (no damage event from 0 to 1). It runs:

```sh
bazel-bin/tools/scene_viewer/scene_trace --out /dev/null --map flat \
  --suit medium --ego-team 1 --weapons "sword,pistol,impaler_m" --slot 2 --name Alpha \
  --agent "suit=medium,team=2,x=50000,y=0,yaw=180,name=Bravo" \
  --do "0:aim_lead:1@0,0:fire_hold:6000@500,1:move:l:6500@0" --until 6500 --digest -
```

This plan's files are disjoint from PLAN-scene-replay's, which adds `tools/scene_replay/` and touches `src/unbound/server/game_host.*`. So the two can be coded in parallel. Once both have landed, `scene_replay` gets `aim_lead` with no further change, because it resolves inputs through `sceneInputsForTick`.

## Open questions

None.

## Out of scope / follow-ups

- **2b (PLAN-scene-staging):** staged match state, and `--digest` in `scene_replay`.
- **Near-miss lines in the digest.**
- **Lead for arm throws.**
- **Lead against accelerating targets** (a ballistic target model for jetting and falling agents), if scenes need slow rounds on fliers.
