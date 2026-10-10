# Uneven teams and spawn-funnel leftovers

Area: server/modes
Where: join funnel, assignTeam; world/spawn_zone.hpp SpawnPickRefusal; k_bot_spawn_separation_mm; drawSpawnExclusionRing

Uneven teams and spawn-funnel leftovers. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Nothing enforces even teams: The join funnel lets any number of players pick any team, so a tdm can run 5v1. Needs an answer before tdm/ctf are played seriously: a soft "teams are uneven" nag up to refusing a join that worsens the balance; a refusal has to be server-authoritative.
- [ ] (b) Spawn-funnel remaining by-design items: Remaining by-design items to revisit if wanted: `SpawnPickRefusal` in `world/spawn_zone.hpp`, the `k_bot_spawn_separation_mm` (2 m) addition, and `drawSpawnExclusionRing`'s orthographic assumption.
