# A client reconnect publishing an empty poll is untested

Area: session/net
Where: `session/client_session.hpp` `runClientThread` (the poll rule: a reconnect Welcome publishes an empty poll)

The client header promises that a main-loop Welcome that is a reconnect (`WelcomeAdoption::was_reconnect`) publishes an empty poll, but no test covers it: nothing public forces a reconnect, so the promise rests on review alone.
Done when a test pins it, through a seam that can force a reconnect.
