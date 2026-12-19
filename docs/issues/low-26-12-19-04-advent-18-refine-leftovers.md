# In-game defects seen in the advent 18 captures

Area: presentation (HUD, menus, first-person)
Where: each item names its module; seen in `generated/advent/final/18.mp4`

- [ ] The voice (V) menu page truncates entries to "Inco...", "I will...", "Spot..." at 1536x1080.
- [ ] Empty-role labels in the role step (`ui/role_counts`) are red on mid-blue and near illegible under the light-blue hover fill.
- [ ] On `ubd_drop`, neutral pillars and obstacles draw red or red-outlined, the enemy colour.
- [ ] The funnel header still reads "SELECT TEAM" during the loadout and spawn steps (may be the back button by design).
- [ ] The arm-slot label changes from "Sticky Explosive" to "Bouncy Explosive" when the match goes live (may be correct: a live respawn takes the stored loadout).
- [ ] The loadout editor's stats pane reads at 1080p but is about 7-8 px tall at 720p; the "(preview)" block barely reads.
- [ ] After the respawn in "Test" (about 77 s) a flat-red cross-shaped first-person weapon fills the lower third on a CORE player: looks like a placeholder, red reads as enemy.

Done when each item is fixed in a recaptured still, or the developer has decided it stays.
