# Styled region walls show a thin dashed grid line where the grid restarts

Area: render
Where: `src/unbound/render/styled_region_wall_mesh.cpp` (`along_mm`, the wall grid's distance along the boundary loop)

Where a styled wall's 1 m vertical grid restarts (a wall-piece boundary, or where the boundary loop closes), a thin, dashed partial grid line shows beside a full one. Seen on the tutorial crater wall: `generated/sv/polygon-loop-ccw/after/crater_plan_camera/100.png` near x 400, and on main before the loop winding fix near x 780 and in the centre of `crater_platforms_w`. Done when the grid on a closed loop meets itself without a sliver line, from any authored first point.
