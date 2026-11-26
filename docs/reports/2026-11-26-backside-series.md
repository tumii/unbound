# Backside series, unattended run 2026-11-26

Next: D5, O4

## Decisions (taken without the developer)

- D1: PLAN-backside-handover-rekey merged on the reviewer's mergeable verdict; its one nit (`shape_step_mm` excess grew to 15.6 of the asserted 20, likely caused by the re-key, unproven) was recorded in ISSUE 26-10-19-02 instead of a fix round.
- D2: PLAN-backside-handover-tubes merged without the art critic's optional side-close batch (depth of the tubes against the heavy's trunks); the merged tests assert trunk clearance (`extra_mm >= 0`), so the pictures were not needed to settle it.
- D3: PLAN-backside-cleanup started while planner-11-24 had not answered: it was the only `Status: ready` plan of the series; the other backside plans are drafts and 9d2 needs the developer's direction.
- D4: PLAN-backside-cleanup merged without the body-model pixel diff of criterion 2: the removed branch needed `flatten` true, which the tail never passed (reviewer confirmed), so no picture can change; the heavy's new framing was judged by the orchestrator from shots (`generated/sv/backside-cleanup/tubes_b/`), no art critic run.

## Open points (for the developer)

- O1: `.git/config.lock` remained after a worktree removal (git could not lock `.git/config`); left in place in case another process holds it.
- O2: Stale worktrees under `.claude/worktrees/` from earlier sessions (agent-a55c, a685, a764, a8cf, a8e7, a90d, aa96; several locked) left untouched.
- O3: `PLAN-backside-handover.md` (umbrella) carries uncommitted developer edits, so the orchestrator did not tick finished sub-plans there.

## Plans

### PLAN-backside-handover-rekey
Tube swing anchors re-keyed per slot by a search that now scores trunks, stowed guns and the right arm; the heavy's draw no longer passes through orbs or trunks, and the medium's medium slot clears the other stowed gun. Two heavy residuals are recorded as deviations. Run attended, before this log started.
MERGED 651752e (docs d6e568e); unit 842, smoke 15.

### PLAN-backside-handover-tubes
On a put-away the right tube now runs straight from its rest stub to the stow grip instead of chasing the gun's rear face; tube ends now promise a bounded speed, tangent turn and shape step, and clear the trunks and main orbs. Reviewer and art critic: mergeable; critic taste notes (a J-hook at the empty grip, the tube leaving the gun before it lands) went into P-ARM-68, and its pre-existing finding became ISSUE 26-11-26-03.
MERGED 901892d (docs 6301cc5); unit 842, smoke 15.
Checklist: STATUS touched by the coder (tube clearance clauses); issues 26-10-19-01, 26-11-23-08, 26-11-23-09 closed, 26-10-19-02 figures refreshed, 26-11-26-03 filed; PLAYTEST P-ARM-68 added; KEYS and MAP unchanged (no binding, no header); plan deleted; worktree and branch removed.

### PLAN-backside-cleanup
The series' leftover nits: ISSUE 26-11-17-04 closed as not a defect, the dead flattened tube-tail branch removed (26-11-18-08), the lift clearance stated as promised, a Doxygen rewrap, and both tube scene scripts updated (current motion described; heavy framed with helmet and gun in view). Reviewer mergeable with two cosmetic nits (a 1.84 m camera against the header's 1.8 m claim; one leftover short Doxygen line).
MERGED 9dc084a (docs 7bb5ccb); unit 842, smoke 15.
Checklist: STATUS unchanged (no behaviour change); issues 26-11-17-04 and 26-11-18-08 closed, 26-11-16-18, 26-11-23-10, 26-10-19-04 trimmed with their links retitled; PLAYTEST, KEYS, MAP unchanged (no behaviour, binding or header); plan deleted; worktree and branch removed.

### PLAN-backside-slide-rows
The thruster slide tables now carry role-neutral names (`JetSlide`, `k_jet_slides`, `TrunkSlideAnchor`, `k_trunk_slide_anchors`), and the own-cluster refusals of the mains are recorded as measured residuals in `thrusterPodAllows`' Doxygen; no slide row could clear them (probe rf-4). Tester added nothing (plan's contract); reviewer mergeable with no findings.
MERGED 3fde7ac (docs 062ff12); unit 842, smoke 15.
Checklist: STATUS unchanged (no behaviour change); ISSUE 26-11-25-19 rewritten, stays open for the cluster-plane tilt or the developer's acceptance; PLAYTEST, KEYS unchanged; MAP touched (thruster_slide names); plan deleted; worktree and branch removed.

## Run closed

The planner reports that none of the remaining backside plans (`PLAN-backside-finish`, `PLAN-backside-thruster-fields`, 9d2 overlap) can be readied without the developer.

## Points of attention

- Plans: all four plans were `Pair: low`, and each one merged on its first review round, with no fix round. Fully specified plans with probe figures and a test contract that says "add nothing" when nothing behaves differently cost little in total (tester and reviewer runs under a minute each on the doc-only plans).
- Plans: a plan listing acceptance criteria that need the scene viewer (pixel diff, framing) should say who produces them; the coder has no display, and the tester and reviewer skip them. Here the orchestrator shot the framing and waived the pixel diff (D4).
- Agent files: coders hand back while their own background test runs are still alive ("waiting on its own background work"); the orchestrator checked for live Bazel processes before putting a tester in that worktree. Two coders reported a dead Bazel server or a permission error in the output base when they ran gate scripts in parallel with `tools/run_tests.sh` in the same worktree; the coder contract could say to run the gates one after another.
- Tools: every `git worktree remove`/`branch -d` outside the sandbox printed "could not lock config file .git/config" because a stale `.git/config.lock` exists (O1); branches were deleted regardless, but their config sections may remain.
- Tools: the tube report (`search --tubes --report`) is the source for the issue figures; reducing its per-gun lines to per-slot minima took an ad-hoc awk script. A `--summary` flag printing the per-slot worst values would make the figure refresh after each tube plan one command.
