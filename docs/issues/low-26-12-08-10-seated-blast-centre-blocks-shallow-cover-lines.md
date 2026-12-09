# A blast centre seated in a face blocks far, low cover lines

Severity: low. Area: combat.

`blastCoverage` (`src/unbound/physics/explosion_cover.hpp`) counts a line as blocked once it crosses `k_cover_min_solid_mm` of solid.
A round whose contact the path rule re-takes (`physics/projectile.hpp`) can store its centre up to `k_ground_epsilon_mm` inside the face.
From that centre a line rising Δz over a horizontal distance L crosses about 2·L/Δz mm of floor, so it counts as blocked once L ≥ 5·Δz: on a flat floor the bottom row is lost beyond about 1.5 m, the middle row beyond about 5 m.
The header's claim that a seated centre stays clear holds only for lines near the face normal.
Fix by lifting the cover-query centre off the bearing face, or by ignoring solid within the first few mm of the centre; then reword the `k_cover_min_solid_mm` brief and the `blastCoverage` detail.
Free rounds, planted and flying flags, and rope cuts use the same lines since they take map cover, so a floor-seated burst can leave them unpushed or uncut in the open too.

Decided (plan-sized): lift the cover-query centre off the bearing face by `k_ground_epsilon_mm + 1` along the contact normal (needs the normal on `Explosion`).
