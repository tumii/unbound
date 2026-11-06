# PLAN-damage-model-3a-yields-and-contact: direct-hit yields in the weapons table, one contact function in game

Status: ready
Pair: low (four files, additive only, no sim, wire or threading change, every value decided)
Backlog source: docs/backlog/playtest-findings-11-04.md, "gameplay tuning" (impulse grenade item), and the damage model series decided with the developer (`PLAN-damage-model-handover.md`, part 3).
Concept sources: `guidance/unbound - movement.csv` row `,general,"everything modeled in terms of forces, impulses, friction etc. no bandaids/artificial limits, no ""unphysical"" transitions"` (one contact rule for every two-body contact). `guidance/unbound - weapons - public summary.csv` row `,shuriken launcher,"disc projectile (straight trajectory, medium+ velocity); available with or without explosive payload; first does good direct-hit damage, but has no splash, latter has medium splash (direct hit gives medium extra damage); single-shot; medium reload; best alround",`. No `guidance/deviation-*.md` touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

**Runs after `PLAN-damage-model-2-round-masses.md` has landed** (both edit `unbound/common/weapon/weapon_description.hpp`; this plan's tests read `weapon::roundMass`, and its numbers assume part 1's κ = 1/16 hp per N·s).

Part 3 of the damage model series is split in three plans (developer decision):
- **3a (this plan):** the shared data and the rule, no behaviour change: `Firing::hit_yield` in the weapons table (894 dependents, one small additive step) and `game/contact.hpp`, read by nothing in production yet.
- **3b:** direct hits, bouncing contacts and deployable hits use the contact rule plus the yield; the weapon rating, the TTK model and `info_stats` follow. Sim change, kernel hash.
- **3c:** delete `Firing::hit_impulse`, unread after 3b.

Developer decisions (planning sessions):
- Every weapon damage is a push part plus a yield. "All projectiles' direct hit push shall come from the same collision rules as player-player and player-geometry (infinite mass)."
- One contact rule for every two-body contact: `J = μ (1 + e) w`, with μ the reduced mass and w the normal closing speed. Each body takes `κ μ (1 + e) max(0, w - w_safe)` hitpoints, with w_safe = 15 m/s, a dead zone on the closing speed.
- A round that ends its flight on the target has e = 0. The push uses the **normal component** of the closing velocity only (developer, this session: "Normal component only").
- Yields: chaingun and shotgun 31, pistol 53, "Rail … yield to 250, slight increase in dps from playtesting okay", "Impaler yields should stay their round numbers, the +2 from impact are fine" (400; ex-tip 50), shuriken S / M / L 635 / 795 / 950 ("As long as it does not one shot under 150 delta v it is fine").

## Goal

Put the yields the developer chose into the weapons table and the contact rule into one pure function. Plan 3b can then switch the simulation over inside `game` and `physics` without touching the header most of the tree includes. Nothing a player sees changes in this plan.

## Scope

- In:
  1. `weapon::WeaponDescription::Firing::hit_yield` (hitpoints, `double`, default 0) in `unbound/common/weapon/weapon_description.hpp`, set on the 17 direct-hit rows of `unbound/common/weapon/weapons.hpp` per the Numbers table, with two `static_assert` invariants.
  2. New `unbound/game/contact.hpp` (target `//unbound/game:contact`): `k_contact_safe_speed`, `reducedMass`, `contactImpulse`, `contactHitpoints`.
- Out:
  - Any reader of `hit_yield` or of `contact.hpp` in production (3b). `hit_impulse` stays as it is and stays read (3c deletes it).
  - `physics/impact_damage.hpp` `k_impact_safe_speed` (same 15 m/s, crash rule): part 4 moves crashes and landings onto `contact.hpp` and deletes it.
  - Melee (part 5).

## Current state

Read on main at `9e57e04` (parts 1 and 2 landed; kernel hash `0x7a0520dae15194a9`).

