# A client reconnect publishing an empty poll is untested

Area: session/net
Where: `session/client_session.hpp` `runClientThread` (the poll rule: a reconnect Welcome publishes an empty poll)

The client header promises that a main-loop Welcome that is a reconnect (`WelcomeAdoption::was_reconnect`) publishes an empty poll, but no test covers it. `ClientHostTagTest` (`src/unbound/net/host_tag_session_test.cc`) forces a reconnect on the real client thread, by a host restart and by an address change, and reads the published view, so the test can be written there.
Done when a test there runs a poll, forces a reconnect and sees the empty poll.
