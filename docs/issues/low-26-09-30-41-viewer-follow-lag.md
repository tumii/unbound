# First-person follow jitter and cleared client viewer lag

Area: replay
Where: first-person follow camera; setServerViewer, clientViewer

First-person follow jitter and cleared client viewer lag. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) First-person follow camera anchors on the raw published position, not the sub-tick blend: The first-person follow camera anchors on the raw published position, not the sub-tick blend (possible jitter; shared with live spectating).
- [ ] (b) Cleared client viewer takes effect only at the next key (up to 5 s): A cleared client viewer takes effect only at the next key (up to 5 s); after reconnecting to a restarted host the stale id could name another agent for that long (R2 follows the wrong player briefly). `setServerViewer` lacks the 'never the sentinel' `\pre` that `clientViewer` has.
