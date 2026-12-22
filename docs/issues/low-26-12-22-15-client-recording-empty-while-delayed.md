# A client recording has no worlds while the watcher is delayed

Area: network, replay
Where: `src/unbound/session/client_session.cpp` (`replay.clientWorld`, only while not delayed)

A client that records while it watches the delayed match records no world for that time, so its file has a gap from the switch to the delayed match until it is live again. By reading: a client whose first join is already delayed, or a recording started by key during a delay, may leave a file without any world, which `ReplayReader` refuses ("replay has no world").
Done when the delayed match is recorded, or a recording during a delay says so and leaves no unreadable file, with a test.
