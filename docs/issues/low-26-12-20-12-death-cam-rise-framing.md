# Death cam rise keeps the death site in frame for its first second

Area: presentation (death cam)
Where: `src/unbound/ui/death_zoom.hpp` `deathCamRisePose`

The rise blends the start pose (behind the body, looking at it) into the top view's pose; by about 300 ms the frame shows distant hills and the death site is out of view, and halfway up the view is an oblique corner of the map. The plan kept the old zoom-out's blend on purpose. Alternative: the camera keeps looking at the death site while it rises and turns toward the top view only near the end, so the site shrinks in the centre while the map opens around it. Decide which; scene shots: `scene_viewer --death-cam {0,300,600,1000},8000`.

Decided: for the first 1 s of the rise the camera keeps looking at the death site while it climbs, so the site shrinks in the centre; after that it turns onto the top view's pose.
