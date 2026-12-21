# Local play never puts the ego on the duel or slice-wars ladder

Area: modes (local play)
Where: `src/unbound/session/local_session.cpp` (`runPhysicsThread`: a bare `GameServer`, no `MatchCall::joinQueue`); `answer_ego_round_end` and the local promotion spawn (`spawn_intent.poll`)

Only `MatchCall::joinQueue` (`rules/match.cpp`) fills `MatchState::queue`, and only `GameHost` calls it. Local play never does, so in duel or slice wars the ladder stays empty, no round goes live (ego plus a bot stays in warmup), and the local round-end respawn and promotion spawn never run; the `local_session.hpp` "Round-end respawn" paragraph describes behaviour that cannot happen today, and its local-play tests (ego wins a round, tutorial and spectator negatives) cannot be written. Done when local play queues the ego (and bots, if they are meant to duel) on the ladder, or the ladder modes are refused in local play and the dead paths and header paragraph go.
