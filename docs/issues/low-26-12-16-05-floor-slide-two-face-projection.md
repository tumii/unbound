# A floor slide against two faces can leave the move pointing into a skipped solid

Area: physics
Where: `src/unbound/physics/body_contacts.cpp`, `resolveBodyContacts` step (4), the per-face projection of `rest`

The rest of the move is projected against each floor face normal in turn; after the second projection `dot(rest, n1)` can turn negative when `dot(n1, n2) < 0` (a V valley of two walkable convex faces, n1 = (0.86, 0, 0.5), n2 = (-0.86, 0, 0.5), rest = (0, 0, -1) ends with dot about -0.37). Both solids are skipped on the next sweep, so the body ends the tick inside the first; the next tick's overlap push corrects it. The header's convexity argument holds per face, not after the sequential projection. Derived by hand, not reproduced. Done when the slide's remaining move has no component into any face it slid on (or the solids are not skipped then), pinned by a valley test.
