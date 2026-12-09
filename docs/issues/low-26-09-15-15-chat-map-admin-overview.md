# /map load failure on hosted sessions and map persistence

Area: server/modes
Where: takePendingMapChange

/map load failure and persistence. Done when the item below is fixed, or recorded as a decision where it says developer call.

- [ ] (b) After /map: On a listen host or dedicated server a map that fails to load after `/map` only logs to the console (`takePendingMapChange` returns no requester id); local play gets the private "failed to load" line. The map choice is not persisted into config. Decided: a failed `/map` replies to the requester (falling back to a broadcast); a successful `/map` stays session-only, not persisted.
