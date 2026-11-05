# A remote round first published by the loop's second reconstructor step gets no trail

Area: app
Where: `src/unbound/session/client_session.cpp` (the per-loop second `remote_reconstructor.step`, whose output never reaches `observeRounds`; only the per-predict step feeds the round ledger)

In a loop that predicts nothing (the client running ahead of its target), a remote round first appears at the second `step` and counts as published. If its despawn arrives in the next loop's ingest it is removed at once: no trail from `observeRounds` and no entry in `unseenEnded()`. Not a regression (the round was trail-less before), but a remaining way for a short remote round to go undrawn.

Done when every round the reconstructor publishes either reaches `observeRounds` or, when removed unobserved, is listed in `unseenEnded()`.
