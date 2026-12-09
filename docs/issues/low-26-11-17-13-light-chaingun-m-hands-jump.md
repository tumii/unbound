# The light suit's chaingun M hands jump in plain switches

Severity: low
Area: animation

With the light suit carrying a chaingun M on its medium carrier (`tubeLayoutState(k_light, k_medium, k_chaingun_m)`), the authored hands of `humanArmPoses` jump in plain switches to and from that gun: up to about 1000 mm and 179 degrees per ms, with the palms 0.6 to 0.8 m from the chest at the hand-over. The hand follower turns this into a short catch-up, so it leaves offsets in plain switches of this loadout only. The layout loadouts (chaingun S) are not affected.

- [ ] An authored discontinuity in the light's medium-carrier hand-over. Decided: fix the `humanArmPoses` targets; the follower's jump thresholds stay.
  Not yet implemented: the fix is more than one target. Sampling `authoredChestHands` every 0.1 ms over plain switches of that loadout (pistol, chaingun S on the small and chaingun M on the medium carrier, level aim) shows clean switches among melee, side arm and chaingun S, but every switch to or from the chaingun M has jumps, at several places: at the switch start and end, around 35, 65 and 85 ms; and from the chaingun M to melee (right hand, `k_grip`, about 20 to 65 ms) and to the chaingun S (left hand, `k_steady`, about 85 to 150 ms) the palm flickers between two far-apart places on alternate samples (over 1 m apart, e.g. chest-frame up +875 and -285 mm), which looks like a target or solve switching branch every sample rather than one authored jump. Each needs locating in `humanArmPoses`' switch rules before a target can be fixed.
