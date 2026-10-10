# Weapon numbers vs CSV: tuning, mortar row, turn rate, shotgun pattern

Area: weapons
Where: weapon cooldown/launch-speed constants, e.g. Mortar cooldown; guidance/ mortar row; mortar arming constants; protector turn-rate constants; k_shotgun_pattern (unbound/common/weapon/weapon_table.hpp)

Weapon numbers vs CSV: tuning, mortar row, turn rate, shotgun pattern. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Balance pass: invented cooldown and launch-speed numbers: Cooldown and launch-speed numbers beyond the CSV's qualitative rate-of-fire tags are invented placeholders (e.g. the Mortar cooldown). Schedule a balance pass against the CSV when tuning starts.
- [ ] (b) Decide: update CSV mortar row to 0.5 s arming and 1 s bounce window: The CSV mortar row ("explodes on impact after min 2s") differs from the code: arming at 0.5 s and a 1 s bounce window. The developer decides whether to update the CSV.
- [ ] (c) Decide: protector turn rate 720 vs 180 deg/s: The protector turn-rate docs said 180 deg/s and 360 deg/s^2 for 4*pi rad/s and 8*pi rad/s^2; the values (720 deg/s, 1440 deg/s^2) are unchanged and now documented as such. The developer confirms which was meant.
- [ ] (d) Shotgun pattern biased 0.31 degrees up-right: `k_shotgun_pattern` has a mean mix of (+0.0033, +0.0042) - a 0.31 degree up-right bias; a symmetric set drops the centre pellet (design call).
