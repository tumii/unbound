# Tilt capsule to half the attachment angle when wall-attached

Area: render-2d
Where: render/renderer2d_impl.cpp `drawPlayer`

When a player is attached to a structure surface (wall/pipe wall-ride), tilt the 2D capsule to half the attachment angle from vertical (e.g. 45 degrees model tilt on a 90 degree wall). Purely presentational; do not touch the sim's capsule collision volume. The 3D suit keeps its body upright against a face it stands on: `animation/body_motion_drive.hpp` records that any lean toward the face breaks the hand-grip contracts.
