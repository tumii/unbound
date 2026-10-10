# Decide: direct-hit damage gate vs midair owner_team can disagree

Area: weapons
Where: projectile.cpp damageLands(owner, teamOfAgent(*agents, owner), ...)

The direct hit gates damage with `damageLands(owner, teamOfAgent(*agents, owner), ...)` but marks midair with the round's stored `owner_team`; for a pruned owner or a mid-flight team switch the two can disagree (it can only suppress a midair, never grant one). Decide whether the damage gate should also use `owner_team`.
