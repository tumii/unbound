# Ground-target prediction jet inference

Area: weapons
Where: `inferHeldControls` (ground-target prediction)

Ground-target prediction jet inference. Done when the item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Grounded runner pressing jet gets move keys plus jet in thrust prediction: A grounded runner who has just pressed jet (`grounded && jetting`) is given move keys plus jet, which vectors the predicted thrust along the run for a tick or two after lift-off. Decide whether to exclude jetting from the move-key inference and fix. Done when the predicted thrust right after lift-off matches the real one, with a test. Decided (plan-sized): predicting a jetting enemy as "no keys" is a bug. The snapshot carries `body.jet_thrust_dir` (normalized(walk.x, walk.y, thrust_z) when vectoring, the hover direction otherwise; `agent.hpp`), so `inferHeldControls` reconstructs a jetting agent's movement keys and `thrust_z` from `jet_thrust_dir` relative to its view yaw, with no velocity guess. Grounded non-jetting runners keep the velocity inference (sim change).
