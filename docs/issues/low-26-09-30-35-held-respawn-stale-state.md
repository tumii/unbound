# Held re-spawn published without a death or stale

Area: server/modes
Where: forced team move, slice-wars round end; death_respawn_published

Held re-spawn published without a death or stale. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) A body removed without a death also publishes the held respawn at the remembered spot: A body removed without a death also publishes the held re-spawn at the remembered spot: a forced team move (zone-checked; on a client the snapshot can beat `k_team_assigned`, the server relocates it into the new team's zone - recoverable) and a slice-wars round end (a held body during intermission - saves a click; confirm in playtest).
- [ ] (b) death_respawn_published can hold the previous death's value until this death's edge runs: `death_respawn_published` can hold the previous death's value until this death's edge runs; it is read only when no body was published this frame or last, but a stale true lands bodiless and the bodiless fallback opens the spawn screen.
