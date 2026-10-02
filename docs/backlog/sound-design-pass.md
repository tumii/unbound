# sound design pass: replace the stand-in sounds

Playtesters complain about the game sounds. They were stand-ins and shall be refined using a plan.

## Requirements towards the sound system

* Must support spatial sound (farther away things are more silent).
* Should support Doppler effects (even maybe a bit exaggerated), since we have high relative speeds.
* Must support backward/forward playability as well as slow-down/speed-up effects: our demo/replay system supports that, and it is a crowd pleaser to have the sounds be affected.
* Must work with the current framework or be an easy and portable extension (we run SDL for its portability).

## Sounds to add

* Weapons and explosions: all simple and distinct.
* Distinct per-projectile fly-by sounds (see Doppler).
* Bounce sound per projectile.
* Skiing gets an unobtrusive low warm hum.
* Jetting has an accepted white noise; it should still work.
* A local hit detection and remote hit confirmation duo of sounds that sound well together: local more of a deep thump, confirm more of a high clean pling.
* Flag-grab swoosh, flag-drop inverse swoosh, flag-capture fanfare (global announcer sounds).
* Low electric buzzing for the overcharged state.
* Getting-hit sound that scales well: it increases in intensity/volume the more critical the hit is. A variant is the fall-damage / crash-into-something oomph.
* Chain guns in particular need work (most critique came from here):
  * an unobtrusive spin sound that can spin up and hold the spin hum; the heavy has two spinners,
  * a high-frequency (in terms of how often the sounds are played) fire sound, maybe akin to a minigun,
  * potentially many whiz-by sounds of the projectiles.

## Super stretch goal: proximity voice chat

High community demand: whizzing by at high speeds and shouting stuff, with Doppler, for meme potential.
If this is super easy, plan for it. If not, leave it out of the plan and put it into the backlog as a to-be-refined future item.

## Pointers (already known, for the planner)

* `docs/ISSUES.md`: "Sounds are synthesized tones, not samples", "Attach hum still does not sound continuous", "Kill/death sounds not wired yet", "Replay-playback leftovers" (h).
* `docs/TARGET.md` item 2 (sound effects).
* `src/unbound/audio/` (`sound.hpp`, `sound_player.hpp`).
