# Melee hit volume tests and swing-event pitch

Area: weapons
Where: melee hit volume (physics); MeleeSwingEvent

Melee hit volume tests and swing-event pitch. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Melee pitch-0 hit volume changed with no test on the old edge: The pitch-0 melee hit volume changed: reach is 3D, thickness is target half height plus attacker radius (light on light 1200 mm, was 1800). No test sits on the old edge. Add boundary tests for the new volume.
- [ ] (b) MeleeSwingEvent carries yaw only: `MeleeSwingEvent` carries yaw only, not pitch, so consumers (render, audio, replay) cannot reproduce a pitched swing. Add pitch (wire bump if it crosses the net).
