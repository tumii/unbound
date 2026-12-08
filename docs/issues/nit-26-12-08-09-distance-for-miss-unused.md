# distanceForMiss has no caller

Severity: nit. Area: render.

`distanceForMiss` (`src/unbound/render/visuals.hpp`) is no longer called anywhere, and its `\brief` still speaks of a `position_at_despawn` that no caller records.
Delete it with its tests, or give it a caller.
