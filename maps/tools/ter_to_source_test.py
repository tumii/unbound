#!/usr/bin/env python3
"""Tests for maps/tools/ter_to_source.py -- PLAN-classic-maps.md's Test
contract, exercised on synthetic inputs (no real Tribes 2 files needed)."""
import json
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import ter_to_source as m


class ReadTerTest(unittest.TestCase):

    def _buffer(self, values):
        buf = bytearray(1 + 256 * 256 * 2)
        buf[0] = 7  # file version, ignored
        for (row, col), value in values.items():
            offset = 1 + (row * 256 + col) * 2
            buf[offset:offset + 2] = struct.pack("<H", value)
        return bytes(buf)

    def test_decodes_known_spot_values(self):
        data = self._buffer({(0, 0): 32, (255, 255): 64, (17, 200): 100})
        heights = m.read_ter(data)
        self.assertEqual(heights[0][0], 32 / 32.0)
        self.assertEqual(heights[255][255], 64 / 32.0)
        self.assertEqual(heights[17][200], 100 / 32.0)

    def test_short_buffer_raises(self):
        with self.assertRaises(ValueError):
            m.read_ter(self._buffer({})[:100])


class ParseMisTest(unittest.TestCase):

    def _mission_text(self, square_size="8", flag2_block=(
            'new Item(FlagStand2) {\n'
            '        dataBlock = "FlagStand";\n'
            '        team = "2";\n'
            '        position = "800 0 12.5";\n'
            '    };')):
        return (
            'new SimGroup(MissionGroup) {\n'
            '    new TerrainBlock(Terrain) {\n'
            '        position = "-1024 -1024 0";\n'
            '        squareSize = "' + square_size + '";\n'
            '        terrainFile = "~/data/terrains/foo.ter";\n'
            '    };\n'
            '    new MissionArea(MissionArea) {\n'
            '        area = "-512 -512 1024 1024";\n'
            '    };\n'
            '    new Item(FlagStand1) {\n'
            '        dataBlock = "FlagStand";\n'
            '        team = "1";\n'
            '        position = "-800 0 12.5";\n'
            '    };\n'
            '    ' + flag2_block + '\n'
            '    new InteriorInstance(Bunker) {\n'
            '        position = "-750 0 12.5";\n'
            '        rotation = "0 0 1 90";\n'
            '        interiorFile = "~/data/interiors/bunker.dif";\n'
            '    };\n'
            '};\n')

    def test_fields_as_written(self):
        mission = m.parse_mis(self._mission_text())
        self.assertEqual(mission.terrain_origin_m, (-1024.0, -1024.0, 0.0))
        self.assertEqual(mission.square_size_m, 8.0)
        self.assertEqual(mission.area_m, (-512.0, -512.0, 1024.0, 1024.0))
        self.assertEqual(sorted(mission.flags), [(1, -800.0, 0.0, 12.5), (2, 800.0, 0.0, 12.5)])
        self.assertEqual(mission.interiors,
                         [(-750.0, 0.0, 12.5, 90.0, "~/data/interiors/bunker.dif")])

    def test_missing_mission_area_raises(self):
        text = self._mission_text().replace(
            'new MissionArea(MissionArea) {\n        area = "-512 -512 1024 1024";\n    };\n', "")
        with self.assertRaises(ValueError):
            m.parse_mis(text)

    def test_one_flag_raises(self):
        text = self._mission_text(flag2_block="")
        with self.assertRaises(ValueError):
            m.parse_mis(text)

    def test_wrong_square_size_raises(self):
        with self.assertRaises(ValueError):
            m.parse_mis(self._mission_text(square_size="4"))


class FakeMission:

    def __init__(self, area_m, terrain_origin_m=(0.0, 0.0, 0.0), square_size_m=8.0):
        self.area_m = area_m
        self.terrain_origin_m = terrain_origin_m
        self.square_size_m = square_size_m


class CropGridTest(unittest.TestCase):

    def test_dimensions_and_origin(self):
        heights = [[float(r * 256 + c) for c in range(256)] for r in range(256)]
        mission = FakeMission((-512.0, -512.0, 1024.0, 1024.0))
        grid, origin = m.crop_grid(heights, mission)
        self.assertEqual(len(grid), 144)
        self.assertEqual(len(grid[0]), 144)
        self.assertEqual(origin, (0.0, 0.0))

    def test_clamps_outside_terrain_block_to_edge_value(self):
        heights = [[float(r * 256 + c) for c in range(256)] for r in range(256)]
        mission = FakeMission((2000.0, 2000.0, 1024.0, 1024.0))
        grid, _origin = m.crop_grid(heights, mission)
        expected = max(0, min(65535, int(round(heights[255][255] * 32.0))))
        self.assertEqual(grid[-1][-1], expected)


