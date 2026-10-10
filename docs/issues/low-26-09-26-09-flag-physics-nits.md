# Flag throw cooldown literal and rail slug vs flag slab

Area: weapons
Where: k_flag_throw row; swept projectile test, 64 substeps

Flag throw cooldown literal and rail slug vs flag slab. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) k_flag_throw row repeats the 300 ms cooldown literal: The `k_flag_throw` row repeats the 300 ms cooldown literal instead of following the arm throwables' cooldown constant.
- [ ] (b) Rail slug mostly misses the flag's thin patch and pole: The rail slug (50 m per tick) mostly misses the flag's thin patch and pole because the swept test is capped at 64 substeps (~781 mm steps against a 120 mm slab). Use an analytic segment-vs-slab test for fast rounds.
