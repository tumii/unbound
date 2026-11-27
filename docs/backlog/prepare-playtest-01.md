* add copyright header to all files (copyright 2026 Benjamin `tumi` Heinrich. All rights reserved.) and a copyright.md at the base that clarifies non-commercial re-use as okay if kudos are given. You will know the right license for that.
* replay hash and kernel versioning shall be revamped to the format: YYCWA, where
  - YY last to digits of the year
  - CW calendar week
  - A letter counting up A-Z
  - hashes shall only be updated at the end of a plan series/feature branch, not for every in-between merge
* release build shall become a script that also decides which maps are in the release (read a file that lists them), and that adds the string for the extra field for the hud => best design a manifest file which holds the naming string, the commit hash and the list of maps (and what we find else)
* rename maps from .fpsmap to .ubdmap


done:
x add symbol for application (unbound U) (for task bar etc.)
x add one-pager to configure page with the unique differences of this to other fpsz, dialog for first start up for skipping tutorial gives it as "I am a vet, give me the gist" option, that sets the tutorial done flag aswell.
  Points on that page are:
    - zero air control, but full thrust vectoring (26 directions) and dashing (double tap jet)
    - jetting more powerful close to the ground/walls due to blast back
    - skiing: no direction => almost no friction, ski+direction active carving into that direction
    - wall riding: press ski while moving towards a wall -> ride it; jets support if you are not fast enough; you may steer up and down with key into the wall/away from the wall.
    - health split into regenerating shield (same for all suits) and non-regenerating armor part
    - light, medium, heavy suit with 3/4/5+melee+arm weapon slots
    - weapon categories: side-arm/small/medium/large for most guns, some uniques, often "honor" and splash versions
    - advanced movement mechanics tied to arm slot (impulse grenades, bounce grenades, grappling hook) => not available while holding the flag
    - information mechanics: view and vicinity based enemy detection (health bar only if fully detected); instant detection and movement prediction with wrist laser (pings)