# A local agent seeded from the predicted history loses an in-flight own placement's deployable

Area: client
Where: `src/unbound/client/game_client.cpp` `GameClient::applySnapshot` (incomplete apply, history hit, local agent missing from the snapshot)

The predicted history holds no deployables. On an incomplete apply that lacks the local agent, in-flight actions and applied-late actions at or before S are not passed to the replay, and the start world's deployables are the snapshot's, so a predicted placement the server has not applied yet leaves `state()` until a later snapshot carries it. The session holds back snapshots that lack the local agent, so this is only reachable for a local agent that died in prediction after S; it becomes live if that hold-back is lifted.

Done when the history-hit path keeps or re-creates the local agent's predicted deployables that no snapshot carries yet, with a test on an incomplete apply that lacks the ego while a placement is in flight.
