# Requests of one frame apply in the session's read order

Area: shell / session threads
Where: src/unbound/app/main.cpp (`publish_requests`), src/unbound/session/local_session.cpp (`runPhysicsThread` request reads)

Main publishes every request of a frame together at frame end, and the local session reads them in a fixed order (respawn, constraint, team, suicide, release). A frame that issues a constraint and then a respawn (for example X or a backend swap leaving mouselook, then confirming a respawn) is applied as respawn first, then the stale constraint, which leaves the ego clamped to the old plane. Before, this needed two mid-frame publishes with no physics tick between them; now any such frame does it. Not reproduced; needs two such inputs in one frame.

- [ ] Decide whether requests carry an issue order the session honours, or whether a respawn supersedes a constraint issued earlier in the same frame.
