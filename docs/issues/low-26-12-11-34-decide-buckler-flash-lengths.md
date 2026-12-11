# Decide: are 400 ms block flares and a 150 ms break pop the right lengths for the buckler?
Area: render-3d, weapons
Where: `src/unbound/render/buckler_flash.hpp` `k_buckler_flash_duration_ns`, `k_buckler_break_flash_duration_ns`

A player blocking a chaingun stream with the buckler sees the dome flare on every hit; when the buckler breaks, the dome pops brighter and vanishes. Under a stream the dome is already bright just before the break, so the pop may not read as different from one more block.
Each block flare lasts `k_buckler_flash_duration_ns` (400 ms) and the break pop `k_buckler_break_flash_duration_ns` (150 ms) (`buckler_flash.hpp`); the pop is brighter than any block flash.
Options: (1) keep 400 / 150 ms; (2) shorter block flares (for example 200 ms), so the dome dims between hits of a stream and the break stands out; (3) keep the flares and give the break a distinct shape or colour. Judged at P-WPN-73.
