# Kill, death and melee sounds from the sim event stream

Area: audio
Where: WorldStepEvents.deaths, NetGameEvent; MeleeSwingEvent, NetGameEvent; src/unbound/app/session.cpp melee SoundEvent, ProjectileKind

Kill, death and melee sounds from the sim event stream. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Kill/death sounds not wired: Sound kills/deaths from the sim event stream (`WorldStepEvents.deaths`, which has attribution) rather than world-diffing; for networked clients this needs a death kind on the reliable event channel (`NetGameEvent` has none).
- [ ] (b) A joined client hears no sound for another player's swing: A joined client hears no sound for another player's melee swing. Needs a `NetGameEvent` kind for `MeleeSwingEvent` (same bucket as the kill/death sound item).
- [ ] (c) Melee SoundEvent passes k_test_ball as filler: `session.cpp`'s melee `SoundEvent` passes `ProjectileKind::k_test_ball` as inert filler because `ProjectileKind` has no "none". Add one when the wire is next bumped.
