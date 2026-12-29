# GameClient::applySnapshot has a parameter that no caller needs

Area: client, tests
Where: `src/unbound/client/game_client.hpp` (`applySnapshot`), its callers `session/client_session.cpp`, `session/local_session.cpp`, `tests/stress/stress_client.cpp`, and about 23 test files

Every snapshot of the host is complete in its sections or marked incomplete, so in the game `full` is false only when `complete` is false.
The header still describes "lean" snapshots as a kind of their own, and about 100 test calls pass `full` by position, some for a lean and complete snapshot that no host sends.
The words "lean", "full snapshot" and "two-tier" in the comments of `game_client.hpp`, `client/BUILD.bazel`, `game_client_test.cc`, `net_session_test.cc`, `remote_thrown_flag_test.cc`, `serialization_test.cc`, `record_delta_test.cc` and `deployed_at_wire_test.cc` go with it.
Done when `applySnapshot` takes only `complete`, its header describes complete and incomplete snapshots, and the tests that named lean snapshots use incomplete ones or are gone.
