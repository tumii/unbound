# Make overcharge HUD cues consistent (arm row, 2D border)

Area: hud/ui
Where: render/hud.cpp arm row; arm row; 2D overcharge border

One unit of work: make overcharge HUD cues consistent (arm row, 2D border). Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **Overcharge recolours arm-row pips cyan; payload unreadable**: Overcharge recolours the arm-row pips cyan, so the payload is unreadable while overcharged and cyan pips mean two things (`render/hud.cpp` arm row).
- [ ] (b) **Railgun active-slot outline in the arm row not dimmed while overcharged**: The railgun's active-slot outline in the arm row is not dimmed while overcharged, the non-railgun arm's is. Make consistent.
- [ ] (c) **2D overcharge border is unpictured and may differ in loudness**: The 2D border is unpictured and is an opaque ring, so 2D and 3D may differ in loudness. Compare and tune.
