# Polygon region walls shaded with the next edge's normal

Area: render
Where: src/unbound/render/region_wall_faces.cpp (`emitRegionFaces`), src/unbound/world/volume_sample.cpp (`polygonLoop`); workaround in maps/ubd_skatepark_source/gen_skatepark.py (`sharpen_corners`)

`polygonLoop` gives each vertex the normal of its outgoing edge, and `emitRegionFaces` shades segment i with the mean of its two vertex normals, that is, of edge i and edge i+1. The header contract (`region_wall_mesh.hpp`: "all 4 vertices of a quad carry that segment's own normal") is broken. So on a polygon region, every wall segment that ends at a sharp corner is lit halfway toward the next face. At a 90° corner the whole preceding edge shows as a darker or lighter band; on the skatepark it showed as a floor-to-ceiling stripe on the stadium end wall. Both `buildRegionWallMesh` and `buildStyledRegionWallMesh` are affected, on every map with polygon regions (cave, tutorial, raindance, katabatic, drydock and others). `region_wall_mesh_test.cc` has no polygon case. The skatepark works around it with a 10 mm sliver vertex before every corner sharper than 15°.
Done when polygon segments carry their own edge normal (circles and wall shapes keep the averaging they rely on), a polygon case is tested, and the skatepark slivers are removed.
