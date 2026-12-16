# Net line for the listen host; socket receive-overflow counts

Area: netcode
Where: `src/unbound/session/host_session.cpp`; `src/unbound/net/udp_channel.cpp`

The dedicated server logs a `[serve] net ...` line per tick-load window (`session/net_stats.hpp` `netStatsLine`); the listen host prints none, so a hosted game's join floods and version refusals go unseen. Neither line carries kernel receive-buffer overflow counts (`SO_RXQ_OVFL`), so a dropped burst cannot be told apart from a slow tick. Done when the listen host logs the same line and the line carries the overflow count where the platform offers it.
