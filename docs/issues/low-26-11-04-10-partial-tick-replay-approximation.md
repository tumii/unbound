# Uncovered agents replay from their predicted state on a partial snapshot tick

Area: client
Where: `src/unbound/client/game_client.cpp` (`GameClient::applySnapshot`, the uncovered-agent replay), `src/unbound/client/game_client.hpp` (`applySnapshot` `\detail`)

On an incomplete tick (`complete == false`) every agent missing from the snapshot joins the replay in its pre-call, predicted state and is put back as before afterwards. During the replay it stands at the predicted tick among agents at the snapshot tick, so its effect on covered agents and the world is unspecified: an uncovered local agent's logged shots are rejected by `action_gate.cpp` (fresh-projectile-id check, and possibly the launch-basis and fire-gate checks), so damage the local player predicted on a remote can drop out for one snapshot. The joiner's own record is not kept in part 0 by the parts codec, so the local agent is uncovered about as often as a part is lost.

Done when uncovered agents replay from a state at the snapshot tick (for example a short history of predicted states per tick), or when the joiner's own record always travels in part 0 and the remaining remote-only approximation is accepted by the developer.

Same root, presentation: the client prunes its records of predicted damage and predicted shield blocks at or below every applied snapshot's tick, also for agents an incomplete tick does not carry; when a later snapshot reveals such an agent's hit, its predicted shield block is re-stamped at the client's present (a second flash) and its damage yaw is taken from the velocity loss. Done for this part when the prune skips agents the incomplete tick does not carry.
