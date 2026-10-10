# One input reused for two predict steps doubles an edge

Area: netcode
Where: client predict step / input reuse

One input reused for two predict steps can double an edge, so a double dash has no cooldown. Latch edges so a reused input is consumed once; add a test with a repeated input that dashes.
