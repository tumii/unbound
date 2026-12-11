# Decide: Do advent video 05's protector interceptions, side-shot framing and the light's health bar stay as captured?
Area: presentation (advent videos), render-effects
Where: `tools/capture/advent/05/gameplay.sh` and `gameplay_scripted_*.track.ubd`, `tools/capture/advent/05/feature.sh` and `feature_*.track.ubd`; the protector turret drawing in `src/unbound/render/entity_effects.cpp` (`k_protector_turret`)

A viewer of advent video 05 sees a heavy plant a protector that shoots down incoming bolts ("protect a friend"), and a medium raise a buckler against a light's pistol ("protect yourself").
Each interception shows no burst at the bolt, so the bolts read as disappearing (ISSUE 26-12-08-01 holds only the late tracer); the heavy plays out in the left 10-15 % of the side shot at about 50 px suit height; in the feature the light's own first person shows its health at 50/500, a stub that reads as hurt as the medium's in the next shot. P-REP-58 and P-REP-57 show them.
Options: (1) keep the captures; (2) draw a small burst where a protector round meets its target; (3) re-frame the side shot so the heavy is larger; (4) re-stage the feature with the light at full health.
