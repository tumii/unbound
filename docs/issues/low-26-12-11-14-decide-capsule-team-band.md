# Decide: should capsule suits carry an effect-colour band to tell the teams apart?
Area: render-3d, colour roles
Where: `src/unbound/render/entity_effects.hpp` (the `k_capsule` branch of the suit body draw, `addCapsule(..., armor_color)`), `src/unbound/render/renderer.hpp` (`colors.team` fills the capsule), `src/unbound/world/team_palette.hpp`

A player who picks `suit_model = capsule` sees every suit as a plain capsule. With nameplates off, a CORE and a DEEP suit standing still may be hard to tell apart.
The capsule draws in the team role (`armor_color`) only, with no orb, box or effect colour (`entity_effects.hpp`, `k_capsule` "draws no orb and no box"); the CORE plate colour #303E55 and the DEEP plate colour #383B40 are both dark and close in value. Only shields, flames and the ski dish carry the effect colour.
Options: (1) leave the capsule plain (it is the debug and low-end model); (2) add a band in the effect colour (teal for CORE, gold for DEEP) round each capsule; (3) fill the capsule in the effect colour instead of the plate colour. Judged at P-COLOR-01.
