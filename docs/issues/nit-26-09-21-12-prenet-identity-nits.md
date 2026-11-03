# Prenet nits: scores() row timing, isPresent folded id, test assumption

Area: server/modes
Where: GameHost::scores(), isPresent

`GameHost::scores()` has no row for an agent baked into the starting world until the first `tick()` (documented and pinned). `isPresent` reads true for a folded-away id (pinned).
