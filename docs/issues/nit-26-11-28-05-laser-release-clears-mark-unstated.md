# Releasing the wrist laser clearing the spot mark is unstated

Area: rules, net
Where: `src/unbound/rules/spotting.hpp` (`laser_mark`), the wrist-laser look docs; `src/unbound/server/game_host_spot_test.cc` (not written)

- [ ] (a) Nothing promises that releasing the laser clears `laser_mark`; the spot cooldown test relies on it as setup (an `ASSERT` with a clear message), and it holds today.
- [ ] (b) A spot score checked end to end through `GameHost::scores()` was not written: in a loopback attempt the tdm match stayed in intermission after the join flow, and after `setModeRules` no spot line came through (bodies probably gone; unconfirmed). The server-level tests cover the rule; the host adds only transport.
Done when (a) is stated in the header and (b) either has a host-level test or the loopback behaviour is understood.
