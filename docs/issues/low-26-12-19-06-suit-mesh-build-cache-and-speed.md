# Suit mesh build: no process-wide cache, slow heavy builds

Area: presentation (suit mesh upload)
Where: `render/suit_mesh_upload.hpp` (`SuitMeshBuilder`)

- [ ] The faction meshes are rebuilt on every 2D/3D swap; no process-wide cache keeps a finished build.
- [ ] The heavy DEEP, heavy MERC and light MERC suit builds are the slow items of the background build.
