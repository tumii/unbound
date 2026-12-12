# input_lead tests carry inline comments and margin-factor literals

Severity: nit. Area: client (input lead), tests.

- `src/unbound/client/input_lead_test.cc`: `LeadMarginTicks.BoundaryRows` and `StampTicksAfterSnapshot.VarianceWidensTheMargin` assert literals (margin 2/3/4, stamp 14) that assume the rttvar factor 2; the plan's test contract asked for them. Inline comments `// 1 before the clamp`, `// margin 4`.
- `src/unbound/session/client_session_test.cc`: inline comment `// open the measured window` in `ClientInputLeadSmokeTest`.
