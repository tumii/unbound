# Pistol reload: magazine first appears sticking out of the left fist at p = 0.2

Area: arms/animation
Where: pistolMagazinePose

The out and dropped magazine points are beyond the left arm's reach on every suit, so the hand is clamped to its reach and the magazine first appears at p = 0.2 sticking out of the left fist; the 'slides out of the grip' phase is never drawn in practice. Also `pistolMagazinePose` promises the box clears the right-wrist sphere 'when it has slid out' without naming the progress; the full out point is never returned; untested.
