# Weapon arms cannot reach grips at some pitches

Area: arms/animation
Where: heavy shotgun/thumper grip; weapon arm chain reach; physics/arm_pose.hpp; large-arm root/keyframes; firing table

Reach shortfalls of the weapon arms; done when ranges are widened or documented per weapon/class and pinned by a test.
- [ ] (a) Heavy shotgun/thumper grip 699-727 mm from shoulder at +45 vs 690 mm arm: Heavy shotgun/thumper grip is 699-727 mm from the shoulder at +45 degrees against a 690 mm arm (matters only with hand IK).
- [ ] (b) Decide: two-segment weapon arm cannot reach the grip at steep downward aims: The two-segment weapon arm cannot reach the held weapon's grip at steep downward aims (railgun: medium and heavy below -15 degrees; heavy mortar below -30, launchers below 0, chaingun L below +30; up to 143/158 mm short; ranges assume the 1 km view aim, a 10 m aim point shifts them about 22 mm). Developer to decide.
- [ ] (c) Heavy large arm and arm railgun cannot reach grips at downward pitches: The heavy's large arm reaches only part of the downward pitch range: impalers L and disc/shuriken L >= 0 degrees, grenade/chaingun L >= -15 degrees (chaingun L >= -30 degrees in another measurement), mortar >= -30 degrees; below that the hand hangs short. A smaller gun on the large carrier reaches its trigger only at upward pitches, and no range is stated. The arm-slot railgun misses its grip below light -30 degrees and medium/heavy 0 degrees (30-244 mm off) and falls back to stretching. A large-arm root/keyframe or firing-table change widens these. Done when the ranges are either widened or documented per weapon/class and pinned by a test.
