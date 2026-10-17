# Remote dash flash lost at a high render lead

Area: netcode presentation
Where: src/unbound/client/game_client.cpp (`foldAuthoritativeChanges`, the dash rule)

A joined client stamps another agent's dash at the snapshot's tick, but renders about one round trip plus the snapshot buffer ahead of it. When that lead exceeds the dash flash's 150 ms window, the flash is already over by the time the client draws it.

- [ ] Stamp a snapshot-derived remote dash at the client's own tick when the snapshot is applied, so the whole flash shows; check the shield-block stamp for the same lead.