- `unbound/common/weapon/weapon_description.hpp:29-41`: `struct Firing { bool automatic; U8 pellets; MomentumF64 hit_impulse; DamageProfile profile; }`. `hit_impulse` is "Momentum a penetrating direct hit delivers when it strikes at `launch_speed`".
- `unbound/common/weapon/weapons.hpp`: the 17 rows with `hit_impulse > 0`. Bodies and launch speeds:
  - `k_pistol` (line 86): 55 N·s, body `k_bullet_light`, 833'333 mm/s.
  - `k_shotgun` (100) and `k_chaingun_s/m/l` (167, 182, 197): 33 N·s, `k_bullet_light`, 833'333 mm/s.
  - `k_wrist_crossbow` (140) and `k_impaler_s/m/l` (290, 305, 320): 400 N·s, `k_bolt`, 104'167 mm/s.
  - `k_wrist_crossbow_ex` (153) and `k_impaler_ex_s/m/l` (335, 350, 365): 50 N·s, `k_bolt`, 104'167 mm/s.
  - `k_shuriken_launcher_s/m/l` (250, 263, 276): 665 / 831 / 998 N·s, `k_disc`, 138'889 mm/s.
  - `k_railgun` (444): 252 N·s, `k_rail_slug`, 5'000'000 mm/s.
  - Invariant at line 747 `everyHitImpulseRowLaunchesRounds`: `hit_impulse > 0` implies `launch_speed > 0` and `pellets > 0`.
- After part 2: `weapon::roundMass` (`unbound/common/weapon/round_mass.hpp`) gives bullets 0.04 kg, the bolt 0.3 kg, the rail slug 0.1 kg, shuriken S / M / L 4 / 5 / 6 kg.
- `unbound/game/damage.hpp` (`//unbound/game:damage`, deps `:speed_lance`, `//unbound/common:units`, `//unbound/common:weapon`): `bluntHitpoints(MomentumF64)` is `constexpr`, `k_hitpoints_per_newton_second * J[N·s]`, 0 for J <= 0; κ = 0.0625 after part 1.
- `src/unbound/physics/collision.cpp:355-366` `resolveBodyCollision(&v_a, m_a, &v_b, m_b, n, e)`: `w_n = dot(v_a - v_b, n)`; returns when `w_n >= 0`; else `J = -(1 + e) w_n / (1/m_a + 1/m_b)`, `v_a += n J / m_a`, `v_b -= n J / m_b`. That is `μ (1 + e) w` with `w = -w_n`: the contact function's impulse, already in the sim.
- `src/unbound/physics/impact_damage.hpp:22`: `k_impact_safe_speed = 15.0 * m / s` (the crash dead zone, on the impulse per mass).
- `unbound/common/units.hpp`: `Speed` is m/s `F64` (line 53), `KilogramF64` (29), `MomentumF64` (68).
- `unbound/game/shield.hpp:13`: `k_shield_max_hitpoints = 500`. `unbound/game/armor_hit.hpp` `splitArmorHit`: shield first, unreduced; overflow minus the suit's `armor_damage_reduction` on armor. `unbound/game/weapon_ttk.hpp` `killHitpoints(suit)` = shield max + armor (a fresh light: 1000).
- Issue `high-26-11-03-02-decide-shuriken-l-one-shot.md`: decided by the yields here; closed by 3b, when the simulation uses them.

## Design

One new header-only target in `game` (`//unbound/game:contact`, deps `:damage`, `//unbound/common:units`); game depends on common only (MAP), no new cross-module edge. No wire or snapshot change.

### Numbers

`hit_yield` per row (source: developer). Total = κ·μ·(w − 15 m/s) + yield, derived for a light (100 kg) at rest hit head-on at launch speed, with κ = 1/16 and μ = m·100/(m + 100). It shows what 3b will deal; nothing in this plan computes it at run time.

