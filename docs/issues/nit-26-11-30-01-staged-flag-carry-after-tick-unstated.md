# Staged flag carry: where the flag sits after a tick is unstated

Severity: nit. Area: server, flag rules.

`GameServer::stageFlagCarry` (`src/unbound/server/game_server.hpp`) promises the grab's field writes and that "the flag rules then treat it as they treat any carried flag", but neither it nor the flag step's header states where a carried flag sits after a step (at the carrier's body position?). Tests can only check that the flag stays carried and moves when the carrier moves.

Fix: state the carried flag's position rule once where the flag step owns it, and reference it from `stageFlagCarry`.
