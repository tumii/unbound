# resolveAgentCollisions: touching swap and dead-body window

Area: physics
Where: resolveAgentCollisions

Edge cases of `resolveAgentCollisions`; done when each is fixed or stated in its Doxygen.
- [ ] (a) Touching agents can swap sides unhurt; collision doc omits exception: A pair already touching at tick start (`hit_t == 0`) keeps the end-pose push-apart, so two touching agents that gain 60+ m/s toward each other in one tick (a blast) can still swap sides unhurt, and the `resolveAgentCollisions` doc's "never pass through each other" does not state this exception. On a swept crash both bodies stop at their contact poses for the rest of the tick, and the straight-line contact pose can sit below terrain on a convex crest until the next `step()`.
- [ ] (b) A body killed by a fall still collides and can damage/credit before the prune: A body killed by a fall that tick still enters `resolveAgentCollisions` and can damage, and be credited against, a live agent before the prune (same window projectile kills already have); crash damage also lands on the last spawn-hold tick, like melee and projectiles.
