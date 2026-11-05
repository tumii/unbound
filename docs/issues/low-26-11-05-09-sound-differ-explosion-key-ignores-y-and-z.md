# SoundDiffer's explosion key ignores y and z, so two blasts at the same x in one tick sound once

Area: audio
Where: `src/unbound/session/session_sounds.cpp` (`SoundDiffer::emit`, the explosion key `toNanos(spawn_timestamp) * 31 + x_mm`)

On the predicted sound path `SoundDiffer` remembers each explosion by its spawn time and its x in mm only. Two explosions spawned in the same tick at the same x but a different y or z sound once. Rare for unrelated blasts, plausible for parts of one shot fanning out along y or two discs hitting a wall plane at the same x. Keys of different (time, x) pairs do not collide in practice (ticks are 1e7 ns apart, so the time term steps by 3.1e8, beyond any map's x range in mm). The header documents the rule and `SoundDifferTest.TwoExplosionsWithTheSameSpawnTimeAndXSoundOnce` pins it; a fix changes both.

Done when the key includes y and z (or the explosion's identity), each of two same-tick blasts at one x sounds once, and the test pins the new rule.
