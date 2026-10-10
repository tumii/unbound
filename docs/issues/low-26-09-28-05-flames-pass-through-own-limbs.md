# Jet flames pass through the suit own limbs and weapons

Area: render-3d
Where: pose ray-vs-body helper; thruster flame drawing

Jet flames pass through the suit's own limbs, posed arms and weapons; in a sideways jet the far shin thruster's flame slices the near shin's thruster sphere. Accepted as an artifact by the developer. A fix needs a pure, tested ray-vs-body helper in pose that includes thruster housings and the drawn arm aim; a simple axis-only clip would hide medium/heavy boot flames whenever the exhaust leans about 1.4/5.5 degrees forward.
