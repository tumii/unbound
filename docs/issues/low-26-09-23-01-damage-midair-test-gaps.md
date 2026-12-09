# Midair and physical-damage test gaps

Area: build/hygiene
Where: server smoke (`game_server_test.cc` heavy/light crash), `physics/midair_test.cc` `EventsOutDoesNotChangeTheStep`

Done when each item below is covered.

- [ ] (a) The server smoke's `heavy_lost <= light_lost` is always true once the Light dies, and at 100 m/s it goes through the end-pose branch, so the no-tunnelling check rests on the unit tests; the scenario needs a redesign so neither dies and the swept branch is exercised.
- [ ] (b) `EventsOutDoesNotChangeTheStep` compares a few fields, not the whole `WorldState`; `WorldState` has no `operator==`. Decide: add a defaulted `operator==` to `WorldState` (and its nested types), or compare a serialized snapshot encoding. Decided: compare `WorldState` through the sync snapshot encoding (a defaulted `operator==` only if no such encoding exists).