class SpawnStripsTest(unittest.TestCase):

    def test_east_west_axis(self):
        strips = m.spawn_strips((-1024.0, -1024.0, 2048.0, 2048.0),
                                [(1, -800.0, 0.0, 0.0), (2, 800.0, 0.0, 0.0)])
        xs1 = sorted({p[0] for p in strips[1]})
        xs2 = sorted({p[0] for p in strips[2]})
        self.assertEqual(xs1, [-1024.0, -1024.0 + 204.8])
        self.assertEqual(xs2, [1024.0 - 204.8, 1024.0])
        ys1 = sorted({p[1] for p in strips[1]})
        self.assertEqual(ys1, [-1024.0, 1024.0])

    def test_south_north_axis(self):
        strips = m.spawn_strips((-1024.0, -1024.0, 2048.0, 2048.0),
                                [(1, 0.0, -800.0, 0.0), (2, 0.0, 800.0, 0.0)])
        ys1 = sorted({p[1] for p in strips[1]})
        ys2 = sorted({p[1] for p in strips[2]})
        self.assertEqual(ys1, [-1024.0, -1024.0 + 204.8])
        self.assertEqual(ys2, [1024.0 - 204.8, 1024.0])


class BuildManifestTest(unittest.TestCase):

    def test_keys_and_values(self):
        mission = FakeMission((-256.0, -256.0, 512.0, 512.0), terrain_origin_m=(-1024.0, -1024.0, 0.0))
        mission.flags = [(1, -200.0, 0.0, 10.0), (2, 200.0, 0.0, 10.0)]
        mission.interiors = [
            (-190.0, 0.0, 10.0, 90.0, "near.dif"),
            (5000.0, 5000.0, 0.0, 0.0, "far.dif"),
        ]
        heights = [[10.0 for _c in range(256)] for _r in range(256)]
        grid, origin = m.crop_grid(heights, mission)
        manifest = m.build_manifest("katabatic_t2", mission, grid, origin,
                                    "skybox/snowy_park_01.jpg")

        self.assertEqual(manifest["cell_size_mm"], 8000)
        self.assertEqual(manifest["mirror"], "none")
        self.assertEqual(manifest["layers"][0]["z_step_mm"], 1000.0 / 32.0)
        self.assertEqual(manifest["layers"][0]["z_zero_mm"], 0.0)
        self.assertEqual(len(manifest["objectives"]), 2)
        self.assertEqual({o["team"] for o in manifest["objectives"]}, {1, 2})
        # 2 pedestals + 1 interior within 100 m of a flag (the second, far.dif, is not)
        self.assertEqual(len(manifest["structures"]), 3)
        self.assertEqual({z["team"] for z in manifest["spawn_zones"]}, {1, 2})
        self.assertEqual(manifest["skybox"], {
            "equirect": "skybox/snowy_park_01.jpg",
            "face_size": 512,
            "yaw_deg": 0.0,
        })
        # Flag z = terrain height (10 m) + FLAG_Z_OFFSET_MM (1000 mm).
        flag1 = next(o for o in manifest["objectives"] if o["team"] == 1)
        self.assertEqual(flag1["position_mm"][2], 11000.0)

    def test_manifest_is_json_serializable(self):
        # The checked-in C++ fixture (src/unbound/world/testdata/
        # converted_t2_manifest.json, exercised against parseManifest by
        # map_compile_test.cc's AcceptsAConverterProducedManifest) was
        # generated from build_manifest on an equivalent synthetic mission;
        # this only pins that build_manifest's own output round-trips as
        # plain JSON text, the way the CLI writes it.
        mission = FakeMission((-256.0, -256.0, 512.0, 512.0), terrain_origin_m=(-1024.0, -1024.0, 0.0))
        mission.flags = [(1, -200.0, 0.0, 12.5), (2, 200.0, 0.0, 12.5)]
        mission.interiors = [(-190.0, 0.0, 12.5, 90.0, "bunker.dif")]
        heights = [[12.5 for _c in range(256)] for _r in range(256)]
        grid, origin = m.crop_grid(heights, mission)
        manifest = m.build_manifest("katabatic_t2", mission, grid, origin,
                                    "skybox/snowy_park_01.jpg")
        json.loads(json.dumps(manifest))


if __name__ == "__main__":
    unittest.main()
