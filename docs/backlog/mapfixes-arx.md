look at the arx_novena_ta screenshots and fix the map (similar to what we did with the other _ta maps):

Here are also two reference screenshots
- base from above: ArxBase.webp 
- aqueduct panorama: tribesascend_arx_novena_ctf__map_screenshot.jpg

Ingame defects:
- screenshot_20261125_101727: remove terrain cut, remove additional floating piece, let halfpipe go directly into the hill
- screenshot_20261125_101755: terrain defect, there is a gap here
- puddles are modelled as voxels; ideally, we can put a flat object here (only few cm max) that resembles the water (tutorial map has a extra "lava floor" object at the center of the volcano, maybe in blue and not glowing would be possible) or if that is to complicated, just remove all those patches for now:  screenshot_20261125_101805, screenshot_20261125_101807, screenshot_20261125_101808, 
screenshot_20261125_101809, screenshot_20261125_101828, 
screenshot_20261125_102023,screenshot_20261125_102024, 
- screenshot_20261125_101843, screenshot_20261125_102037, screenshot_20261125_102042,
screenshot_20261125_111645: houses shall be modelled simply as a block with a gable roof 
- screenshot_20261125_101920: mini bridges shall be one flat deck and very flat/large radius arc segment forming the pillars left and right
- screenshot_20261125_102015 ruins around the map can be simplified; try to match fewer boxes while keeping the rough shape
- screenshot_20261125_102110 vehicle pad: round disc with bevelled corner, like on the other maps
- screenshot_20261125_111626 change to usual flying-roof pagoda
- screenshot_20261125_111651, screenshot_20261125_111715 : the flying segments are modelled incorrectly: there shall be two slanted ramps and a short flat part, see overview reference screenshot
- screenshot_20261125_112416 all pillars and arcs of the aqueduct shall be remodelled as follows: on block as pillar, one tube segment as as between them (see reference screenshot); make sure to fill the gaps between the tube segments and the pipe. the pipe will also need a wall downwards from its corner. The current aqueduct is rather thick, instead, att the edges, add a wall straight downwards so there is no gap between the inner wall of the pipe and the downwards wall. This means, the boundary of the pipe will be flat, not angled downward as currently.
  => walk the full aqueduct. Adapt the central part just like described. the very center also has the two floating pipe segments currently and will need to get the ramped part as in the base.
  => there are some blocks of the decorative buldings on the central axis that cause artefacts: feel free to simplify it to a few blocks that keep the outline. Do not build the buildings OVER the pipe (a short bridge over is fine, but I saw some buildings being undermined by the current aqueduct; either the radius is too large or the buildings are to narrow -> find out what the original width is, adapt pipe, remove any building over it (apart from deliberate bridges, if any))
- screenshot_20261125_112430: base shall be simplified to a few boxes with the frustum roofs (see reference screenshot), all pillars (screenshot_20261125_112650) get the same treatment: box plus frustum roof.
  the tunnel left and right of the flag must remain open. deck remains flat, the tunnel below the flag remains open. the base plate gets simplified and beveled down.
- screenshot_20261125_112631 the house behind the base is asymetrical, make simple and symmetric.
- screenshot_20261125_112708, screenshot_20261125_112709 simplify ruins, few boes, try to keep rough outline

