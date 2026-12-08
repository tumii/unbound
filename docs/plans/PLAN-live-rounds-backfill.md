# PLAN-live-rounds-backfill: rounds at the muzzle in the live rewind, kill-cam and highlight buffer

Status: draft
Pair: normal (to confirm when ready)
Backlog source: docs/backlog/improve-recordings.md bullet 1. The developer extended it in the planning session of `PLAN-replay-rounds-from-muzzle`: "For the live/rewind backfill add a follow up plan. If it is as cheap as it sounds, we could in-place fill for killcams, and once server-side spectating gets a delay (to avoid spec cheating), we can have it run there, too."
Depends on: `PLAN-replay-rounds-from-muzzle.md` merged first. It provides `replay/round_backfill` (the insertion rule, `k_backfill_max_span_ticks`) and the `interpolateWorld` b-only rule.
Concept sources: guidance/unbound - spectating.csv row `watched how?,"external demo player ... (including fast forward, rewind etc.)"`.
Owner of the plan: planner + developer.

## Goal

The kill-cam, the highlight and the live rewind play from the live buffer that `RecordingSession` feeds into a `ReplayReader`. Their rounds should leave the muzzle as they do in a back-filled file. Later, a delayed server-side spectator feed reuses the same pass.

## Current state (read for this draft)

- `RecordingSession::drainLive` (`replay/recording_session.cpp:161-178`) moves the live recorder's records into `m_live_reader->append(...)` (low fidelity).
- `ReplayReader::append` (`replay/reader.hpp:47-56`) indexes records in time order, and its queries answer as a reader built from all records would. It keeps decoded worlds per key segment (two segments cached) and extends a cached segment by new deltas.
- The kill-cam finds its round through `ReplayReader::oneShotsBetween` (`session/session_feed.hpp:266-280`), then plays `worldAt`.
- `backfillRounds` (`PLAN-replay-rounds-from-muzzle`) is a whole-file pass. It decodes every world, inserts rounds, and re-encodes the world chain (100 ms on the largest file, `generated/probe/backfill-1/`, BASE `6b5ab544`).
- Measured lateness of remote rounds: p50 11-14 ticks, max 18. Unseen-round spans max 22 ticks. The cap is 50 ticks (`generated/probe/backfill-1/`, `backfill-2/`).

## Design direction (not decided)

The incremental form: a round's anchor (first sighting or end event) arrives at most `k_backfill_max_span_ticks` after its `k_fire`. So only the world records in the last 50 ticks plus one low-fidelity period can ever change. A back-fill window that holds appended records back by that horizon before indexing them, or one that patches the reader's cached decoded worlds in place, keeps the work per append bounded.

To settle before `ready`:
1. **Hold back or patch in place.**
   - Holding records back delays the kill-cam start by 500 ms at most. The death-to-kill-cam delay may already cover that; measure it.
   - Patching in place touches `ReplayReader`'s segment cache, which today is append-only and immutable.
2. **Cost per append**, measured by a probe over a recorded session replayed through `drainLive`'s batches. The developer's "if it is as cheap as it sounds" is the gate.
3. **Where the server-side variant hooks in.** It waits for a delayed spectator feed (TARGET's spectator anti-cheat delay), which does not exist yet; that part stays a follow-up of this plan.

## Out of scope / follow-ups

- Server-side delayed spectating feed (does not exist yet).
- The low-fidelity server plus high-fidelity client merge (named in `PLAN-replay-rounds-from-muzzle`).

## Open questions

- Q1: Hold back by the 50-tick horizon or patch in place? Needs the probe in question 2 and the measured death-to-kill-cam delay.
- Q2: Pair, and the split if the in-place variant touches `replay:reader` (count its dependents first).
