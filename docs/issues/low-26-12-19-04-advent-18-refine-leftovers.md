# Advent 18 leftovers after the art review

Area: presentation (advent capture, HUD, menus)
Where: `tools/capture/advent/18/`, `generated/advent/final/18.mp4`; the in-game items name their module

- [ ] Card 4 and the summary card show the set notation `{!\/}ready` literally; the `\/` reads as "V" beside "V-W", and the narration says only "exclamation mark ready" (wording from the runway; the developer's call).
- [ ] The summary card holds about 18 s of static frame (`summary.mp4` 17.97 s against `summary_ms` 6000), driven by the narration length.
- [ ] Segment 6 (36.7 s) and segment 7 (20.5 s) run in real time over the 20 s guideline; a speed mark is a label only, so nothing shortens them.
- [ ] The s3 spot faces a dark overhang that covers the top-left quarter of the closing frame (still `s3_voice_31320`).
- [ ] The build tag and map name sit at the top centre of every captured frame.
- [ ] The voice (V) menu page truncates entries to "Inco...", "I will...", "Spot..." at 1536x1080.
- [ ] Empty-role labels in the role step (`ui/role_counts`) are red on mid-blue and near illegible under the light-blue hover fill.
- [ ] On `ubd_drop`, neutral pillars and obstacles draw red or red-outlined, the enemy colour.
- [ ] The funnel header still reads "SELECT TEAM" during the loadout and spawn steps (may be the back button by design).
- [ ] The arm-slot label changes from "Sticky Explosive" to "Bouncy Explosive" when the match goes live (may be correct: a live respawn takes the stored loadout).

Done when each item is fixed in a recaptured still, or the developer has decided it stays.
