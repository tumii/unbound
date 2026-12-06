# A replay or spectator follow shows no minimap and no compass

Area: hud
Where: `src/unbound/render/hud.cpp` element visibility (`k_minimap`: `world_hud && overview`; `k_compass`: needs `has_player_state`)

In replay captures with the default HUD (`generated/sv/spov/`, rabbit_hole 520000 ms, first and third person) neither the player layout's minimap nor its compass draws; a capture with the binary before the follow-HUD change showed no spectator minimap either. The compass reads the viewer's own body, which a bodiless viewer lacks; the minimap's cause is not established. A follower is meant to see the followed player's compass and minimap.
Done when a first- or third-person follow in a replay and as a live spectator draws the minimap and a compass for the followed player.
