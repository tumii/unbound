# The predicted hit thump and white marker can repeat for one own round after a reconcile

Area: client, session
Where: `src/unbound/session/client_session.cpp` (the `predicted.local_hit` branch: `k_hit_local` push and `setPredictedHit`); `src/unbound/client/game_client.cpp` `GameClient::applySnapshot` (replayed rounds are kept)

A lean or full replay whose corrected remote moves an own round's predicted hit from a tick at or before now to a tick after now lets a later `predict()` report `local_hit` for the same round again, so the joiner hears a second thump and sees a second white marker for one hit. Blasts are led once per round id (`OwnBlastLeads`); the hit cue has no such guard. Every snapshot apply can trigger it when the prediction of the hit target was wrong.

Done when `PredictedTick` names the round (or the struck agent and round id) behind `local_hit`, the session cues each own round's predicted hit at most once (pruned like `OwnBlastLeads`), and a test replays a moved hit past now and sees one cue.
