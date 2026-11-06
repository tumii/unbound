more human-recorded issues than a plan base, but maybe we can cluster from here:

* map pass:
  * flagstands are not accessible on all maps, make a pass over all maps and add accessible flagstands
  * buildings on classic maps? at least try to match the outlines

* balance pass (maybe do that manually...):
  * move weapon damage profile (burst etc.) out of "production code" but rather have them as guidelines enforced in tests

* minor: 
  * evaluate: how much work would an arm server (raspi/android) be? -- and: measure the performance the current server has first (does it do superfluous work?)
  * evaluate: how to release for linux (without building there) in the best way (as portable as possible)
  * rename arena to ffa (free for all)
  * rail not selectable in homepage loadout builder -> empty gives rail as fallback (tested)
  * page->host
    - map is not a dropdown yet, make sure the "normal" maps are shown, not the dev only ones
    - server-clamp shall move to advanced options
    - game modes: remove control/roughball/slice wars until they are more properly implemented.

* features:
  * animations shall always work with a target position rather than a fixed pose, i.e., a transition between 2 animations is not a teleport but a change of movement from the current state (this is pure visualization only)
  * animations - add reload animations for all weapons
  * voting: add hud path -> in vgs menu, pop it open with the question (and stats), vy vn vote yes no; also add vr for readying up/unreadying. (those 2 button combis are only available during vote/warmup)



PLAN-info-page-pictures (suit and weapon shots with a carousel), then PLAN-info-page-render-shots.
  - generate script to shoot 3/4 pictures of the weapons, once in a neutral gray 2x2m box (with dark 10cm grid-lines for scale), once on a suit that can carry it (iterate through factions) and once from ego view =
  - each weapon card then has 3 pictures per that change on click or at some time interval (not all at once, randomize start and timing)
  - suits: 3 different perspectives from 3 different factions per armor (use a permutation that shows each armor of each faction once from different 3/4 or over-the-shoulder perspectives)
  - deployable turrets: once on ground, once in action (marker marking, protector shooting a projectile)