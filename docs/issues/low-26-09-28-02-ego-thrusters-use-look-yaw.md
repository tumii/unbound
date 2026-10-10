# Ego thrusters use look_heading_yaw instead of the aim frame

Area: render-3d
Where: look_heading_yaw, aim frame

Ego first/third-person thrusters still use `look_heading_yaw` while the ego body uses the aim frame (a few degrees apart with a near aim point); only the side view was moved.
