# A hostile server can grow a delayed client's recording buffer

Area: network, replay
Where: `src/unbound/replay/recording_session.cpp` (`m_live_pending`), `src/unbound/session/delayed_spool.hpp` (publishing)

By reading, not measured. While a watcher is delayed no world key reaches `RecordingSession`, so its pending records and the replay ring only grow, and both are scanned again on every drain. An honest host adds about 1.5 records a second; a hostile one can add them without limit. `SpoolPublisher::publish` also copies all one-shot messages of the last 50 s in every iteration; the delayed stream may hold up to 256 MiB, so a hostile stream can stall the client thread.
Done when the pending records have a bound and a full one-shot window has been measured to cost less than an iteration.
