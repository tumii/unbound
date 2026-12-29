# Two test helpers exist twice

Area: tests
Where: `src/unbound/session/client_map_wait_test.cc` and `src/unbound/session/round_listing_smoke_test.cc` (`addMeetingDiscs`, pairs of discs that meet in the air)

Both do the same with small differences, so a change to one is easily missed in the other.
Done when they are one testonly helper (`src/unbound/testing`) that both tests use.
