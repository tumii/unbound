# A client without the server's map is stuck instead of being told

Area: network, app
Where: `src/unbound/session/client_session.cpp` (`runClientThread`: `reload_map_for`, `adopt_session_info`), `src/unbound/app/main.cpp` (the session map load), `src/unbound/shell/map_load_notice.hpp` (`stepMapLoad`)

A server can run a map the client has no file of, for example one made with the map editor. The client neither leaves nor says on the screen that the map is missing; the reason is only printed to the console.

- Session thread: a failed load leaves `loaded_map_name` as it was, so every repeated `k_session_info` (every 200 ticks, 2 s) names another map again. Each one drops the predicting client, which says Hello 500 ms later and is rebuilt on the map it had. The player is interrupted about every 2 s and is simulated on the wrong map in between. `ClientMapWaitTest.AMapThatFailsToLoadDropsTheClientAtEveryLaterSessionInfo` pins the drops, and the header of `runClientThread` describes them.
- Window (by reading, not watched): after a failed load `stepMapLoad` still finds the announced name pending and the box presented, so it asks for the load again in every frame. The "loading <map>" box stays up for good and the console gets one "failed to load server map" line per try.

A client whose file of that name differs from the server's is not noticed at all (by reading); that is a separate question.

Done when a client that cannot load the server's map, at the join or at a map change, ends the session with a message on the screen that names the map, or the developer chooses another behaviour; the client-thread test and the header then say so, and the window tries a failed load only once per announcement.
