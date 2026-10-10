# Sound mute off-by-one, reversed-event race, spin voice, zoom listener

Area: audio
Where: LiveSpool::liveSounds; sound thread push/drain, pause scene; k_spin voice selection; app/main.cpp

Sound mute off-by-one, reversed-event race, spin voice, zoom listener. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Live sounds are muted one tick late on entering spooling and one tick too long on return: Live sounds are muted one tick late on entering spooling and one tick too long on return (`LiveSpool::liveSounds` reads last iteration's state).
- [ ] (b) Reversed sound event can be admitted forward across a pause scene: A reversed event can be admitted forward when a same-epoch pause scene lands between push and drain. Narrow race; close it or document the bound.
- [ ] (c) Silent near chaingun can hold a voice slot over a spinning far one: A k_spin voice at level 0 that already has a voice stays a candidate, so with more than 6 chaingun holders a silent near one can hold a slot over a spinning far one (the crowd case of AC7). Fix the candidate rule.
- [ ] (d) Sound listener stays at spectator pose during death zoom: During the death/crater zoom the sound listener stays at the free-fly spectator pose instead of following the zoom camera. Done when the listener follows the zoom camera.
