# Decide: the ball launcher's nominal direct hit describes a stopping hit it never makes

Area: weapons
Where: `unbound/game/direct_hit.hpp` `nominalDirectHitDemand` / `nominalDirectHitImpulse`; readers `game/weapon_rating.hpp` `nominalShotDamage` / `nominalShotImpulse`, `game/loadout_stats.cpp` per-hit and knockback lines, the info page force column.

The nominal figures use the stopping contact (e = 0) for every row. A `k_ball` round never stops on an agent: it bounces with its body's restitution (about 0.9), so the real push is about (1 + e) times the shown knockback and the real damage is `bounceContactHitpoints`, not the shown per-hit figure. Before the contact rule these readouts showed 0 for the ball.

Options: the nominal figures take the bouncing contact for rows whose round bounces off agents; the readouts hide per-hit figures for bouncing rows; or accept the stopping figure as a nominal label.

Done when the developer has chosen and the readouts match the choice.
