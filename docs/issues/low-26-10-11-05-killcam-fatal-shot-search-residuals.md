# Kill-cam fatal-shot search: slack residuals

Area: replay / kill-cam
Where: src/unbound/session/session_feed.cpp (`fatalShotTime`), src/unbound/session/live_spool.cpp (`publishLiveOrSpooled` round-end wait)

`fatalShotTime` accepts the killer's round ends of the kill's weapon up to `k_killcam_round_end_slack_ns` (one snapshot period) after the death, because a joiner records game events up to one batch after the kill match event. Leftovers of that rule, reasoned from the code, not observed. Done when each is fixed or accepted by the developer.
- [ ] (a) The slack also applies on the host, which records match and game events in the same tick and needs none. A later-ending round of the same killer and weapon that ends within the slack (the next chaingun bullet on a wall, an old disc despawning) can be taken for the fatal one. A chaingun shifts by a few ticks; an old disc moves the shot seconds back and the whole kill-cam plays at 25 %.
- [ ] (c) A pending `k_killed` kill-cam waiting for the slack survives `replay.clearLive()` on reconnect; if the reader is back before the publish it waits until the new head passes the old death time and could start a stale kill-cam. Needs a kill in the same receive batch as the reconnect Welcome.
- [ ] (d) Premise check: game events now leave every tick, not in batches, so a joiner records them in the same tick as the kill match event; the slack itself may be droppable, which would also settle (a).
