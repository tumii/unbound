# A joiner's team scores (TDM lives) lag the host's

Severity: low. Area: network (match state to joiners).

On the loopback harness (TDM with `score_limit` lives), a joining client's `match.team_scores` showed the earlier counts for a while after the host's view had changed; `tests/loopback/tdm_lives_test.cc` therefore reads scores from the host's view only. Not established whether this is only snapshot/message delay (then bound it and assert on the joiner too) or a missing update (then fix and assert).

Next step: in the harness, wait on the joiner's view for the host's value with a budget; if it never converges, it is a defect.
