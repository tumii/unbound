# Grapple cast lands 8-11 degrees below the crosshair

Area: weapons
Where: grapple cast geometry

The grapple cast lands about 8-11 degrees below the crosshair at every range (11.1 degrees at 4 m, 8.4 at 25 m - angular, not hand parallax): at 25 m the hook hits about 3.7 m under the aimed box. The cast geometry predates the muzzle-alignment work; verify whether it still reproduces (`grappleLaunchBasis` now uses `aimDirFromViewAngles`) and fix.
