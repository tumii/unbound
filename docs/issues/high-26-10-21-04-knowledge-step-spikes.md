# Knowledge step spikes the main thread every 100 ms

Area: visibility, performance
Where: `app/local_knowledge.hpp` (`updateLocalKnowledge`), `visibility/knowledge.hpp` (`stepKnowledge`, `visionRayClear`, `laserTrackedAgents`)

The knowledge update runs on the main thread every 100 ms of world time and is measured by the bench at 8 ms per step on skatepark with 16 agents (`skatepark_knowledge.sh`: p99 7.97 ms, one slow frame per step) and about 50 ms per step with lasers and tracked enemies (`skatepark_laser.sh`). That is a visible hitch every tenth of a second. Done when one step stays well inside a frame (`main.knowledge` p99 under ~2 ms in both scenarios), e.g. by spreading the rays over the frames between steps, moving the step off the main thread, or cheaper ray tests.
