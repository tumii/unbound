# PLAN-buckler-dome-hit: rounds hit the buckler's drawn half dome

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-18.md ("but: change the hit volume to be the drawn semi-sphere (i.e., a shield can be hit if the person holding it would not be)")
Concept sources: guidance/unbound - numbers - weapons.csv row 50 "buckler, no dmg, but absorbs frontal dmg at cost of energy"; guidance/unbound - weapons - public summary.csv row 19 "energy-based shield that can absorb some frontal damage at the cost of energy". No deviation file.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Today the buckler blocks only rounds that hit its wielder's capsule from the front: a round passing 30 cm beside the body flies through the drawn shield. After this plan a blocking buckler's half dome is part of the wielder for rounds. A round that touches the dome's curved front surface hits it there, exactly as it would hit the body (stop, explode or bounce, with the direct-hit push), and its damage is always paid by the buckler's energy. With PLAN-buckler-old-visuals the drawn half dome and the hit volume are the same shape.

Decided with the developer: a dome hit is "like a body hit" (impulse, bounce and stick rules unchanged, at the dome surface). Explosions, shockwaves, melee, grapple and lasers keep today's rules.

## Scope

- In:
  - the dome geometry moves into a sim-visible leaf (`unbound/kinematics/buckler_dome.hpp`);
  - a pure swept-sphere-vs-dome-cap test in physics;
  - `resolveProjectileCollisions` treats a blocking buckler's dome cap as an extra hit surface of its wielder.
- Out:
  - splash and explosion damage and shockwave parts (keep the half-space rule `bucklerCovers` at the capsule centre);
  - melee, grapple hooks, the laser ray, flags (flying flags pass agents and domes alike);
  - the drawing (PLAN-buckler-old-visuals);
  - the first-person view dome;
  - ISSUE 26-11-09-09: its sim side is solved here (a blocked round stops at the dome); the orchestrator closes it with a shot after both buckler plans land.

## Current state

- `unbound/kinematics/buckler.hpp`: `bucklerUp`, `bucklerBlocking(state, now)` (after `k_buckler_setup` = 200 ms, game/buckler.hpp), `bucklerCentreMm(state)` (feet + capsule height / 2), and `bucklerCovers(state, toward_source_mm)` (`dot(aimDirFromViewAngles(state), toward_source) > 0`, length at least 1 mm). Target `//unbound/kinematics:buckler`: 430 dependents, so it is not edited.
- `animation/buckler_pose.hpp` (presentation, 3D only; physics may not depend on animation): `k_buckler_dome_margin_scale = 1.1` and `bucklerDomeRadius(suit) = suitCapsule(suit).heightMm() / 2 * 1.1`. `bucklerDomeShell` / `bucklerFullDomeShell` give centre `bucklerCentreMm`, pole `aimDirFromViewAngles(state)` (the committed look) and that radius. Capsules from `suitCapsule`: light r 300 / h 1800, medium 500 / 2000, heavy 700 / 2200 (probe launch-wall-1 printout), so dome radii are 990 / 1100 / 1210 mm.
- `physics/projectile.cpp` `resolveProjectileCollisions` (contract projectile.hpp:~600-690):
  - builds per-agent capsules at tick start and end (projectile.cpp:770-789) and, per free round, picks the earliest `sweptSphereCapsuleOverlap` hit among agents, skipping the owner for `k_owner_collision_grace` (projectile.cpp:845-875);
  - then stops the round at `hit_t` and applies either a bounce (`resolveBodyCollision`, `bounceContactHitpoints`) or a direct impulse (`directImpactImpulse`, `directImpactHitpoints`) along the contact normal;
  - then, when `damageLands`, calls `applyFrontalDamage(agent, damage, toward_shooter_mm = -impact_velocity, now)` (physics/buckler_block.hpp). That one raises a `BucklerBlockEvent` when it absorbed anything (projectile.cpp:875-930).
  Sticky rounds attach and impact rounds despawn by the same path.
