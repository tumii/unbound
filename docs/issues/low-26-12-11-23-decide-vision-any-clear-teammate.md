# Decide: should any teammate with a clear line reveal an enemy, not only the two nearest?
Area: visibility
Where: `src/unbound/visibility/knowledge.hpp` `k_vision_rays_per_agent`, `stepKnowledge` (vision candidates, sensor order), `k_vision_ray_budget`

Three or more teammates face one enemy. The two nearest stand behind a structure; a farther one sees the enemy in the open. The side gains no information on that enemy, so its symbol and corners stay empty although a teammate is looking straight at it.
Per enemy, `stepKnowledge` sorts the candidate rays by sensor distance (each sensor's capsule centre, then eye point) and tries only the first `k_vision_rays_per_agent` (4), so only the two nearest sensors count; the per-call `k_vision_ray_budget` caps the rays further.
Options: (1) keep the cap (cheap, the nearest sensors stand for the side); (2) skip sensors whose rays are blocked and keep trying until one is clear or the budget runs out; (3) raise `k_vision_rays_per_agent` (for example to 8) and accept the cost. Measure the knowledge worker's time for (2) and (3) before choosing.
