# Two Doxygen briefs in arm_reach.hpp break mid-sentence

Area: animation
Where: `src/unbound/animation/arm_reach.hpp` `k_flag_reach_lead_mm` \brief ("(presentation only," / "the grab radius is unchanged)."), `flagPullInGrip` \brief ("a `now` before" / "`grabbed_at` counts as the start")

Both briefs carry a line break in the middle of a phrase, left from an earlier re-wrap. The text is correct; only the wrapping reads broken.

Done when both briefs wrap as continuous prose.
