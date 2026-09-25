# PLAN-weapon-behavior-everywhere: every projectile follows its weapon's impact behavior and fuse

Status: ready
High pair: yes (step kernel, collision pass, wire layout, a new net event)
Backlog source: none (developer, session 2026-09-25: "this also allows to make the impaler shots sticky (as they should, this is a former oversight)"; refined the same day, see Design "Decisions")
Concept sources: `csvs/unbound - numbers - weapons.csv` rows ",mortar,l,high-arced non-aerodynamic,250,slow-,high (huge burst),huge,none,\"heavy armor only, explodes on impact after min 2[s]\"", ",small ex-tip impaler,s,arced highly-aerodynamic,375,fast burst/slow,medium,small,2,small direct hit dmg" (and m/l), ",sticky,\"sticks on impact, explodes 2[s] after impact\"", ",bouncy,\"bounces on impact, explodes after 2[s]\"", ",impact,explode on impact"; `csvs/unbound - weapons - public summary.csv` ",,(sticky),\"explodes 2[s] after impact (or after max time), sticks to first surface\"".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Every weapon in `unbound/common/weapon/weapons.hpp` names an `ImpactBehavior` and optionally a `weapon::Fuse`, but the step kernel applies behavior rules only to grenade bodies (`chassisProperties`, which borrows the arm grenade's fuse per behavior), keeps the mortar's timings in its own class, and hard-codes "bounces or despawns" per body for everything else. This plan makes one rule set, driven by the firing weapon's behavior and fuse, apply to every projectile. Sticky rounds also stick to players and ride along with them. The designed sticky ex-tip impaler and the CSV's mortar timing become table rows, not code. Third of the weapon chain; requires PLAN-projectile-weapon-identity merged.

## Scope

- In:
  1. **Table changes** (`unbound/common/weapon/`):
     - `weapons.hpp`: `k_impaler_s/m/l` behavior `k_sticky` → `k_impact` (developer 2026-09-25: stuck plain bolts are visual candy for a later polish pass). Remove the row comment "sticky is new…" and the `TODO(review)`s on `k_impaler_ex_s` and `k_mortar`.
     - `fuse.hpp`: new rows `k_impaler_ex_s/m/l` `{.fuse_after_impact = 500 ms}` (developer 2026-09-25); `k_mortar` `{.bounce_window = 2 s, .hard_fuse = 20 s, .proximity_radius = 900 mm}` (bounce window from the CSV "explodes on impact after min 2[s]", developer 2026-09-25; hard fuse and proximity are today's `MortarShell` values).
     - Lifetime rule restored (developer 2026-09-25): `lifetime` of `k_thumper`, `k_grenade_impact_*` and `k_grenade_sticky_*` becomes 6 s (hard fuse 5 s + the old `k_fuse_lifetime_margin` 1 s). A `static_assert` in `fuse.hpp`: every row with `hard_fuse > 0` has a finite `lifetime > hard_fuse`.
  2. **One contact rule** `contactRule(p, now)` (physics/projectile.hpp) replaces `ChassisProperties`, `chassisProperties`, `FuseProperties`, `fuseProperties`, `bouncesOnImpact`, `ProjectileYieldProperties::bounces_on_impact`, `isGrenadeBody` (identity plan) and the fuse accessors/numbers of `GrenadeProjectile`/`MortarShell` (`bounceWindow`, `fuse`, `proximityRadiusMm`, `k_bounce_window`, `k_fuse`, `k_proximity_radius_mm`, and the `lifetime()` derived from them). `stepProjectile` and `resolveProjectileCollisions` read only it and the weapon's `Fuse`.
  3. **Sticky rounds stick to players** (developer 2026-09-25, all `k_sticky` weapons): on agent contact a free, unarmed sticky round deals today's direct-hit damage (and today's forced-flag-drop rule for thrown throwables), then attaches (`ProjectileMotion::k_attached`) and counts down `fuse_after_impact`; 0 explodes it at once at the hit point. It moves with the agent. When the agent is gone (dead, removed, respawned) it detaches: free flight from the agent's last velocity under gravity and drag, still counting down, and sticks to the next surface it touches without resetting the countdown.
  4. **Stuck and attached rounds end by their countdown only**: they never expire by lifetime, are skipped by the agent-hit and proximity passes, are not pushed by blasts, and in the projectile-pair pass only the existing "small round detonates an explosive one" rule applies to them (no velocity exchange). A free round with a running countdown (detached) does not expire by lifetime either.
  5. **Remote clients see the attach**: a new `AttachEvent` in `WorldStepEvents`, a new `NetEventKind::k_attach`, and `RemoteProjectileReconstructor` carries attached rounds with the client's agents.
  6. Wire: `ProjectileState` gains `attached_agent` and `attach_offset`; `ProjectileMotion` gains `k_attached`; `NetGameEvent` gains `attached_agent` and `attach_offset`. `k_snapshot_format_version` +1.
- Out:
  - Stuck-bolt visuals (a bolt stuck in a wall or a player is drawn by `boltPose`'s documented `+x`/velocity fallback until a polish pass; ISSUES "Impaler leftovers" (a) stays open and gains this note).
  - Sticking to deployables as movable objects: a deployable is a static surface; a round stuck on one stays put if the deployable is destroyed (follow-up).
  - Mine alert colour (ISSUES "Night6 leftovers" (a), developer 2026-09-25: stays in ISSUES).
  - Removing the CRTP projectile classes (`TestBall`, `ChaingunRound`, `DiscProjectile`, `GrenadeProjectile`, `MortarShell`) whose bodies duplicate `weapon::k_projectiles` (follow-up; ~190 test uses).
  - Any other number.

## Current state

(As left by PLAN-projectile-weapon-identity; re-read the headers first, names below are from that plan.)
- `src/unbound/physics/projectile.hpp`: `ProjectileState` (`weapon`, `motion`, `armed_remaining_ns`, `impact_solid`, …; helpers `projectileBody/Behavior/Payload`, `isGrenadeBody`), `ChassisProperties`/`chassisProperties(ImpactBehavior)` (timings from `extension<weapon::Fuse>(armThrowWeapon(behavior, k_explosive))`), `FuseProperties`/`fuseProperties(ProjectileType)` (grenade and mortar from their CRTP classes: mortar bounce 0.5 s, fuse 20 s, proximity 900 mm), `k_mine_settle_speed_mm_s`, `k_mine_settle_max_ns`, `isProjectileExpired`, `projectileImpactDamage`, `resolveProjectileCollisions`, `stepProjectile` (two overloads).
- `src/unbound/physics/projectile.cpp`: `stepProjectile` (~161-570): stuck/hover early-out, `should_bounce = bouncesOnImpact(body)`, the chassis block gated on `isGrenadeBody`, the mortar block on `fuseProperties`, sticky/hover transitions, hard fuses. `resolveProjectileCollisions` (~588-890): proximity (mortar / bouncy grenade past window), nearest-agent direct hit (ball bounces, every other round despawns), pair pass.
- `src/unbound/physics/projectile_motion.hpp`: `ProjectileMotion {k_free, k_stuck, k_hover}`, `k_projectile_motion_count`.
- `src/unbound/physics/projectile_properties.hpp`: `ProjectileYieldProperties` (`bounces_on_impact`), `bouncesOnImpact(ProjectileType)` (ball, grenade, mine, mortar shell), `yieldPropertiesForWeapon`, `referenceWeapon`.
- `src/unbound/physics/world_step.cpp`: order per tick: agents step → fire/throw spawns → protector pass → `stepProjectile` loop (~366) → mine conversion → melee → `resolveProjectileCollisions` → `applyForcedFlagDrops` → flag hits → agent collisions → tethers → mines → explosions (from `should_despawn`) → flags → death prune (agents with `armor <= 0` erased at the very end). Carry-forward at the top drops `should_despawn` and `isProjectileExpired` rounds silently.
- `src/unbound/physics/explosion.cpp` `applyExplosionForce`: pushes every projectile (~160).
- `src/unbound/client/remote_projectile_reconstructor.hpp/.cpp`: re-simulates remote rounds from `k_fire` with `stepProjectile` only (no agents); `k_despawn`/`k_explosion` remove them.
- `src/unbound/net/reliable_events.hpp` `NetEventKind {k_fire, k_explosion, k_despawn}`, `NetGameEvent`, `toNetEvents`, encode/decode. (If PLAN-client-actions Phase 3 landed first these live in `net/game_events.hpp`; the change is the same there.)
- `src/unbound/render/bolt_pose.hpp` `boltPose`: axis = normalized velocity, `+x` below 1 mm/s.
- Today's quirks this plan settles: a thumper round or an impact/sticky grenade that touches nothing for 3 s vanishes silently (lifetime 3 s < hard fuse 5 s); a sticky grenade stuck after 1 s is dropped at 3 s before its 2 s fuse ends; a stuck sticky grenade touched by an agent explodes as a direct hit (after this plan it does not: stuck rounds end by their countdown only).
- ISSUES "Impaler leftovers" (a) (bolts should stick, visual) stays open.

## Design

### Decisions (developer, 2026-09-25)

Mortar: CSV bounce window 2 s. Ex-tip: `k_sticky`, 0.5 s fuse. Plain impaler: `k_impact`. All `k_sticky` rounds stick to players; the attach deals direct-hit damage and starts the fuse (0 = instant); a sticky round follows the player and, when the player dies, falls from the player's velocity under normal physics. Lifetime never undercuts a fuse (lifetime 6 s rows). Stuck-bolt drawing uses the fallback axis. Mine alert colour stays in ISSUES.

### The contact rule

`contactRule(p, now)` is the only place a behavior becomes kernel flags. `f = extension<weapon::Fuse>(p.weapon)` (may be null), `age = now - p.spawn_timestamp`, `b = projectileBehavior(p)`:

| behavior | `bounces` | `sticks` | `hovers` | `proximity_radius` |
|---|---|---|---|---|
| `k_impact` | false | false | false | 0 |
| `k_bouncy` | `f == nullptr` or `age < f->bounce_window` | false | false | `f` and `age >= f->bounce_window` ? `f->proximity_radius` : 0 |
| `k_sticky` | false | true | false | 0 |
| `k_hover` | true | false | true | 0 |
| `k_placed`, `k_none` | false | false | false | 0 |

`hard_fuse_due = f && f->hard_fuse > 0 && age >= f->hard_fuse && p.motion == k_free && b != k_hover`.

Consequences, all from the table (no body test left except the ball's agent bounce): ball launcher (bouncy, no fuse) bounces for its whole lifetime; mortar and grenade launchers bounce inside their window, then explode on the next contact or an agent within the proximity radius; discs, bullets, shuriken, rail slug, impaler, thumper and impact grenades explode or vanish on first contact; the thumper and impact/sticky grenades also explode when their hard fuse runs out in flight.

### Kernel rules

`stepProjectile` (no agents):
- `motion == k_stuck || motion == k_attached`: no motion; `armed_remaining_ns` counts down by one tick; `should_despawn` at 0. (`k_attached` position is set by `carryAttachedProjectiles`, never here.)
- free flight as today (body's drag and gravity; hover keeps its settle rule by `k_mine_settle_*`).
- a free round with `armed_remaining_ns > 0` (detached) also counts down and despawns at 0.
- surface contact this tick: if `sticks`: `motion = k_stuck`, velocity 0; `armed_remaining_ns` is set to `f ? f->fuse_after_impact : 0` unless it is already running (detached); `should_despawn` if the result is 0. Else if `bounces`: bounce as today. Else: `should_despawn`.
- `hard_fuse_due`: `should_despawn`.

`resolveProjectileCollisions`:
- rounds with `motion != k_free` take part in neither the proximity pass nor the agent-hit pass;
- proximity: generic, from `contactRule(...).proximity_radius > 0` (replaces the mortar/grenade branches);
- nearest agent hit of a free round: body `k_ball` bounces off as today; a `k_sticky` round with `armed_remaining_ns == 0` deals today's direct hit (damage, shock overcharge, forced flag drop for thrown throwables, `DamageEvent`), then attaches: `motion = k_attached`, `attached_agent = agent.agent_id`, `attach_offset = hit_point - agent.position`, `position = hit_point`, `velocity = agent.velocity`, `armed_remaining_ns = f ? f->fuse_after_impact : 0`; if that is 0, `should_despawn` instead (explodes at the hit point); an `AttachEvent` is recorded when it attaches. A `k_sticky` round with `armed_remaining_ns > 0` (detached, falling) passes through agents. Every other round: direct hit and `should_despawn`, as today.
- pair pass: a pair where either round is not `k_free` gets only the "exactly one small, other explosive → both despawn" rule; no body exchange.

`carryAttachedProjectiles(agents, projectiles)` (new, pure) runs in `stepWorld` right after the `stepProjectile` loop (agents have already stepped this tick). For each `k_attached` round: find the agent by `agent_id == attached_agent`; if found with `armor > 0` and `spawn_hold_remaining_ns == 0`: `prev_position = position`, `position = agent.position + attach_offset`, `velocity = agent.velocity`. Otherwise detach: `motion = k_free`, position and velocity unchanged (the last carried ones), `attached_agent = 0`, `attach_offset = 0`; it flies from the next tick.

`isProjectileExpired`: false while `motion != k_free` or `armed_remaining_ns > 0`.

`applyExplosionForce`: pushes only `k_free` projectiles.

The attach offset is in world axes: it does not turn with the agent's yaw.

### Events and net

- `physics/events.hpp`: `struct AttachEvent { TickPoint tick; std::uint64_t owner; std::uint64_t projectile_id; std::uint64_t agent_id; Vec3<ExactLength> offset; }`; `WorldStepEvents::attaches`.
- `NetEventKind::k_attach = 3`; `NetGameEvent` gains `std::uint64_t attached_agent = 0;` and `Vec3<ExactLength> attach_offset{};`, meaningful for `k_attach` only, zero otherwise, encoded for every kind (same convention as `payload`). `toNetEvents` order becomes fires → attaches → explosions → despawns.
- `RemoteProjectileReconstructor::ingest`: a `k_attach` for a tracked round sets `motion = k_attached`, `attached_agent`, `attach_offset`, `armed_remaining_ns` from its weapon's `Fuse`. `step(...)` gains `std::vector<PlayerState> const& agents` (the client's current `GameClient::state().agents`) and calls `carryAttachedProjectiles` after each catch-up tick. Its callers in `app/session.cpp` pass the agents.
- Owner's own predicted shots attach through the client's own `stepWorld` (no change needed).

### Data, files, dependencies

- `unbound/common/weapon/fuse.hpp`: new rows, `static_assert`, doc of `Fuse` fields updated (bounce window "k_bouncy: bounces freely this long; no Fuse: bounces for its whole lifetime").
- `physics/projectile_motion.hpp`: `k_attached`; count 4.
- `physics/projectile.hpp`: `ContactRule`, `contactRule`, `carryAttachedProjectiles`, the two new fields; deletions listed in scope 2.
- No new dependency edge: `client` already depends on `physics:sim` (it calls `stepProjectile`).
- Numbers: 500 ms ex-tip fuse, 2 s mortar bounce window, 6 s lifetimes (developer decisions); 20 s / 900 mm mortar (today's `MortarShell`). No other constant.

### Public API sketch

`src/unbound/physics/projectile.hpp`:

```cpp
/// \brief What the contact rules are for `p` at `now` -- the one place a weapon's behavior and
///   `weapon::Fuse` turn into kernel decisions (see `contactRule`).
struct ContactRule {
    bool bounces = false;  ///< a surface contact this tick reflects it
    bool sticks = false;   ///< a surface contact this tick sticks it (k_stuck)
    bool hovers = false;   ///< hover-mine flight: settles by speed/backstop, bounces meanwhile
    MilliMeterF64 proximity_radius = 0.0 * mm;  ///< > 0: an agent this close triggers it
    bool hard_fuse_due = false;  ///< the weapon's hard fuse has run out while k_free
};

/// \brief The contact rule of `p` at `now`, from `projectileBehavior(p)` and
///   `extension<weapon::Fuse>(p.weapon)`.
/// \pre `p.weapon != k_none`; `now >= p.spawn_timestamp`.
/// \detail With `f` the fuse (may be absent) and `age = now - p.spawn_timestamp`: `k_impact`
///   sets nothing. `k_bouncy` bounces while `f` is absent or `age < f->bounce_window`, and from
///   `age >= f->bounce_window` has `proximity_radius = f->proximity_radius`. `k_sticky` sticks.
///   `k_hover` bounces and hovers. `k_placed`/`k_none` set nothing. `hard_fuse_due` holds iff `f`
///   has `hard_fuse > 0`, `age >= hard_fuse`, `p.motion == k_free` and the behavior is not
///   `k_hover`. Pure.
[[nodiscard]] ContactRule contactRule(ProjectileState const& p, TickPoint now);

/// \brief Moves every `k_attached` projectile with the agent it is attached to, or detaches it.
/// \detail For each `p` with `p.motion == k_attached`: if `agents` holds an agent with
///   `agent_id == p.attached_agent`, `armor > 0` and `spawn_hold_remaining_ns == 0`, then
///   `p.prev_position = p.position`, `p.position = agent.position + p.attach_offset`,
///   `p.velocity = agent.velocity`. Otherwise `p` detaches: `motion = k_free`,
///   `attached_agent = 0`, `attach_offset = 0`, position and velocity unchanged, its
///   `armed_remaining_ns` keeps counting (it is not reset). Every other projectile is untouched.
///   Pure; order-independent.
void carryAttachedProjectiles(std::vector<PlayerState> const& agents,
                              std::vector<ProjectileState>* projectiles);

/// \brief Whether `p` has outlived its weapon's lifetime at `now`.
/// \detail False for an infinite lifetime, while `p.motion != k_free`, and while
///   `p.armed_remaining_ns > 0` (a sticky round's countdown, not its lifetime, ends it); else
///   `now - p.spawn_timestamp >= lifetime`.
[[nodiscard]] bool isProjectileExpired(ProjectileState const& p, TickPoint now);
```

`ProjectileState` new fields:

```cpp
/// The agent a k_attached round rides on (`PlayerState::agent_id`); 0 and unread otherwise.
std::uint64_t attached_agent = 0;
/// A k_attached round's offset from its agent's `position` in world axes (exact mm); zero
/// otherwise.
Vec3<ExactLength> attach_offset{};
```

`ProjectileMotion`: `k_attached` -- stuck to an agent (`attached_agent`), moved by `carryAttachedProjectiles`, counting down `armed_remaining_ns` like `k_stuck`.

`resolveProjectileCollisions` and `stepProjectile` keep their signatures; their Doxygen is rewritten from "Kernel rules" above (per behavior, per motion), including: stuck/attached rounds skip the agent and proximity passes; a sticky round's agent contact attaches it (and emits an `AttachEvent` into the new optional `std::vector<AttachEvent>* attach_out` parameter, default `nullptr`, added last to `resolveProjectileCollisions`).

`src/unbound/physics/events.hpp`:

```cpp
/// \brief A sticky round attached to an agent this tick (see `resolveProjectileCollisions`):
///   `offset` is its position minus the agent's, in world axes, at the attach tick.
struct AttachEvent { TickPoint tick; std::uint64_t owner = 0; std::uint64_t projectile_id = 0;
                     std::uint64_t agent_id = 0; Vec3<ExactLength> offset{}; };
```

`src/unbound/client/remote_projectile_reconstructor.hpp`:

```cpp
/// \brief ... (as today) ... A `k_attach` event for a tracked round makes it `k_attached` to the
///   event's `attached_agent` with the event's `attach_offset` and its weapon's
///   `fuse_after_impact` as countdown; an untracked id is ignored.
void ingest(std::vector<NetGameEvent> const& events, MovementConstraint const& constraint);
/// \brief ... (as today) ... After every catch-up tick, `carryAttachedProjectiles(agents, ...)`
///   moves attached rounds with `agents` (the client's latest known agents) or detaches them.
void step(TickPoint now_tick, GameMap const& map, MovementConstraint const& constraint,
          std::vector<DeployableState> const& deployables,
          std::vector<PlayerState> const& agents);
```

`unbound/common/weapon/fuse.hpp`: `static_assert(detail::fusedLifetimesOutlastHardFuse(), "a weapon's lifetime must exceed its hard fuse")`.

## Acceptance criteria

1. `ChassisProperties`, `chassisProperties`, `FuseProperties`, `fuseProperties`, `bouncesOnImpact`, `ProjectileYieldProperties::bounces_on_impact`, `isGrenadeBody` do not exist; `GrenadeProjectile` and `MortarShell` have no fuse accessors or fuse numbers.
2. `stepProjectile`/`resolveProjectileCollisions` contain no test of a projectile body except the ball's agent bounce and owner-grace exemption (`k_ball`) and the existing `isSmall` pair rule.
3. Plain impaler bolts (every size) vanish on their first contact, surface or agent, and damage an agent they hit (unchanged in play).
4. An ex-tip bolt (every size) hitting a wall sticks and explodes one fuse (`fuse_after_impact` of its row) later at the stick point; hitting a player it deals its direct hit, rides on that player and explodes one fuse later where the player then is.
5. A sticky arm grenade (every payload) hitting a player deals its direct hit (a thrown impulse/shock one forces a carried flag out as today), rides on the player and explodes 2 s (its row's `fuse_after_impact`) later.
6. A round attached to a player who dies keeps falling from the player's last velocity, sticks to the ground it reaches, and explodes when its original countdown ends; it is never teleported to a respawned body.
7. A mortar shell bounces for its row's bounce window, then explodes on the next contact or an agent within its proximity radius; its hard fuse is the row's.
8. A thumper round or impact/sticky grenade that touches nothing explodes at its hard fuse instead of vanishing; no stuck or attached round vanishes before its countdown ends.
9. Grenade launcher rounds, bouncy grenades, discs, bullets, shuriken, rail slugs, balls and mines behave as before (their existing tests pass unchanged).
10. A joined client sees a remote player's sticky round ride on its target (not fly on through it) until it explodes.
11. `k_snapshot_format_version` is bumped; `bazel test //...` and `scripts/dependency-graph.sh --check` pass.

## Test contract

- `contactRule`, over each behavior class (use a weapon of each: `k_disc_launcher_s` impact; `k_grenade_launcher_s` bouncy with fuse; `k_ball_launcher` bouncy without fuse; `k_grenade_sticky_explosive` and `k_impaler_ex_s` sticky; `k_mine_explosive` hover): the flags per the table; bouncy with fuse at `age = bounce_window - 1 tick` bounces with no proximity, at `age = bounce_window` does not bounce and has the row's proximity radius; bouncy without fuse bounces at any age with no proximity; `hard_fuse_due` false one tick before the row's `hard_fuse`, true at it, false for a `k_stuck` round and for a hover mine; a weapon without `Fuse` never has `hard_fuse_due`. Boundaries are expressed through the row's values (`extension<weapon::Fuse>(w)->…`), never literals.
- `stepProjectile` per class, one projectile against a flat floor or a wall of a `testing/map_fixtures.hpp` map: impact → `should_despawn` on the contact tick; bouncy inside window → reflected, not despawned; bouncy past window → despawned on contact; sticky → `motion == k_stuck`, velocity zero, `armed_remaining_ns` equal to the row's `fuse_after_impact`, position frozen on later ticks, `should_despawn` exactly `fuse_after_impact` later (±1 tick); a sticky weapon row with no `fuse_after_impact` is not required (none exists), do not construct one.
- `resolveProjectileCollisions` with one agent: impact round → damage event and despawn; sticky round → damage event, `motion == k_attached`, `attached_agent` the agent, one `AttachEvent` in `attach_out`; the same round on the next call is not hit again (no second damage event); a stuck round sitting inside an agent's capsule produces no damage event; a bouncy grenade past its window within its proximity radius despawns without touching; a pair of a `k_stuck` explosive round and a free bullet crossing it despawn both; a `k_stuck` round and a free non-small round crossing it leave the stuck round's position and velocity unchanged.
- `carryAttachedProjectiles`: attached round follows an agent that moved (position = agent position + offset, velocity = agent velocity); agent missing → `k_free`, same position/velocity, countdown unchanged; agent with `armor <= 0` or `spawn_hold_remaining_ns > 0` → detached; non-attached rounds untouched.
- `isProjectileExpired`: a free round past lifetime is expired; a `k_stuck`, a `k_attached` and a free round with `armed_remaining_ns > 0`, all past lifetime, are not; infinite lifetime never.
- `stepWorld` smoke: agent A fires an ex-tip impaler at agent B standing on a flat map. B takes the direct hit; over the next ticks the round's position tracks B as B walks; exactly one `ExplosionEvent` follows one `fuse_after_impact` later, at B's position then. Second smoke: the same, but B is killed (armor set to 1 before a second shot) after the attach and before the fuse ends: on the tick after B is pruned the round is `k_free`, its z then decreases tick by tick, it reaches `k_stuck` on the floor, and its `ExplosionEvent` comes one `fuse_after_impact` after the attach tick (±1 tick).
- Table (compile-time, in `fuse.hpp`): every hard-fused row outlives its hard fuse.
- Reconstructor: a tracked remote sticky round receiving `k_attach` follows the supplied agent across `step` calls; without the event it would keep flying (do not test that negative); `NetGameEvent` round-trips `attached_agent`/`attach_offset` through encode/decode for every kind.
- Serialization: a world with a `k_attached` round round-trips; a motion byte `>= k_projectile_motion_count` is rejected.
- Must not test: fuse durations, lifetimes, radii as literals; the mortar's or ex-tip's numbers themselves (compare to the row).

## Playtest steps

Settings: `./play --host`, second client joins via `--connect 127.0.0.1`; practice map; bots on.
1. Medium suit, medium ex-tip impaler: shoot a wall → the bolt stays about half a second, then a small blast at the wall. Shoot a walking bot → hit marker, the bolt rides on the bot, the blast follows it half a second later. Wrong: blast at the original hit point after the bot walked away, or an immediate blast.
2. Same on the joined client's screen, shooting the host's body: the bolt rides on the target there too. Wrong: the bolt flies on through the target and a blast appears somewhere else.
3. Arm: sticky explosive grenade. Throw at a bot → it rides on the bot and explodes after about 2 s. Kill the bot while the grenade rides on it → the grenade drops and explodes on the ground at the 2 s mark. Wrong: the grenade stays in mid-air, teleports, or never explodes.
4. Heavy suit, mortar: the shell bounces around for about 2 s before any contact sets it off (was 0.5 s). Over-corrected: it never explodes on contact.
5. Thumper fired straight up at high angle into open sky: it explodes in the air after about 5 s. Wrong: it vanishes without a blast.
6. Plain impaler at a wall: the bolt vanishes on contact (as before). Stuck bolts drawn with a wrong orientation (ex-tip) are the known polish item, not a defect.
7. A sticky grenade already stuck on a wall: walking into it no longer sets it off; it explodes on its timer.

## Sequencing

Every step builds and passes `bazel test //...` on its own.

1. Table: impaler behaviors, ex-tip and mortar `Fuse` rows, 6 s lifetimes, the `static_assert` (the new rows are not read yet except the lifetimes).
2. `ContactRule`/`contactRule`; rewrite `stepProjectile`/`resolveProjectileCollisions` dispatch on it; lifetime exemption; blast push only for free rounds; stuck rounds out of the agent/proximity passes; delete the chassis/fuse types and the CRTP fuse members; migrate tests that read them to `extension<weapon::Fuse>`.
3. Attach: `k_attached`, the two fields, the attach in `resolveProjectileCollisions` (+ `attach_out`), `carryAttachedProjectiles` in `stepWorld`, detached countdown, serialization, version bump.
4. `AttachEvent`, `NetEventKind::k_attach`, `NetGameEvent` fields and codec, reconstructor `ingest`/`step(agents)`, session call sites.

Runs after PLAN-projectile-weapon-identity; before PLAN-flag-as-projectile. Must not run in parallel with PLAN-client-actions (`world_step.cpp`, `sync/serialization.*`, `net/*`, `client/*`, `app/session.*`); if PLAN-client-actions Phase 3 lands first, step 4 edits `net/game_events.*` instead of `net/reliable_events.*`.

Docs (orchestrator, on landing): STATUS "Weapons" gains an "Impact behaviors" paragraph with the contact-rule table; PLAYTEST from the steps above; ISSUES "Impaler leftovers" (a) note: ex-tip stuck/attached pose uses the fallback axis; new ISSUES follow-ups: CRTP projectile classes duplicate the body table; rounds stuck on a destroyed deployable stay in the air.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
