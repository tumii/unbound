# Tutor PlayerScore init and BOSS_2D AgentIdentity test

Area: server/modes
Where: src/unbound/app/session_test.cc, tutorial boss; src/unbound/app/session.cpp:1813

Tutor PlayerScore init and BOSS_2D AgentIdentity test. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) No session_test pins the BOSS_2D AgentIdentity: No `session_test` pins the BOSS_2D `AgentIdentity`. Done when a test covers it.
- [ ] (b) Tutorial tutor PlayerScore positional init puts k_spectator_team into captures: `PlayerScore{tutorial::k_tutor_agent_id, 0, 0, 0, 0, 0, k_spectator_team}` initialises positionally into a struct with more fields, so `k_spectator_team` lands in `captures` and the tutor's `team_id` stays 0, against the comment above it. Use designated initialisers.
