# A reused deployable id can count an unseen enemy deployable as known

Area: visibility, spectating
Where: `src/unbound/visibility/round_knowledge.cpp` (`stepRoundKnowledge`, deployables)

An entry keeps `known` from the old entry with its id, without comparing owner and subject. A joining client gives its own predicted turret or mine the id `next_deployable_id`; when the server gives that id to an enemy's deployable placed at about the same time (within one round trip), the entry was first "own, known", and the enemy's turret or mine then counts as known although the team never found it. Round knowledge survives kill-cams and respawns, so a watcher sees it until it is destroyed. Found by reading, not reproduced.
Done when an entry whose owner or subject differs from the old one starts unknown, with a test. The rounds and explosions below it use the same rule and need the same look.
