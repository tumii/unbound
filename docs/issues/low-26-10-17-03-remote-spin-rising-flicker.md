# Remote spin direction flickers on a joined client

Area: netcode presentation
Where: src/unbound/client/game_client.cpp (`GameClient::applySnapshot`, the correction fold)

A joined client predicts remote agents with neutral controls, so a remote chaingun's spin decays between snapshots and `spin_rising` reads false while the remote keeps firing. Each snapshot's correction fold then sees the spin rise from the decayed prediction to the authoritative value and sets `spin_rising` true for that tick. The remote barrel spin direction therefore reads as spinning down with a one-tick spin-up blip per snapshot.

- [ ] Derive a remote agent's `spin_rising` from authoritative-to-authoritative spin (as the snapshot-derived dash is), not from the corrected prediction.
