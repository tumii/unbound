# Debt-critic run 2026-12-06 (previous 2026-11-09)

Audited main at d5f53b6. Developer scope: PLAYTEST pruning pending (count only); clusters split into A (safe during advent video production) and B (kernel/snapshot/replay/route/video-map, after the videos).

Clusters, accept/dismiss pending developer:
- A1 smooth-slow-motion-captures (26-12-06-05, 26-09-29-00 a/b, 26-11-05-03 POV, 26-11-16-16): kernel no, snapshot no.
- A2 clean-capture-frames (26-12-06-01..04, 26-11-30-05): kernel no, snapshot no.
- A3 keep-replay-cameras-out-of-walls (26-12-06-06, 26-09-30-41 a, 26-09-30-07 a-c): kernel no, snapshot no.
- A4 add-replay-event-finder (runway T1, 26-11-29-10, 26-11-30-03/-04/-07/-14, 26-11-29-01, 26-11-30-01): kernel no, snapshot no.
- A5 exempt-chat-commands-from-flood-limit (26-11-03-17, 26-10-26-02, 26-09-28-22, 26-11-05-10, 26-11-24-02/-03): kernel no, snapshot no.
- B1 tighten-kernel-identity-scenario (26-09-27-02, 26-10-25-09, 26-10-29-07 c, 26-11-05-06, 26-11-05-08): kernel yes.
- B2 fix-grapple-rope-rules (26-10-25-05..08, -10, 26-11-24-13/-14): kernel yes.
- B3 order-projectile-passes-by-hit-time (26-09-28-14, 26-09-26-02, 26-11-19-09, 26-11-19-11): kernel yes.
- B4 bump-snapshot-once-after-advent (26-11-18-17, ZZZ-housekeeping versioning): kernel yes, snapshot yes.

Implicit decisions raised: runway fork trigger misses replay format version, route library, video-map sources and unscenarioed weapons; V5-feat assumes buckler flashes in replays; weapon renames vs CSV; dash-energy under-playtest numbers stale; FrameInputs::knowledge_for polymorphism exception not confirmed by the developer.
