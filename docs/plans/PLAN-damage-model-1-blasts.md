# PLAN-damage-model-1-blasts: one blunt constant, every blast = push part + yield

Status: done (merged; kept only for the series follow-ups below, which later parts and the planner handover cite. Delete when every part exists as a plan.)

## Out of scope / follow-ups

Remaining follow-ups of the series (parts 2 to 5 have landed):

- Rename `Explosion::explosive_damage` to `yield` (with `applyExplosionForce`'s parameter and `ProjectileYieldProperties::explosion_explosive_damage`).
- Developer: `guidance/deviation-impulse-payload.md` for the "(kinetic) half damage, same knockback" row.
- Conc'd flag landing next to its carrier (open; a backlog item for the developer).
  - `applyForcedFlagDrops` runs after the blast passes and gives the flag the carrier's post-blast velocity plus a fixed `k_flag_conc_speed_mm_s` (8 m/s) along the round's velocity. A stronger blast moves the carrier, not the gap.
  - A thrown grenade usually hits while descending, so that direction often points into the ground and the flag plants at the carrier's feet. The 250 ms owner grace covers only a flying flag.
  - With the flying share at 0.1, a 10 kg flag gets the same blast Δv per N·s as a 100 kg light, so physics alone never separates them.
  - Candidates: raise the conc speed, put an upward floor on its direction, or extend the grace to a force-dropped flag in any state.
