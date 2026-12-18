# A backward replay jump plays one scene of beam hums for beams not drawn

Area: audio, replay
Where: `src/unbound/session/session_feed.cpp`, the replay publisher's `beamHumLoops` call

The replay publisher builds the sound scene from `view->current().ended_rounds`, the list of the previous publish, and only later in the same call runs `view->resetRounds()`. On a backward jump (`jumped`, or the tick going back), rounds fired up to 1.5 s before the old position are aged against the earlier `world.tick`; their age is negative and `beamFadeLevel` gives 1, so that one scene carries full-level hums while the view published in the same call draws no such beams. The next scene drops them, but the mixer may let a short blip through. Against "a hum that outlasts the drawn beam" (P-AUD-27, wrong). The client's spooled or rewind path was not checked for the same exposure.

Reviewer of the beam hum feed; medium-high confidence, not heard in play.

Done when a backward replay jump publishes no beam hum the published view does not draw.
