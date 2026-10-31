# Suits

What every suit shares, across all factions and classes.
Faction styles: `core.md`, `deep.md`, `merc.md`. Setting: `world.md`.

## Summary

Every fighter wears a sealed, highly mobile suit with thrusters built into the body, skiing boots, one large utility arm and a set of smaller auxiliary arms.
Three classes, light, medium and heavy, read apart by silhouette at a glance.
Each faction builds the same classes in its own style and three colours.

## Origin

- The war-era suits were utility suits for miners and workers in high gravity, deep sea and hard space, later armoured for combat.
- League suits are standardized replicas worn by remote-controlled robots (see `world.md`).
- Height and mass below include the wearer: the robot in the league, the pilot in the war.

## Classes

| Class | Height | Mass | Aux arm pairs | Armour | Silhouette |
|---|---|---|---|---|---|
| Light | ~1.8 m | ~100 kg | 1 | Mostly the undersuit. Plates only at the thrusters (lower legs, forearms, shoulders) and a breastplate that anchors the pack. | Streamlined |
| Medium | ~2.0 m | ~300 kg | 2 | Substantial layered armour that never restricts movement. Built like a construction exoskeleton; augments strength. | Layered, balanced |
| Heavy | ~2.2 m | ~700 kg | 3 | The medium's armour plus an outer shell at key parts. Joints protected; the wearer is deeply enclosed. Fast only in short thruster bursts. | Shelled, asymmetric |

- Each class must be identifiable by silhouette at thumbnail size.
- The heavy is only about 10 % taller than the medium. Its bulk comes from shape, not height.
- A heavier class adds armour to the lighter one; it never replaces it.

## Systems

| System | Rule |
|---|---|
| Sealing | Air- and watertight, rated for hard vacuum. Seals show at helmet, joints and plate edges. |
| Undersuit | Skin-tight nanomaterial under all armour. It shows at joints and gaps. Colour per faction. |
| Pack | A ridge along the upper spine, deeply integrated. No separate box, no jetpack. |
| Thrusters | Built into the suit, not bolted on; no long external nozzles. Main thrust from the lower pack and the left and right upper back; secondary in boot shafts and shoulder pods; small extra thrusters on medium and heavy. Shoulder pods face back and down at rest and swivel outward for sideways dodges. |
| Thruster glow | Slight glow when idle, bright when firing. Main thrusters leave a visible trail. |
| Skiing boots | Built in, no visible feature when idle. Skiing shows a round glowing disc under the feet; steering narrows it to an ellipse pointing into the turn. |
| Utility arm | One large arm from the top of the pack, between the shoulders. A third hand: throws grenades, grabs the flag, steadies tools and guns. Its hand is interchangeable (the arm slot); as a weapon it aims along the targeting laser. The default hand tells the faction: CORE three prongs, DEEP four digits, MERC five fingers. |
| Auxiliary arms | Pairs (left and right) along the sides of the spine ridge, folded at rest, larger toward the top. The upper pairs carry weapons on the back, reload them, pass them under the wearer's arm and steady the firing position. They must be large enough for that. |
| Forearms | Melee weapon on the left forearm, ready to draw. Side arm on the right forearm; it snaps into the right hand. Targeting laser at the left wrist. |
| Helmet | Faction-specific (see faction files). |

## Heavy back layout

- The heavy is asymmetric, in every faction.
- The utility arm sits off-centre, on the wearer's right, and is larger than the medium's.
- A heavy-weapon arm sits on the wearer's left, on top of the upper back and shoulder, never on the side of the upper arm.
- No frame, rack or cradle: the arm itself holds the heavy weapon. Idle, it tilts the weapon back; ready to fire, it brings it forward.

## Colours

Three colours per faction, with strict roles:

| Role | Used for |
|---|---|
| Primary | Suit and plates, with slight shade variation. Dominant everywhere. |
| Secondary | Thruster interiors and nozzles, visors and optics, the skiing disc. Never large areas. |
| Emissive | Small glowing elements: status lights, seams, stripes. |

The faction files give the values; they match the game's canonical palette.

## Character

- Functional hardware: every part has a purpose.
- No superhero proportions, no fantasy armour.
- Ornament only where a faction file allows it.

## Modelling notes

- Build in layers: undersuit, then the class plate set shared by medium and heavy, then the heavy's shell as separate meshes.
- Give plates real thickness. Shell plates are about 2-3 times as thick as the plates below, with a visible gap.
- Rig: shoulder pods (back and down to sideways), utility arm (at least four segments and a hand), auxiliary arms (folded rest pose), heavy-weapon arm.
- Keep primary, secondary and emissive on separate material masks.

## Concept art

- Drafts are photoreal concept renders: an overcast, rainy industrial landing pad with cliffs and a structure behind.
- Drafts live in `docs/art/<faction>/`.

Notes for image-generation agents:
- Derive a class by editing the approved image of the lighter class. Regenerating from text replaces the plates instead of adding to them.
- Name the effect: "bolted-on add-on armour", "standoff brackets", "underlying plates remain visible".
- The generator may mirror "wearer's right": say "the side nearer the camera", or check the result.
- Names in negative instructions (Halo, tank, medieval) can prime what they exclude.
- One or two goals per prompt. Check thrusters and auxiliary arms later in a rear-view sheet.
- No text in images unless asked.

## Open decisions

1. Final render style: keep photoreal, or return to hand-drawn concept art.
2. Female variants: how proportions change under the armour.
3. Auxiliary arm count and placement: not yet shown in any image.
4. Next art: heavy and light per faction, then rear and orthographic sheets for every suit.