| Rows | Round mass | μ vs light | Push part (hp) | `hit_yield` | Total (today) |
|---|---|---|---|---|---|
| `k_shotgun`, `k_chaingun_s/m/l` | 0.04 kg | 0.03998 kg | 2.05 | 31 | 33.05 (33) |
| `k_pistol` | 0.04 kg | 0.03998 kg | 2.05 | 53 | 55.05 (55) |
| `k_railgun` | 0.1 kg | 0.0999 kg | 31.12 | 250 | 281.1 (252) |
| `k_wrist_crossbow`, `k_impaler_s/m/l` | 0.3 kg | 0.2991 kg | 1.67 | 400 | 401.7 (400) |
| `k_wrist_crossbow_ex`, `k_impaler_ex_s/m/l` | 0.3 kg | 0.2991 kg | 1.67 | 50 | 51.7 (50) + blast |
| `k_shuriken_launcher_s` | 4 kg | 3.846 kg | 29.78 | 635 | 664.8 (665) |
| `k_shuriken_launcher_m` | 5 kg | 4.762 kg | 36.87 | 795 | 831.9 (831) |
| `k_shuriken_launcher_l` | 6 kg | 5.660 kg | 43.83 | 950 | 993.8 (998) |
| every other row | | | | 0 | |

The one-shot contract that fixes the shuriken L yield: a fresh light dies from one instance of `llround(d) >= 1001` (500 shield, then 500 armor after a reduction of 1). `950 + κ·5.660·(w − 15) >= 1000.5` needs `w >= 157.7 m/s`. So no row's single direct hit kills a fresh light at a closing speed of 150 m/s or less. The stricter `d < killHitpoints(light) = 1000` used by `NoShotOfAnyRowButTheMortarKillsAFreshLightInOneHit` holds up to w = 156.3 m/s.

`k_contact_safe_speed` = 15 m/s (source: developer; the same value as the crash dead zone `k_impact_safe_speed`). With it, a 10 m/s run into a wall and a jump landing (about 4.5 m/s) deal 0 (part 4).

### Public API sketch

`unbound/common/weapon/weapon_description.hpp`, in `struct Firing` after `hit_impulse`:

```cpp
        /// @brief The yield of a direct hit: flat hitpoints one round of this row deals when it
        ///        ends its flight on a target, on top of the push part of the contact (the contact
        ///        rule, unbound/game/contact.hpp). >= 0; > 0 only on rows that launch rounds
        ///        (checked in weapons.hpp). 0 for rows whose rounds only push (discs, grenades,
        ///        the mortar, the ball) and for rows that fire nothing.
        double hit_yield = 0.0;
```

`unbound/common/weapon/weapons.hpp`: each of the 17 rows gets `.hit_yield = <value>` inside its `.firing = {...}` (designated-initializer order: after `.hit_impulse`, before `.profile`). Invariants next to `everyHitImpulseRowLaunchesRounds`, same style:

```cpp
consteval bool everyHitYieldRowLaunchesRounds();   // hit_yield > 0 implies launch_speed > 0 and pellets > 0
consteval bool everyHitYieldIsNonNegative();       // hit_yield >= 0 on every row
static_assert(detail::everyHitYieldRowLaunchesRounds(),
              "every row with hit_yield > 0 has launch_speed > 0 and pellets > 0");
static_assert(detail::everyHitYieldIsNonNegative(), "hit_yield >= 0 on every row");
```

`unbound/game/contact.hpp` (new; `cc_library(name = "contact", hdrs = ["contact.hpp"], deps = [":damage", "//unbound/common:units"])` in `unbound/game/BUILD.bazel`, package default visibility):

