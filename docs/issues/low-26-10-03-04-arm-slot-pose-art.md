# Arm-slot pose and HUD art defects

Area: arms/animation
Where: humanArmPoses, render/hud.cpp, first-person weapon draw; rail arm, medium and heavy

Done when fixed or accepted.
- [ ] (a) Arm-slot weapon pose and HUD art defects: Arm-slot guns at level aim ride above the helmet (the heavy's railgun about a head's height above), so the nameplate and health bar sit on the drawn gun on every suit. The chaingun S hand-over cuts across the hip. An arm-slot pistol shows a solid bar where slot 1 shows pips. The grapple aim shell tints the whole screen purple while charging. The heavy's chaingun L is only a blob behind the minimap in first person. The compass overlaps the held gun in third person. (The HUD not scaling at 1080p is tracked as the absolute-pixel HUD item.)
- [ ] (b) Drawn pistol hangs about 200 mm above its claws; grapple reached only from +30: The drawn pistol (and every small arm-slot gun) hangs about 200 mm above its open claws at level aim on the medium and heavy. The medium and heavy grapple drawn is reached only from +30 degrees. Part of the modelling redesign pass.
- [ ] (c) Drawn arm gun reads stowed inside the band: at +30 and +60 the drawn railgun ends behind the back, tilted, muzzle behind and above the helmet; the ready at +60 barely moves it out of its hang (light worst; scene `arm_layout_b_fire.sh`, side camera). Needs a mount rule for "reads drawn".
