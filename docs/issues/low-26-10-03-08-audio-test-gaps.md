# Audio test gaps and tuning-pinned expectations

Area: audio
Where: runClientThread, runSoundThread, RunPhysicsThreadTimeScaleTest; ARestingGrenadeReportsNone, spin-up test

Audio test gaps and tuning-pinned expectations. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Sound: untested client recording, sound thread ordering, wall-clock test: Untested: the client-role recording of deduced bounces (`runClientThread`, every step's bounces), and `runSoundThread` ordering (needs SDL). The replay smoke uses a synthetic file instead of recorded host/client files. `RunPhysicsThreadTimeScaleTest` relies on wall-clock sleeps (30-50 ms) and can flake.
- [ ] (b) Sound tests pin tuning-dependent facts: `ARestingGrenadeReportsNone` pins a 300 mm drop against restitution and fuse, and the assist-free spin test pins 'below 1 at half spin-up'. Both break on a retune; derive the expectations from the constants.
