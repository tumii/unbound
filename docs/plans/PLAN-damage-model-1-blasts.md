# PLAN-damage-model-1-blasts: one blunt constant, every blast = push part + yield

Status: done (merged; kept only for the series follow-ups below, which later parts and the planner handover cite. Delete when every part exists as a plan.)

## Out of scope / follow-ups

The series, each a plan of its own, in this order (decided with the developer; numbers below are decisions, to be re-verified against the code when each plan is written):

- **Part 2, round masses** (data and one helper): round mass per weapon, not per shared body.
  - Bullet body (`k_bullet_light`) 0.15 -> 0.04 kg (the projectile, not the cartridge); rail slug stays 0.1 kg.
  - Disc launcher and shuriken rounds by size: S 4, M 5, L 6 kg. `k_disc` is shared by six rows and read by render, audio and modelling switches, so prefer a per-weapon mass extension read through one `roundMass` helper over three new `ProjectileType`s.
  - Round drag is a deceleration coefficient (`air_drag` per mm, mass-free), so flight is unchanged. Blast pushes on flying rounds and the round pair pass change with mass.
- **Part 3, direct hits through the collision rule.** One contact function in `game/`, `J = μ (1 + e) w`, damage `κ μ (1 + e) max(0, w - w_safe)` + the row's yield, with:
  - μ the reduced mass, w the normal closing speed, e = 0 for a round that ends its flight on the target (despawn, stick, explode) and the body's restitution for a bouncing one;
  - w_safe = 15 m/s; push = J.
  It replaces `k_penetration_factor` and `hit_impulse` for rounds, the blunt direct-hit branch (which today damages without pushing) and the bouncing-contact rule. The closing-speed scaling of piercing damage goes (only the push part scales). Yields per hit:

  | Row | Yield |
  |---|---|
  | chaingun S/M/L, shotgun pellet | 31 |
  | pistol | 53 |
  | rail | 250 (total ~281 on a light at launch speed; the developer accepts the small dps rise) |
  | crossbow, impalers | 400 (+~2 push) |
  | ex-tip direct hit | 50 (+~2 push) |
  | shuriken S / M / L | 635 / 795 / 950 |

  The shuriken L at 950 + 0.354 * (w - 15) one-shots a fresh light (needs 1001) only from w >= 158 m/s; the developer requires no one-shot below 150 m/s. This closes issue `high-26-11-03-02`. Rating `nominalShotDamage` needs a nominal target for the push part (a light at rest at launch speed).
- **Part 4, body contacts and the ski turn.**
  - Crashes and landings use the part 3 contact function. Terrain is infinite mass and e = 0.05 for agents.
  - Head-on armor share = `0.013125 * (w - 15)`: 0 at a 10 m/s run (fixes "a heavy running into a wall gets damaged"), 50 % at 53 m/s, lethal at 91 m/s.
  - `landingHitpoints`, `landingKeptEnergyFraction` and the energy-keeping `resolveLandingVelocity` go: the contact removes the normal speed, except the 5 % bounce.
  - While ski is engaged, the ski field rotates the velocity toward the surface plane by at most `θ_ski` per tick (start 30 degrees, named constant), keeping its speed, every tick it approaches, with no speed gate. With no tangent it turns toward the ski heading. The part it does not turn hits as usual.
  - Needs a scripted probe (downhill skiing, half pipe, the tutorial courses, landings at 20 to 60 m/s) before it is ready.
- **Melee** onto push part + yield (blade 200 N·s push -> `κ * 200` + yield), so `k_penetration_factor` can go entirely (after part 3).
- Rename `Explosion::explosive_damage` to `yield` (with `applyExplosionForce`'s parameter and `ProjectileYieldProperties::explosion_explosive_damage`).
- Developer: `guidance/deviation-impulse-payload.md` for the "(kinetic) half damage, same knockback" row.
- Conc'd flag landing next to its carrier (open; a backlog item for the developer).
  - `applyForcedFlagDrops` runs after the blast passes and gives the flag the carrier's post-blast velocity plus a fixed `k_flag_conc_speed_mm_s` (8 m/s) along the round's velocity. A stronger blast moves the carrier, not the gap.
  - A thrown grenade usually hits while descending, so that direction often points into the ground and the flag plants at the carrier's feet. The 250 ms owner grace covers only a flying flag.
  - With the flying share at 0.1, a 10 kg flag gets the same blast Δv per N·s as a 100 kg light, so physics alone never separates them.
  - Candidates: raise the conc speed, put an upward floor on its direction, or extend the grace to a force-dropped flag in any state.
