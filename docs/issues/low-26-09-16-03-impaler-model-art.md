# Impaler model reads poorly (limb spin, silhouette)

Area: arms/animation
Where: impaler pose, weapons_h_impaler_l_burst.sh; impaler model, held-weapon placement

Art fixes for the impaler model; done when the limb spin carries state and the weapon reads as a crossbow, or the choice is accepted.
- [ ] (a) Impaler limb spin carries no information: The 2/4/6-limb rosette is exactly 2pi/limbs symmetric and the step is 2pi/limbs, so 6/6, 1/6 and a frozen reload are the same picture (`l_burst_side/1500 vs 3000` byte-identical). A corrected read needs bolts drawn on the loaded limbs (the CSV: after top fired, bottom spins top) or one marked limb. The CSV's alternating firing order (6, 8, 6, 8 o'clock) is not what the uniform step does.
- [ ] (b) Impaler does not read as a crossbow; held weapons float 1.3 m in front: The stock is ~520 mm long x 60 mm square (as long as one limb span), the limbs pass through the stock and each other; the whole weapon is a ~0.5 m cross with 16 mm limbs, a dot at 25 m. Pre-existing: held weapons float ~1.3 m in front of the suit with nothing connecting them.