- `applyFrontalDamage` blocks when `bucklerBlocking && bucklerCovers(state, toward_source)`.
- `explosion.cpp:102` and `shockwave.cpp:155` call `applyFrontalDamage` with their own source directions (unchanged here).

## Design

- New leaf `unbound/kinematics/buckler_dome.hpp` (`//unbound/kinematics:buckler_dome`, deps `:buckler`, `:suit`):
  - `k_buckler_dome_margin_scale` and `bucklerDomeRadius(suit)` move here verbatim from `animation/buckler_pose.hpp`, same names, same namespace;
  - `animation/buckler_pose.hpp` includes the new header and drops its own copies. Its callers are unchanged. `//src/unbound/animation:buckler_pose` gains the dep.
  - The dome is sim-visible geometry from now on (STATUS: sim-visible geometry changes the kernel hash).
- New leaf `src/unbound/physics/buckler_dome_hit.hpp/.cpp` in `//src/unbound/physics:sim`: `sweptSphereDomeEntry(...)`. In the dome's moving frame, the relative path `q(t) = (round_prev - centre_prev) + t * ((round_now - centre_now) - (round_prev - centre_prev))`, t in [0, 1]. Entry is the smallest t where `|q(t)| = R + r` (R dome radius, r round radius), only when `|q(0)| > R + r` (the round starts outside the ball). It counts only when `dot(q(t), pole) > 0` (the front cap). It returns `t` and the outward normal `q(t) / |q(t)|`. The flat face is not a hit surface.
- `resolveProjectileCollisions`, per free round, per agent `a` with `bucklerBlocking(agent, now)` and not skipped by the owner grace (the same rule as its capsule), adds a candidate `sweptSphereDomeEntry(prev, pos, round radius, centre_prev, centre_now, bucklerDomeRadius(suit), aimDirFromViewAngles(agent))`. Here `centre_prev` and `centre_now` are the capsule centres the pass already builds (feet + h/2 at `prev_position` and `position`). The earliest candidate over every agent's capsule and dome wins (equal `t`: the dome).
- A dome win is the same agent hit as a capsule hit: the same stop at `t`, the same bounce or impulse branch with the dome's normal and zero penetration, the same sticky attach (offset at the dome point), the same `damageLands` gate. The only difference: `applyFrontalDamage` gets `toward_source_mm = normal * 1000` (the outward cap normal, always in the covered half), so the buckler pays whatever direction the round came from. A capsule win is unchanged (today's `-impact_velocity` source).
- Server and client run the same `stepWorld`; there is no mirror. The `BucklerBlockEvent`, block sound, hit marker and flash follow from `applyFrontalDamage` as today.
- Numbers: none new (radius 1.1 x half the capsule height, already the drawn dome's).

### Public API sketch

```cpp
// unbound/kinematics/buckler_dome.hpp
// The raised buckler's dome as the simulation and the drawing share it: a half ball in front of
// its wielder, centred on the capsule centre, facing the committed look.
namespace unbound {

/// \brief The dome's radius over half the suit capsule's height: 1.1.
inline constexpr double k_buckler_dome_margin_scale = 1.1;

/// \brief The dome's radius for `suit`: `suitCapsule(suit).heightMm() / 2 *
///   k_buckler_dome_margin_scale`. Larger than half the capsule's height, so every point of the
///   capsule lies within it of the capsule's centre (`bucklerCentreMm`). Pure.
/// \pre `suit` valid.
[[nodiscard]] inline Length bucklerDomeRadius(suit::SuitType suit);

}  // namespace unbound
```

```cpp
// src/unbound/physics/buckler_dome_hit.hpp

/// \brief Where a round's swept sphere first touches a buckler dome's curved front surface.
struct DomeEntry {
    double t = 0.0;        ///< fraction of the tick's segment, in [0, 1]
    Vec3<double> normal;   ///< unit, outward from the dome centre at the touch
};

