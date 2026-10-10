# Chat /map admin rights and stale overview after /map

Area: server/modes
Where: runChatCommand; buildOverviewFrame/buildOverviewTerrain, takePendingMapChange

Chat /map admin rights and stale overview after /map. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Chat commands: no admin rights; score/time limits by command: Every player may run `/map` (no admin rights / passwords). Score/time limits by command remain open; `runChatCommand` is the seam.
- [ ] (b) After /map: overview responders keep startup map; load failure only logs: The dedicated and host overview responders (browser watch view, `buildOverviewFrame`/`buildOverviewTerrain`) capture the startup map, not `active_map`, after any `/map`: stale terrain/dimensions until restart. On a listen host or dedicated server a map that fails to load after `/map` only logs to the console (`takePendingMapChange` returns no requester id); local play gets the private "failed to load" line. The map choice is not persisted into config.
