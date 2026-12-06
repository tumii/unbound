# The follow camera sits inside walls near structures, and the replay camera loses a bot in a base

Area: ui-spectator, capture
Where: `src/unbound/ui/spectator_camera.hpp` the follow camera (`k_follow`, not clipped against the map; free fly is, via `clippedFlyMove`); the replay's default third-person camera

In the advent video 2 route captures: a `follow` track with an eye offset behind or beside the bot is occluded by blocks around the katabatic flag stand and sits inside walls in the dangerous crossing flag base (grey walls only); the replay's default camera loses the bot for about 0.6 s inside that base (route replay recording 63840 to 64440 ms, in-mp4 25460 to 26060 of the intermediate clip).
Done when a follow shot keeps its eye out of solid geometry (pulled in along the line to the target, as free fly keeps its clearance) and the default replay camera keeps the followed bot in view.
