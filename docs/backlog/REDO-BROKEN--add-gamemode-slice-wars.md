* game mode "slice wars":
  * n predefined slices on a map
  * spawn in middle one, duel;
  * if A wins, move one slice closer to B flag (and the other way around)
  * in last slice, flag at end, if touched by the enemy and brought back to their spawn zone -> win
  * slices become more advantageous for the defender (simple first draft has hills in the defenders corners)

* for this, we need a custom map where we have a valley north to south and hills in the nw and se corners.
  * the hills have the flagstand on top.
  * south spawns always on the east side of the slice, north on the west slice.
  * the defender always has a protector turret spawned at the front edge of their flagstand. (i.e., only on the last slice).