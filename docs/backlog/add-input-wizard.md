we rework the input selection at startup
- in the initial startup, after name and gfx are set, button layout wizard is used.
- we retire simple and advanced mode and set the default keys by default and ALWAYS ask
  - shall your jet button (default right mouse button) always provide up lift? (then sets jet, or jet+up)
  - shall your jet button also apply jump (then set jet+up+jump or jet+jump, dependent on the first step)
  - enable down jet (recommended, default key: left ctrl)
  - (if down jet was selected: bundle down jet and ski for less keys to handle? default ski key: space)

=> if jet+up and ski+down is bound, we re-enabled hover jet (make sure that this is as intended); further, if the have ski-down and/or jet-up bound, attachment will always stay horizontal if any of these double/tripple buttons are used

=> as part of the plan (prelim)
- check that up+jump+jet does NOT deadstop ego on slopes (we had bug reports for this; maybe the jump is done and that kills the momentum => the key handler shall only jump of a slope if it is NOT against the current velocity!)