# Shockwave pushes on planted flags ignore map cover

Severity: low. Area: combat.

Blasts on a planted flag are scaled by `blastCoverage` over `flagCoverColumn`, but a shockwave part's `PlantedFlagPush` (`src/unbound/physics/shockwave.hpp`) enters `unearthPlantedFlags` unscaled, so a shockwave on the far side of a flag-stand wall can still unearth the flag.

Decided (plan-sized): cover-scale every shockwave push (agents, free flags, planted flags) via `blastCoverage`, after a playtest.