```cpp
// The contact rule shared by every two-body contact: a round on an agent or a deployable, an agent
// on an agent, an agent on terrain. Pure functions of the bodies' masses, the restitution and the
// normal closing speed.
namespace unbound {
inline namespace game {

/// \brief Normal closing speed up to which a contact deals no hitpoints: 15 m/s.
/// \detail A dead zone on the closing speed of the contact, not on either body's velocity change:
///   a walk or run into a wall and an ordinary jump landing cost nothing. It does not reduce the
///   push (`contactImpulse`).
inline constexpr Speed k_contact_safe_speed = 15.0 * m / s;

/// \brief The reduced mass of two bodies that meet, `a·b / (a + b)`; 0 when either is 0.
/// \pre `a >= 0` and `b >= 0`. Violated: undefined.
/// \detail Symmetric, never more than the lighter mass, and it tends to the lighter mass as the
///   other grows. Against an immovable body (terrain, a deployable) the moving body's own mass is
///   the reduced mass: callers pass that mass directly instead of calling this. Pure, constexpr.
[[nodiscard]] constexpr KilogramF64 reducedMass(KilogramF64 a, KilogramF64 b);

/// \brief Momentum each of two bodies receives in a contact, in opposite directions along the
///   contact normal: `μ·(1 + e)·w` for a normal closing speed `w > 0`, 0 for `w <= 0` (the bodies
///   do not approach).
/// \pre `reduced_mass >= 0`; `0 <= restitution <= 1`. Violated: undefined.
/// \detail `e = 0` for a round that ends its flight on the target (it despawns, sticks or
///   explodes there); the round body's `ProjectileDescription::restitution` for a round that
///   bounces off; `k_impact_bounce_fraction` (physics/constants.hpp) for agents. Equals the impulse
///   `resolveBodyCollision` (physics/collision.hpp) applies to two finite bodies. Linear in
///   `reduced_mass`, in `1 + restitution` and in `w`. No dead zone. Pure, constexpr.
[[nodiscard]] constexpr MomentumF64 contactImpulse(KilogramF64 reduced_mass, double restitution,
                                                   Speed closing_speed);

/// \brief Unrounded hitpoints each of the two bodies takes from a contact (the push part of a
///   contact's damage): `bluntHitpoints(μ·(1 + e)·(w − k_contact_safe_speed))` for
///   `w > k_contact_safe_speed`, else 0.
/// \pre as `contactImpulse`.
/// \detail Both bodies take the same hitpoints; the lighter one loses the larger share of its
///   armor. For `w > k_contact_safe_speed` it equals
///   `bluntHitpoints(contactImpulse(μ, e, w)) − bluntHitpoints(contactImpulse(μ, e,
///   k_contact_safe_speed))`. Non-decreasing in `w`; linear in `reduced_mass` and in
///   `1 + restitution`. A row's yield (`Firing::hit_yield`) is added by the caller, not here.
///   Pure, constexpr.
[[nodiscard]] constexpr double contactHitpoints(KilogramF64 reduced_mass, double restitution,
                                                Speed closing_speed);

}  // namespace game
}  // namespace unbound
```

### Blast radius

Tree: 1212 targets.

| Header | Target | Dependents | Step |
|---|---|---|---|
| `unbound/common/weapon/weapon_description.hpp`, `weapons.hpp` | `//unbound/common:weapon` | 894 | 1 |
| `unbound/game/contact.hpp` (new) | `//unbound/game:contact` (new) | 0 | 2 |

