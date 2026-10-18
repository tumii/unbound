# Idle arm and hang pose interpenetrate stowed guns

Area: arms/animation
Where: utility arm cycle, back stack; heavy idle arm, stowed disc launcher; light idle railgun; light hang pose, stow 2

Resolve (or consciously accept with a pinned bound) idle/hang arm overlaps with stowed guns; done when each case is cleared or documented.
- [ ] (a) Arm sweeps through the back-stack weapon boxes mid-cycle: The arm sweeps through the back-stack weapon boxes mid-cycle (real interpenetration).
- [ ] (b) Heavy idle arm against the rear-pointing tube stows: re-check with `--suit heavy --arm-item weapon --camera side --distance 4000 --at 300`; the light and medium idle hand segment points up to clear them (`detail::idleHandDirection`, keyed on a centred arm root, which stands in for "stows under the hanging segment").
- [ ] (c) Light's idle railgun reaches mid-thigh behind the right leg; a stride may pass through it: The light's idle railgun now reaches mid-thigh behind the right leg; a running stride may pass through it.
- [ ] (d) The utility arm's ready and hang paths cross the tube stows (`k_gun_stow` on every medium case; `arm_ready_layout_test` `AViaOnAStow` runs on every suit for that reason).
