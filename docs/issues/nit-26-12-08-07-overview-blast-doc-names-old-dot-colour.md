# The OverviewBlast::kind doc says shot dots use colorForProjectileKind

Area: overview
Where: `src/unbound/overview/overview.hpp`, `OverviewBlast::kind`

The comment says the ring uses "the same colorForProjectileKind lookup a shot's dot uses"; shot dots now take `roundKindColor` (the projectile override), so blast rings and shot dots no longer share a colour.
Done when the comment describes the ring's colour alone.
