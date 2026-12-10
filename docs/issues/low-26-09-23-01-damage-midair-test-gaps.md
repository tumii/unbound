# Midair and physical-damage test gaps

Area: build/hygiene
Where: server smoke (`game_server_test.cc` heavy/light crash)

Done when each item below is covered.

- [ ] (a) The server smoke's `heavy_lost <= light_lost` is always true once the Light dies, and at 100 m/s it goes through the end-pose branch, so the no-tunnelling check rests on the unit tests; the scenario needs a redesign so neither dies and the swept branch is exercised.
