# Bullet and shuriken hits that do not kill show no impact effect

Area: render-3d
Where: `src/unbound/render/hurt_ring.hpp` (the only per-hit feedback today, ego HUD only); per-hit world effects for `weapon::isBullet` kinds and the shuriken

Sixteen chaingun hits land on a light with no spark, flinch or change on the target until it falls apart; a shuriken vanishes on contact and nothing marks the hit for about 80 ms (video 10 `c2_chaingun_m` frames 60–105, `c2_shuriken_launcher_m` frames 35–41, art critic). Damage over time is invisible to a spectator.
Done when, on a recapture of `c2_chaingun_m` and `c2_shuriken_launcher_m`, every hit is visible on the target at 764x536.
