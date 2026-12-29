# Two test helpers exist twice

Area: tests
Where: `src/unbound/net/host_tag_session_test.cc` and `src/unbound/net/udp_channel_test.cc` (a raw UDP socket that sends forged datagrams), `src/unbound/session/client_map_wait_test.cc` and `src/unbound/session/round_listing_smoke_test.cc` (`addMeetingDiscs`, pairs of discs that meet in the air)

Each pair does the same with small differences, so a change to one is easily missed in the other.
Done when each is one testonly helper (`src/unbound/net`, `src/unbound/testing`) that both tests use.
