# DEEP heavy: stippled glint on ridge ledges narrower than a scale

Area: render-3d, suits
Where: `src/unbound/render/suit_mesh.cpp` `buildSuitMeshes`, the DEEP pack slot's flat top mapping below the pack top

Up-facing faces narrower than one scale (the stow-floor lip, the foot's brim lobe tops) are flat-mapped and draw as a bright speckled strip about 1.2 scales wide instead of the smooth matte lip they had (`generated/sv/backside-leftovers-skin/r2_g2_foot_back`, x 604-664, y 281-291; left lobe x 504-553, y 341-374). It stays within "no glint larger than a scale", narrowly.
Done when those lips draw plain and matte or carry one whole scale.
