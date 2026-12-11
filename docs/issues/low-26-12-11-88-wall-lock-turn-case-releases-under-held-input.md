# Wall lock taken by turning along the wall releases again with jet and forward held

Severity: low. Area: movement (ski wall lock).

Observation: in `tools/scene_viewer/scenes/trace_p_wall_lock_look.sh`, turn case, the suit hovers on jet beside the face, turns along it at 1000 ms with forward held, and locks; the trace then leaves the lock again at about 1430–1780 ms (per suit) while jet and forward stay held. No expectation covers the window after 1100 ms.

Decide: is leaving the lock under held input intended (the lock needs ski contact, which a hovering suit loses), or a defect? If intended, add a `# expect[turn]:` line pinning the release; if not, fix the lock hold and pin it held.
