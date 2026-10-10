# Ground-target prediction jet inference and overlay test

Area: weapons
Where: `inferHeldControls` (ground-target prediction); `buildPreviewOverlays`, `inferHeldControls`

Ground-target prediction jet inference and overlay test. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Grounded runner pressing jet gets move keys plus jet in thrust prediction: A grounded runner who has just pressed jet (`grounded && jetting`) is given move keys plus jet, which vectors the predicted thrust along the run for a tick or two after lift-off. Decide whether to exclude jetting from the move-key inference and fix. Done when the predicted thrust right after lift-off matches the real one, with a test.
- [ ] (b) Clamped-constraint forwarding into inferHeldControls untested via buildPreviewOverlays: The app layer's forwarding of a clamped constraint into `inferHeldControls` is not tested through `buildPreviewOverlays`. Also "tube longer than the suit height" is a plan bound, not a header promise. Done when a test covers the forwarding and the header states the bound.
