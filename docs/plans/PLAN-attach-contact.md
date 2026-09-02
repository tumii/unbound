# Plan: attach contact rework — grip brake + fresh-grab refusal

The top open movement-feel defect (user 2026-07-31, high): **attach does not
brake at all, and the fresh grab latches almost anything.** Two halves of the
same contact, retuned together and playtested as one change.

**Constraint on the fix (binding): it must come out of the existing physics**
(and our consistent pseudo-physics), not a bolted-on special case. A dedicated
"attach brake" term is a bandaid — reach for one only if the model genuinely
cannot produce the feel. The carve rework (speed-dependent `skiSteerAccel` /
`carveSpeedScale`) was aimed at this effect and did not deliver it; part (a)
explains why it structurally could not.

## (a) "Press attach, no direction" has no braking mechanism in the model

Not a weak brake — the absence of one. In that state the only along-face
decelerations are omnidirectional ski friction (`skiFrictionCoeff` = 0.01 /s —
skis are near-frictionless *by design*) and air drag (`airDragCoeff` =
2e-6 /mm). On a plumb wall, against full gravity:

| v (m/s) | ski friction | air drag | net accel along wall |
|---------|--------------|----------|----------------------|
| 3       | 0.03 m/s²    | 0.02 m/s²| **+9.76 m/s² (down)** |
| 16      | 0.16 m/s²    | 0.51 m/s²| **+9.14 m/s² (down)** |

You *accelerate* while attached; terminal slide down a plumb wall is ~68 m/s.
The carve/edge machinery cannot help: every piece (`wallRideLine`,
`skiSteerAccel`, `filterOffLineAccel`, the energy-fed edge hold) is gated on a
**movement key being held** — no direction, no ride line, nothing engages.

**In-model diagnosis:** a supported body has exactly one friction coefficient,
the *ski* one, asked to describe two physical acts — sliding on skis
(deliberately frictionless) and **gripping** a surface. The model already
distinguishes contact modes elsewhere (walk vs ski support, `resolveWallImpact`
vs `resolveImpactVelocity`, the energy-costed edge hold), so giving the
*attachment* its own contact is a refinement in the model's own vocabulary.

**Proposed shape, in decreasing order of how naturally it falls out:**
1. **Grip friction proportional to the attachment's own normal force.** The
   attachment already meters exactly that — `requiredAttachPull` vs
   `k_attach_adhesion_max`. Ordinary Coulomb friction (`f = µN`) off that
   quantity makes a hard, fast, face-curving grab brake hard *because it
   presses hard* — the speed dependence becomes **emergent rather than
   fitted**; one new coefficient (grip µ, distinct from ski µ) carries it.
2. **Cost it in energy**, like the edge hold costs its exerted accel
   (`k_edge_hold_cost_factor`). Grip becomes a resource: at zero energy the
   attachment slides. Also the balance lever.
3. Only if 1+2 cannot reach the feel: an explicit brake term. Bandaid — needs
   its own justification.

**Sanity target for the retune, illustrative not pinned.** The user's rough
feel: 3 m/s ⇒ ~0.3 m of settle, 16 m/s ⇒ ~1 m. Those two points are
**sub-linear in v** (d ∝ v^0.72): no constant-deceleration brake can produce
them (`d = v²/2a` would need 15 then 128 m/s²), and neither can constant +
linear damping (that family's d(16)/d(3) never drops below 5.33; the target is
3.33). A **constant + quadratic** brake does — and option 1 is exactly that
shape, since the pull the adhesion budget meters grows with v² on a curving
face. Reference curve `a(v) = a_f + c·v²` with a_f ≈ 7.3 m/s², c ≈ 2.18 /m,
`d(v) = ln(1 + (c/a_f)v²)/2c`:

| v (m/s) |  1   |  3   |  6   |  10  |  16  |  25  |  40  |
|---------|------|------|------|------|------|------|------|
| d (m)   | 0.06 | 0.30 | 0.57 | 0.79 | 1.00 | 1.20 | 1.42 |
| t (s)   | 0.09 | 0.26 | 0.33 | 0.36 | 0.37 | 0.38 | 0.39 |

Do not fit these numbers — fit the *properties*: settle distance grows only
logarithmically (a grab is always "about a metre", never a slide down the
whole wall) and settle time saturates (here at π/(2√(a_f·c)) ≈ 0.39 s), so
every grab stabilizes in well under half a second regardless of impact speed.

## (b) The fresh grab latches almost anything, including around a corner

There is deliberately no speed and no approach requirement — "only the impact
itself may refuse the grab" (physics_world.cpp `resolve_against_face`) — and
that refusal is dead code at the current constant: refusal triggers when
`dot(v_after, n) * tick > k_attach_stick_rebound_mm`, and with
`k_impact_bounce_fraction = 0.05`, a 10 ms tick and
`k_attach_stick_rebound_mm = 150`, it needs an incoming normal speed of
**300 m/s** — unreachable, so every non-overhanging face grabs at any speed
and angle. Proposal, in order of confidence:

1. Re-derive the constant from a real cap on head-on grab speed: refusing
   above v_n ≈ 12 m/s means `k_attach_stick_rebound_mm ≈ 6` (0.05 · 12 m/s ·
   10 ms) — **single-digit mm, not 150**. Pick v_n by playtest; the knob
   should be expressed as the speed it encodes.
2. Reinstate a mild **approach requirement** for a *fresh* grab (the
   already-attached ride keeps none): pre-impact velocity must actually head
   into the face rather than merely brush it. A corner-clip currently latches
   on a single tick within `k_support_attach_mm` (100 mm) of a face it is
   travelling *past*.

Both are contact-site changes in the same lambda; (b) makes the
around-the-corner grab read as forgiving, (a) makes the grab that *does* land
feel weighted.

*Playtest gate:* one change, both halves together — a no-key grab settles in
roughly a metre at speed; a brushing pass no longer latches; edge-balancing
(a deliberate feature) still works.
