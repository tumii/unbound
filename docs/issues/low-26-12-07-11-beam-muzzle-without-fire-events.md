# A beam round that hit before it was first observed records a point on its path, not its fire origin, where no fire events reach the ledger

Area: network
Where: `src/unbound/session/round_ledger.cpp` (`RoundLedger::observe`, beam fallback); callers that pass no fires: `src/unbound/session/session_feed.cpp` (replay playback), `src/unbound/session/local_session.cpp` (loopback-networked mode, `observeRounds(client->state())`), `src/unbound/session/client_session.cpp` (own rounds that first arrive by snapshot, e.g. after a divergence or reconnect)

The host and the in-process server pass the step's `FireEvent`s, so every beam round they see gets its exact fire position as `EndedRound::muzzle`. Elsewhere a beam round whose first observed state is already `should_despawn` (a late rail shot that hit during catch-up) keeps that state's `prev_position`: a point between the shooter and the hit, up to several ticks of rail travel downrange. A free-flying first state is within (n + 1) / 2 mm of the origin. The minimap and the 3D beam draw that muzzle.
Done when the replay feed, the loopback client and the snapshot path hand the ledger the fire events (or the fire origin) of the rounds they observe, and a test shows a late rail round that hit during catch-up ends with muzzle == fire position on each.
