# A thrown protector vanishes for a few frames and reappears elsewhere when it lands

Area: render-effects
Where: `src/unbound/render/renderer3d_impl.cpp`, the `render.deployables_flags` deployable loop

In the advent 05 scripted gameplay side shot (`tools/capture/advent/05/gameplay.sh`, `gameplay_scripted_side.track.ubd`, video frames about 98-105 at 50 % capture), the thrown protector is a dark grey dome with a yellow barrel in flight, disappears for four frames (about 67 ms), then reappears teal about 1 m further forward. It also first shows behind the heavy's back and arcs over its head with no throwing motion.
Done when a thrown protector stays visible and continuous from throw to planted in a 1080p capture, with no jump in position or colour on landing.
