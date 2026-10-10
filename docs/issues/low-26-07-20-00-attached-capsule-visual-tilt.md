# Tilt capsule to half the attachment angle when wall-attached

Area: render-3d
Where: render paths (2D and 3D)

When a player is attached to a structure surface (wall/pipe wall-ride), tilt the rendered capsule to half the attachment angle from vertical (e.g. 45 degrees model tilt on a 90 degree wall). Purely presentational in both render paths; do not touch the sim's capsule collision volume.
