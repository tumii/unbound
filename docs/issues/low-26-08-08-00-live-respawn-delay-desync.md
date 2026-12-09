# Live edit of respawn_delay_s desyncs listen-host from joiners

Area: server/modes
Where: GameHost::setRespawnDelay; fieldAppliesLive; shell/funnel_state.cpp config.respawn_delay_s

`GameHost::setRespawnDelay` is called once at host-thread start and the value is announced from `m_respawn_delay_s`, but `fieldAppliesLive` marks `respawn_delay_s` live, so an in-game menu edit changes the HOST's own countdown immediately while joiners keep the announced one. The menu also annotates the field "(live)" on a joined CLIENT, where an edit does nothing. Pick one: re-announce on change (needs a live channel to the host thread, like `constraint_buffer`), drop it from `fieldAppliesLive` so the whole `server` domain reads "restart to apply", or make the annotation context-aware.

Decided: drop `respawn_delay_s` from `fieldAppliesLive` (the `server` domain reads "restart to apply").
