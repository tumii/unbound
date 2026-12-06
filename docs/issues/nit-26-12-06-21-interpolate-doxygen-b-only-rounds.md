# interpolateWorld Doxygen: "every other field is a's" is false for a shown b-only round

Area: replay
Where: `src/unbound/replay/interpolate.hpp` `interpolateWorld`, last sentence of the doc block

The last sentence says every other field of the result, `prev_position` of a projectile in both included, is a's; a free non-beam round shown from b carries b's fields, as the sentence before says. Also: `round_backfill.hpp` `BackfillStats` could say that seen/unseen count projectile ids (one anchor per id).
Done when the sentence excepts a shown b-only projectile and `BackfillStats` names what it counts.
