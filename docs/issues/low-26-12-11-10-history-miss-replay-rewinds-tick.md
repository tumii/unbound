# A replay from a snapshot older than the input log leaves the prediction behind its own tick

Area: client
Where: `src/unbound/client/game_client.cpp` `GameClient::applySnapshot` (the replay loop over `m_input_log`, history-miss and full paths)

The input log holds the last `input_log_capacity` ticks. When a snapshot's tick S is older than that, the replay produces ticks S+1..S+n from the controls and actions logged for now-n+1..now, so `state().tick` falls back by now - S - n ticks. Actions are matched by their logged tick, which is later than the tick the step produces, breaking `stepWorld`'s precondition, and later `predict()` calls append log labels from the rewound tick, so the log stops being monotonic. Reachable after a latency spike of about 2.5 s.

Done when a replay from an S older than the log rebases onto the snapshot and re-predicts forward to the pre-call tick with neutral or held controls for the unlogged gap (or otherwise keeps `state().tick` and the log's labels consistent), with a test that applies a snapshot older than the log and checks the tick and the next predict.
