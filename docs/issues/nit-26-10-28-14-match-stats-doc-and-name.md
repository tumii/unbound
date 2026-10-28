# Match stats: ground-mine wording and the memory-clear name

Area: rules, stats
Where: `src/unbound/rules/match_stats.hpp` (`countsForAccuracy`, `clearStatsMemoryWindows`)

- `countsForAccuracy`'s Doxygen lists ground mines under "projectile k_none"; every ground-mine row has projectile `k_mine`, so they are excluded by the `k_mine` clause. The result is the same, the stated reason is not.
- `clearStatsMemoryWindows` also empties `lives` and is used as "clear at the start of a live phase"; the name says windows only.

Done when the Doxygen names the right clause and the function's name says what it clears.
