# Decide: surface impact and dash armor cost

Area: physics
Where: dash cost and landing damage (`landingHitpoints`, dash overcharge)

Developer decisions on armor cost of impacts; done when decided and implemented or accepted.
- [ ] (b) Decide: heavy dash into a wall costs 13-19 % armor; dash overcharge disarms the arm: With no dead zone, a heavy's dash head-on into a wall costs about 13-19 % armor in one hit, and every dash overcharges 1.6 / 2.13 / 3.2 s (light/medium/heavy), during which the arm is inert and a carrier drops the flag. Developer to judge whether this is acceptable; crashes (agent-agent) still use `impactHitpoints` with the 15 m/s dead zone (`k_impact_safe_speed`) and only surface landings use `landingHitpoints`.