/// \brief The first touch of a sphere of radius `round_radius` moving from `round_prev` to
///   `round_now` on the front cap of a dome of radius `dome_radius` whose centre moves from
///   `centre_prev` to `centre_now` over the same tick, facing `pole`.
/// \pre `pole` unit; `round_radius >= 0`; `dome_radius > 0`.
/// \detail Relative path `q(t) = (round_prev - centre_prev) + t * ((round_now - centre_now) -
///   (round_prev - centre_prev))`. nullopt when `|q(0)| <= dome_radius + round_radius` (the
///   round starts inside or touching the ball), when `|q(t)|` never reaches that sum for t in
///   [0, 1], or when at the smallest such t `dot(q(t), pole) <= 0` (the touch is on the back
///   half; the flat face is not a surface). Otherwise `{t, q(t) / |q(t)|}`. Both centres moving
///   by the same vector as both round points gives the same result. Pure.
[[nodiscard]] std::optional<DomeEntry> sweptSphereDomeEntry(
    Vec3<Length> const& round_prev, Vec3<Length> const& round_now, Length round_radius,
    Vec3<Length> const& centre_prev, Vec3<Length> const& centre_now, Length dome_radius,
    Vec3<double> const& pole);
```

`resolveProjectileCollisions`' Doxygen (physics/projectile.hpp) gains:

```cpp
/// \detail Buckler dome: an agent with `bucklerBlocking(agent, now)` also offers its dome's front
///   cap (`sweptSphereDomeEntry` with the capsule centres at tick start and end, radius
///   `bucklerDomeRadius(suit)` (kinematics/buckler_dome.hpp) and pole
///   `aimDirFromViewAngles(agent)`). The owner grace applies to it as to the capsule. Every
///   round that can hit a capsule here can hit a dome. The earliest touch over all capsules and
///   domes wins, a dome on a tie. A dome touch is that agent's hit at the touch point with the
///   cap's outward normal and no penetration: stop, bounce, impulse, attach and damage exactly as
///   a capsule hit, except that `applyFrontalDamage` receives that normal (times 1000 mm) as
///   `toward_source_mm`, so the buckler takes the damage whatever the round's direction.
```

### Blast radius

- New `//unbound/kinematics:buckler_dome` (0 dependents before this plan).
- `animation/buckler_pose.hpp` (moves two declarations out): `//src/unbound/animation:buckler_pose`, 30 dependents.
- New `physics/buckler_dome_hit.hpp/.cpp`, plus `projectile.hpp` (Doxygen) and `projectile.cpp`: `//src/unbound/physics:sim`, 280 dependents, API-stable.
- Size: 7 files plus 3 BUILD edits, 3 modules (kinematics, animation (two lines), physics), about 70 coder turns.

### Derived data

- Kernel identity hash: changes only if its scenario has a blocking buckler with a round passing its dome. If `kernel_identity_test` fails, the coder updates the hash in the test and says so in the commit message; the orchestrator updates STATUS's version block.
- Snapshot format: no new state (the dome derives from existing fields). Replays: old recordings replay with the new rule, which is acceptable in dev. Maps and hold tables: untouched.
- Relation tests: `animation/buckler_pose_test` pins "every point of the capsule lies within the dome radius" and the dome/`bucklerCovers` half agreement. Both must still pass unmodified (the radius is the same expression).

## Acceptance criteria

- `k_buckler_dome_margin_scale` and `bucklerDomeRadius` live only in `unbound/kinematics/buckler_dome.hpp`; `animation/buckler_pose.hpp` includes it.
- `sweptSphereDomeEntry` exists with the Doxygen above.
- For every suit, a blocking wielder facing +x and a chaingun round crossing in front of it on a line at the capsule centre's height, offset sideways by `(capsule radius + dome radius) / 2` (it misses the body and enters the dome's front cap; light 645, medium 800, heavy 955 mm from those radii): the round ends at the dome surface (distance from the centre within 1 mm of dome radius + round radius). A `BucklerBlockEvent` names the wielder, the wielder's armor and shield are unchanged, and its energy is lower.
- The same round with the buckler down, or during the setup: flies past, no event.
- A round from behind on the same lateral line, crossing the flat face from the back: no dome hit.
- Splash damage and melee against a buckler behave exactly as before (existing buckler tests pass unmodified).

