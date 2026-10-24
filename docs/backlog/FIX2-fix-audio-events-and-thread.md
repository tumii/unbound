# Fix audio events and the sound thread, then judge the mix

Draft from the bookkeeping audit (docs/reports/2026-10-21-debt-critic.md); the developer takes it over and plans it with the planner.

## Absorbs

- [26-07-09-02](../issues/low-26-07-09-02-remote-kill-melee-sounds.md)
- [26-09-20-18](../issues/low-26-09-20-18-melee-volume-and-swing-pitch.md)
- [26-07-19-05](../issues/low-26-07-19-05-client-sound-determinism.md)
- [26-09-30-38](../issues/low-26-09-30-38-sound-thread-bugs.md)
- [26-10-03-08](../issues/low-26-10-03-08-audio-test-gaps.md)
- [26-09-19-13](../issues/nit-26-09-19-13-audio-nits.md)
- [26-07-09-03](../issues/low-26-07-09-03-sound-design-upgrades.md)

Also: PLAYTEST P-AUD-01..11, P-WIN-01. Overlaps NEXT--2--revisit-event-handling on the event kinds only.

## Goal

Every kill, death and melee swing is heard on every machine, the sound thread's known bugs are gone, and the mix is judged once in a playtest.

## Decide first

Add the death and melee-swing reliable event kinds now (wire bump), or fold them into the NEXT--2 event rework and fix only the sound-thread bugs here.
