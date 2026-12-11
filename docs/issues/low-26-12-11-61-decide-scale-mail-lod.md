# Decide: Do the mesh suits' scale-mail skins need a level of detail?
Area: render-3d
Where: `src/unbound/render/mesh_quality.hpp`, `src/unbound/render/skin_plane.hpp` `planeMapSkin`, `src/unbound/render/detail_level.hpp`

A Windows player hosting 16 heavy bots sees about 50k-vertex scale-mail suits at every distance; on a weaker GPU the frame rate may drop in a busy fight.
Mesh suits are built once at a mesh quality level (high or ultra, `mesh_quality`); striped tubes and round primitives thin by screen size (`detail_level.hpp`), the mail skin does not. P-WIN-02 measures it against `suit_model = body`.
Options: (1) no LOD while the measured frame rate holds; (2) a distance LOD for the mail skin (plain skin beyond some screen size); (3) a lower default `mesh_quality` on Windows.
