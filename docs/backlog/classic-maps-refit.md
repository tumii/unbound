# Refit the classic map ports (T1, T2, TA)

Handover from a research session, written with the developer's permission; the planner takes it over and plans it with the developer, one generation at a time (T1, then T2, then TA).

## Absorbs

- [26-09-06-03](../issues/low-26-09-06-03-classic-ta-terrain-calibration.md) (TA terrain calibration: katabatic_ta flags on the rim, raindance_ta featureless, katabatic_ta flat strip, the 2000 mm slack in `classic_maps_test.cc`)

## Goal

The classic maps play close enough to their originals that early playtesters can compare how our physics feels against T1, T2 and TA on familiar ground. They are not target maps and need not be exact: right scale, right height, flags and bases where players remember them, spawns behind their own flag.

"New" classic maps shall be organized as follows:
- preambled with their version, e.g., {t1,t2,ta}_dangerous_crossing
- in separate classic maps target (one per classic iteration, target is to port most maps into them, for now stay at the ones we have
  -> add t1 variants of those as starting point and add scarabrae and rollercoster)
- in the classic packs, do not additionally smoothen the terrain 
- the classic maps will be downloadable separately (to not blow up the normal playtest distribution size)
- in the default, however, we keep dangerous crossing and katabatic, with the smoothing run, for all iterations, and ta's arx novena ; all still with the postfix (for instance, there is t2_katabatic in its original densitiy and katabatic_t2 with the smoothing)


## What we have

- Heightmaps are already in the repo, shared with us; no new terrain extraction is needed:
  - T2: `maps/classic_import/Tribes 2 Heightmaps.zip` and `maps/classic_import/t2/*.png` (about 70 maps).
  - TA: `maps/classic_import/ta/outs.zip`: 513×513 little-endian u16 `.r16` (arx, blueshift, CCR, crossfire, drydock, DX, perma, rain, tartarus, temple) plus `KATA_height585_529.r16`, with PNG previews.
- `maps/tools/ter_to_source.py` converts all of these (routes A to D, see `maps/tools/README.md`). The TA route D always writes a stub mission, so every TA flag and spawn is a guess, and `--height-range-m` was chosen by hand per map.

## What is wrong now

- **Scaling is the main problem.** TA hills are too steep (the guessed height range) and the TA horizontal scale is off. Flag to flag on Katabatic is 1060 m in `katabatic_t2` and 1804 m in `katabatic_ta`; the TA original is only modestly larger than T2's.
- TA flags and spawns are totally off (stub mission).
- T1/T2 flags and buildings were placed without the original missions, so they are approximate.

## Proposed rule: one conversion per generation

Fix the rule once per generation, and every map of that generation converts correctly.

1. **Horizontal scale.** T1 and T2 cells are 8 m (T2 `.ter` 256×256 with 8 m squares; the T1 table below lists Scale 8 for almost every map). For TA, derive one uu-per-metre factor from the maps TA shares with T2 (Katabatic, Dangerous Crossing, Raindance): T2 flag distance in metres against the TA flag distance in uu (table below). Then size every TA map from its playfield in uu. I found no published uu-per-metre value for TA; it must be derived.
2. **Height scale.** Fit one height factor per generation, not one per map: compare each port's height profile with its counterpart in the other generation and with screenshots of the original (the T2 and TA versions of Katabatic, DX and Raindance should be similarly steep). For T1, check the Height column in the levizoesch table (unit undefined; may be the terrain's height range in metres).
3. **Flags, bases, spawns from screenshots or missions.** Rebuild from overhead and in-game screenshots at the derived scale; exact positions are not needed. Bases are blocky structures of the right footprint and height, with the flag stand on top or in front as players remember. **Skip interiors that do not matter for our gameplay**: cellars, generator rooms, inventory stations, turrets. Spawns go behind their own flag.
   For T2 (and T1) the real `.mis` mission files are freely available (below) and list every object's position as plain text; route A of `ter_to_source.py` already reads them. Use them where convenient to check screenshot reconstructions; they are not required.

## Decide first