## Test contract

`sweptSphereDomeEntry`:
- Head-on along `-pole` from outside: t where the distance equals R + r; normal = pole.
- Grazing the cap tangentially: hit at the tangent t. Passing 1 mm outside R + r: nullopt. 1 mm inside: hit.
- Touch exactly on the rim plane (`dot = 0`): nullopt. Just in front (dot slightly positive): hit.
- Start inside the ball: nullopt.
- From behind: nullopt.
- Moving dome: round at rest, the dome's centre moving onto it: hit with the relative-motion t.
- Translation invariance: all four points shifted by one vector give the same result.
- Precondition violations (non-unit pole, negative radius): undefined, not tested.

`resolveProjectileCollisions` with a dome (physics test beside `buckler_block_test.cc`):
- Every suit, the lateral-offset chaingun case of the acceptance criteria: stop at the dome, `BucklerBlockEvent`, energy spent equals `bucklerBlock(damage, energy).energy_spent` for that hit's damage, armor and shield unchanged.
- A round from the side hitting the cap near the rim at an angle whose `-velocity` lies outside `bucklerCovers`: still blocked (the cap normal is the source).
- Owner's own round fired from inside the dome: passes out (start inside), no self-block.
- A bouncing round (`k_grenade_bouncy_explosive` before arming) bounces off the dome: velocity along the outward normal after the tick.
- Two agents, a round passing a dome first and then the other agent's capsule: the dome wins.
- With the buckler down: today's result (no dome).

Smoke (stepWorld): a bot wielder with the buckler raised past its setup, a shooter firing a chaingun burst along the lateral-offset line. Every round despawns at the dome surface, `WorldStepEvents::buckler_blocks` holds one event per hit, and the wielder's armor never drops while its energy covers the hits.

Do not test: damage values, energy cost constants, the 1.1 scale's value.

## Playtest steps

- P-WPN-83 Buckler hit volume (`./play --host`, a buckler in your melee slot, `/force bot spawn 0 1`, a chaingun bot shooting at you; then a second client shooting at you with disc and chaingun). Raise the buckler and side-step so the shots pass just beside you, inside the drawn dome. Correct: the dome flashes, tracers end on the dome surface, your energy drops, your health and shield do not. Turn your back: shots hit you. Wrong: rounds pass through the drawn dome beside you. Over-corrected: shots from behind or from the side behind your shoulder line are blocked.

## Sequencing

1. `unbound/kinematics/buckler_dome.hpp` with the moved constant and radius; `animation/buckler_pose.hpp` includes it and drops its copies; BUILD deps (`kinematics: the buckler dome's radius is sim-visible geometry`). Green, no behaviour change.
2. `physics/buckler_dome_hit.hpp/.cpp` and its BUILD entry (`physics: sweptSphereDomeEntry`). Nothing calls it yet; green.
3. `resolveProjectileCollisions` offers the dome; the Doxygen; any kernel hash update (`physics: rounds hit a blocking buckler's dome`).

Parallel with PLAN-buckler-old-visuals (render). Both touch `animation/buckler_pose.hpp`, this plan two declarations and the visuals plan one comment line; the merge is trivial. Kernel hash: see PLAN-launch-clearance's note; whichever of the sim plans lands later re-runs `kernel_identity_test`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (existing dome radius; capsule sizes from the probe printout).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] The geometry is a closed-form sphere test with the existing dome; its relation tests already exist (buckler_pose_test). No probe needed.
- [x] Playtest ID free (P-WPN-83); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md (physics -> kinematics, animation -> kinematics, both allowed).
- [x] Blast radius filled in; three modules, one of them two lines.
- [x] Simulation invariants hold (pure, deterministic; no new state).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
