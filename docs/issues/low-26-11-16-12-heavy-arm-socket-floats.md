# The heavy's arm socket floats over the yoke and the shoulder trunk roots inside it

Area: render-3d, suits
Where: `src/unbound/render/mount_mesh.hpp` (`buildArmSocketMesh`, `buildArmPadMesh`), `src/unbound/render/thruster_root.hpp` (`k_shoulder` roots)

On the heavy (CORE and DEEP pad, MERC cup alike) the arm socket's lowest face sits about 34 mm above the first drawn surface below it, so the pad's cone ends in the air over the yoke; and the shoulder thruster trunk roots inside the socket's footprint, so the pad's rim (the cup's bottom corner before it) is drawn through the trunk and its stripe breaks there. Evidence: `generated/sv/arm-pad-round-tube-base/before2/core/heavy/level/400.png` (cup, main) and `after2/{core,deep}/heavy/level/400.png` (pad). A corrected picture shows the pad's cone running into the shoulder, and the shoulder trunk leaving the shoulder beside the pad. On light and medium the pad's top band still reaches past the ridge's rear edge by about half its width (`after2/*/{light,medium}/low`); the ridge boss reshaping would finish it.