Step 1 is the only edit to the shared header, additive (a defaulted field and new rows' values), so no dependent changes. Expected size: 4 files (3 edited, 1 new), 2 modules (`common`, `game`), about 20 coder turns (one full rebuild).

### Derived data

None changes. No sim reader, so the kernel hash, snapshot version, info page, rating, TTK and loadout panel are unchanged; `kernel_identity_test` must stay green without a re-pin. `docs/MAP.md` `//unbound/game` gains `contact.hpp` (orchestrator, on landing).

## Acceptance criteria

1. `Firing::hit_yield` exists with the sketched Doxygen; each of the 17 rows in the Numbers table carries its `hit_yield`; every other row has 0.
2. `weapons.hpp` has `everyHitYieldRowLaunchesRounds` and `everyHitYieldIsNonNegative` as `static_assert`s.
3. `unbound/game/contact.hpp` and its `//unbound/game:contact` target exist with the sketched declarations and Doxygen; nothing in `src/` or `unbound/` outside tests includes it yet.
4. `git diff --stat` shows no change under `src/unbound/physics/`, and `kernel_identity_test` passes unchanged.
5. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` green.

## Test contract

- `reducedMass(a, b)`:
  - equal masses: `a / 2`; symmetric: `reducedMass(a, b) == reducedMass(b, a)`;
  - `0 < a < b`: `reducedMass(a, b) < a`;
  - one mass 0 (either side): 0;
  - `b = 1e9 · a`: within `1e-6` relative of `a`;
  - a round against a suit, e.g. `reducedMass(roundMass(k_shuriken_launcher_l), describe(k_light).mass)`: less than either.
  - Negative masses: undefined; not tested.
- `contactImpulse(μ, e, w)`:
  - `w <= 0` (0 and -1 mm/s): 0;
  - `w = 1 mm/s`: `μ·(1 + e)·1 mm/s`;
  - linear in w (`f(2w) == 2·f(w)`), in μ, and `contactImpulse(μ, 1, w) == 2·contactImpulse(μ, 0, w)`;
  - μ = 0: 0;
  - two finite bodies at rest and moving apply the same momentum through `resolveBodyCollision` (a physics test may compare `m_b·|Δv_b|` with `contactImpulse(reducedMass(m_a, m_b), e, w)` within 1e-9 relative).
- `contactHitpoints(μ, e, w)`:
  - `w = k_contact_safe_speed − 1 mm/s`, `w = k_contact_safe_speed` and `w <= 0`: 0;
  - `w = k_contact_safe_speed + 1 mm/s`: greater than 0;
  - for `w > k_contact_safe_speed`: equals `bluntHitpoints(contactImpulse(μ, e, w)) − bluntHitpoints(contactImpulse(μ, e, k_contact_safe_speed))` within 1e-9;
  - non-decreasing over a sweep of w; linear in μ and in `1 + e` above the dead zone.
- `Firing::hit_yield` (table relations, not values):
  - the rows with `hit_yield > 0` are exactly `k_pistol`, `k_shotgun`, `k_chaingun_s/m/l`, `k_wrist_crossbow`, `k_wrist_crossbow_ex`, `k_impaler_s/m/l`, `k_impaler_ex_s/m/l`, `k_shuriken_launcher_s/m/l`, `k_railgun`;
  - `k_shotgun` and the three chaingun rows are equal, and less than `k_pistol`;
  - `k_wrist_crossbow` and the three plain impaler rows are equal; `k_wrist_crossbow_ex` and the three ex-tip impaler rows are equal, and less than the plain ones;
  - shuriken S < M < L.
- One-shot contract (the documented reason for the shuriken yields): for every row with `hit_yield > 0`, a closing speed `w` of 150 m/s and a light target: `llround(contactHitpoints(reducedMass(roundMass(row), describe(k_light).mass), 0, w) + hit_yield) < killHitpoints(k_light)`. The same at each row's own launch speed.
- Smoke: none at run time (nothing reads the new code). The one-shot contract above is the end-to-end check of the yields against the masses of part 2.
- Must not be tested: the literals 31, 53, 250, 400, 50, 635, 795, 950; the literal 15 m/s; κ.

## Playtest steps

None: nothing a player sees changes.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own and is one commit.

1. `unbound/common/weapon/weapon_description.hpp` (field and Doxygen) and `unbound/common/weapon/weapons.hpp` (17 row values, two invariants). Commit "weapons table: direct-hit yields".
2. `unbound/game/contact.hpp` and its target in `unbound/game/BUILD.bazel`. Commit "game: contact rule (reduced mass, impulse, hitpoints)".

Steps 1 and 2 share no file and can be done in either order. Runs after part 2. Shares no file with `PLAN-runway.md` or `PLAN-stress-host-profile.md`; touches no hash, so it can run beside a plan that re-pins it.

## Open questions

None.

## Out of scope / follow-ups

- 3b: `directImpactHitpoints` and the physics direct hits, bouncing contacts and deployable hits on `contact.hpp` plus `hit_yield`; rating, TTK and `info_stats` follow; closes `high-26-11-03-02`.
- 3c: delete `Firing::hit_impulse` and `everyHitImpulseRowLaunchesRounds`; `explosion.hpp`'s `onlyTheExTipCrossbowsExplodeAndHitDirectly` keys on `hit_yield`.
- Part 4: crashes and landings on `contact.hpp`; `k_impact_safe_speed` deleted in favour of `k_contact_safe_speed`.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (none); derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples (none); no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
