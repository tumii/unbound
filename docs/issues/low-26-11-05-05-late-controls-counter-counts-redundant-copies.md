# lateControlsDropped counts redundant copies of inputs that already arrived, so it cannot show a short lead

Area: server
Where: `src/unbound/server/game_server.hpp` (`GameServer::lateControlsDropped`), `src/unbound/server/game_server.cpp` (`queueControls`)

Every `k_inputs` datagram carries the client's last 8 stamped controls, and the counter counts every copy whose tick has passed, including the later copies of inputs that were applied on time. With a correct lead of about 2 ticks, about 6 of 8 copies per input still count, so the counter reads about the same whether the lead is right or too short. Its Doxygen promises a diagnostic ("a rising count means the client's lead over the server is too small") that it cannot give; the input-lead smoke test uses the host's applied input tag instead.

Done when the counter counts only inputs that are never applied (ticks an authored agent coasts on older controls), so a short lead shows as a rising count and a correct lead as near zero.