- The TA uu-per-metre factor and the per-generation height factors (a prober measurement against the T2 ports and screenshots).
- Whether `katabatic_ta`'s flat north strip is cropped (issue item c).
- Whether `raindance_ta` keeps its heightmap (it correlates at most 0.13 with raindance_t2, issue item b) or follows the TA screenshots by hand. Note the TA team reworked legacy heightmaps by hand (mirrored, smoothed), so some divergence from T2 is authentic.
- Which maps per generation are in scope (the shipped ones: raindance, dangerous_crossing, katabatic, riverdance, drydock, arx_novena).

## Sources

### Calibration numbers for TA

[Katelyn, "Terrains in Tribes:Ascend"](https://katelyn-mp.com/wp/?p=308), a TA level designer. Unreal units (uu):

| Map | Playfield (uu) | Flag to flag (uu) |
|---|---|---|
| Arx Novena | 82,000 × 65,500 | 35,500 |
| Drydock | 65,500 × 65,500 | 35,000 |
| Katabatic | 90,000 × 73,700 | 46,000 |
| Canyon Crusade Revival | 115,000 × 78,000 | 46,000 |
| Blueshift | 131,000 diameter | 53,200 |
| Terminus Station (unreleased) | 66,000 × 79,000 | 47,000 |
| TDM maps | about 45,000 × 45,000 | |

Also from the post: Dangerous Crossing's flag distance is about 500 uu shorter than Arx Novena's, but DX has a larger playfield, higher hills and deeper valleys. Katabatic is TA's one asymmetric map. The classic heightmaps were stretched over the terrain, mirrored and hand-reworked, not copied 1:1. Most terrains are 512×512 patches.

### Tribes 2 (freeware since 2004)

- Installer: [tribesnext.com](https://www.tribesnext.com/), mirror on [ModDB](https://www.moddb.com/games/tribes-2/downloads/tribesnext) (`tribes2gsi.exe`, MD5 `93460541ddd3bdff9b30829ba04f2186`); [playt2.com](https://playt2.com/).
- The `.vl2` files are zips: `missions.vl2` has `missions/<Name>.mis` (a TorqueScript object tree: flag stands, interiors, spawn spheres with positions), and the terrain archive has `terrains/<Name>.ter`.
- Format docs: [T2 handbook: file formats](https://modding.tribes2wiki.com/reference/file-formats.html), [missions](https://modding.tribes2wiki.com/05-gameplay-systems/missions.html), [install anatomy](https://modding.tribes2wiki.com/01-getting-started/install-anatomy.html).

### Tribes 1 (freeware since 2004)

- Missions are in `base/missions/` of an install (community 1.41 release); T1 `.mis` files are binary DarkStar persistent blocks.
- [levizoesch/tribes.mapping](https://github.com/levizoesch/tribes.mapping) (MIT): T1 heightmaps and a per-map Height and Scale table.
- [shadoh420/DTS_Skinner](https://github.com/shadoh420/DTS_Skinner) (MIT code): a binary T1 `.mis` reader (PR #79, `tools/starsiege_mission.py`), a T1/T2 map viewer, `tools/add_t1_buildings.py`.
- [Tribes Depot: T1 heightmaps](https://wiki.tribesdepot.com/wiki/Tribes:_Ascend/SDK/T1_Heightmaps); original Dynamix tools at [TheExiled](http://library.theexiled.pwnageservers.com/file.php?id=2482).

### Tribes: Ascend (UE3)

- Client (Parting Gifts) is still free on Steam (app 17080); direct link and hash in the [taserver install docs](https://github.com/Griffon26/taserver/blob/master/docs/user_manual/installing_tribes_and_prerequisites.md); mirror at [TheExiled](https://library.theexiled.pwnageservers.com/file.php?id=2962) (4.63 GB). Maps are in `TribesGame/CookedPC/Maps/` (`TrCTF-Katabatic`, ...). A private server ([taserver](https://github.com/Griffon26/taserver)) could be run to take our own overhead screenshots.
- No ready tool exports UE3 terrain or actor positions from these packages (UE Viewer only supports TA textures). The UDK route is in [dodgesdomain's map-dev guide](https://www.dodgesdomain.com/docs/development/guide-map-dev/). Not needed if screenshots suffice.
- Screenshots: map pages on the [Tribes fandom wiki](https://tribes.fandom.com/wiki/Arx_Novena) (it blocked automated fetching, so open it in a browser), the [Steam community map list thread](https://steamcommunity.com/app/17080/discussions/0/846941710561758424/), and YouTube gameplay.
