# A published remote round that hides and ends in one step is never shown at its contact

Area: client (remote rounds)
Code: `src/unbound/client/remote_projectile_reconstructor.cpp`, `report_unseen` in `RemoteProjectileReconstructor::step`

A remote round already shown in flight can reach a predicted agent contact and end (a wall right behind the victim, a fuse) within the same `step()` call. It is removed before the output loop: its one-time contact copy is never output, and `unseenEnded()` skips it because an earlier output listed it. The round vanishes up to one tick short of the target instead of stopping on it.

It also covers a contact noted by the client's prediction (`notePredictedContact`): a noted round whose stepProjectile ends it on a solid or by expiry in the noted tick is hidden and removed in the same step.

Rare, and harmless to the simulation (render-only). A fix outputs the contact copy once before removing such a round, or lists it in `unseenEnded()` ending at its contact point and tick.
