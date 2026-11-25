* add copyright header to all files (copyright 2026 Benjamin `tumi` Heinrich. All rights reserved.) and a copyright.md at the base that clarifies non-commercial re-use as okay if kudos are given. You will know the right license for that.
* replay hash and kernel versioning shall be revamped to the format: YYCWA, where
  - YY last to digits of the year
  - CW calendar week
  - A letter counting up A-Z
  - hashes shall only be updated at the end of a plan series/feature branch, not for every in-between merge
* release build shall become a script that also decides which maps are in the release (read a file that lists them), and that adds the string for the extra field for the hud => best design a manifest file which holds the naming string, the commit hash and the list of maps (and what we find else)
* add one-pager to configure page with the unique differences of this to other fpsz, dialog for skipping tutorial gives it as "I am a vet, give me the gist" option, that sets the tutorial done flag aswell.
  Points on that page are:
    - 