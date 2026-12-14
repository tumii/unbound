# Several weapon boxes do not read: revolver and shotgun alike, sword invisible, disc launcher covers the pack

Area: render-3d
Where: `src/unbound/render/visuals.hpp` `weaponColor` and the box sizes it names (//unbound/modelling:weapon `weaponBoxHalfExtents`)

Seen in video 10 `c4b` and `c5a`–`c5c` (art critic):
- The revolver and the shotgun are small flat-yellow boxes of one colour and close shape; drawn, they cannot be told apart at 720p, only the shotgun's pellet spread separates them when fired.
- The sword held in hand is a faint white outlined box beside the hand, invisible at 720p from behind.
- The disc launcher is a flat saturated-blue slab that covers the whole pack of a MERC light and a CORE medium from behind, so blue, not the suit's primary, dominates (`docs/background/suit.md`, "primary dominates") and the pack ridge and thrusters do not read.
Done when, on recaptures of `c4b` (frame 78) and `c5a`/`c5b` (frame 90), revolver and shotgun differ by shape, the sword is visible in hand, and the suit's primary colour dominates the back with a disc launcher mounted.
