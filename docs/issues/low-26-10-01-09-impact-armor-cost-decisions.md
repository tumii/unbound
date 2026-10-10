# Decide: surface impact and dash armor cost

Area: physics
Where: surface impact damage (physics, weapon/damage tables); docs/backlog/ski-and-attach-remodel.md; dash cost and landing damage (`landingHitpoints`, dash overcharge)

Developer decisions on armor cost of impacts; done when decided and implemented or accepted.
- [ ] (a) Decide: surface impact damage above 15 m/s costs armor on ski grabs and landings: Surface impact damage is linear above 15 m/s normal speed change, so ski grabs and landings above that cost armor. No workaround exists; the ski/attach remodel is meant to address it. Done when the developer decides whether the threshold or the ski/attach contact path is changed.
- [ ] (b) Decide: heavy dash into a wall costs 13-19 % armor; dash overcharge disarms the arm: With no dead zone, a heavy's dash head-on into a wall costs about 13-19 % armor in one hit, and every dash overcharges 1.6 / 2.13 / 3.2 s (light/medium/heavy), during which the arm is inert and a carrier drops the flag. Developer to judge whether this is acceptable; crashes (agent-agent) still use `impactHitpoints` with the 15 m/s dead zone (`k_impact_safe_speed`) and only surface landings use the new rule.
