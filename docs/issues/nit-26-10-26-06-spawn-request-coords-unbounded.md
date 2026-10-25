# Spawn request coordinates are not range-checked on decode

Area: net
Where: `src/unbound/net/messages.cpp` `decodeSpawnRequest` (`x_mm`, `y_mm`), `getSpawnMarker`

Every other decoded wire coordinate throws beyond `k_max_wire_coordinate_mm`; the spawn request's i64 point does not. No overflow path today (`GameHost` converts to double and `selectSpawn` clamps to the map), but the rule "every decoded coordinate is bounded" has this exception.

Done when the spawn request and spawn marker decoders apply the same bound, or the exception is documented in `serialization.hpp`'s bound Doxygen.
