# The light suit's chaingun M hands jump in plain switches

Severity: low
Area: animation

With the light suit carrying a chaingun M on its medium carrier (`tubeLayoutState(k_light, k_medium, k_chaingun_m)`), the authored hands of `humanArmPoses` jump in plain switches to and from that gun: up to about 1000 mm and 179 degrees per ms, with the palms 0.6 to 0.8 m from the chest at the hand-over. The hand follower turns this into a short catch-up, so it leaves offsets in plain switches of this loadout only. The layout loadouts (chaingun S) are not affected.

- [ ] Decide whether this is an authored discontinuity in the light's medium-carrier hand-over (fix the targets) or a continuous fast path (then the follower's jump thresholds rise to 1.5 times its figure).
