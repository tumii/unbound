#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for maps/tools/ter_to_source.py, exercised on synthetic inputs.

No real Tribes 2 files are needed.
"""
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))

import ter_to_source as m

# ISSUE 26-09-04-03 Pillow cases in ter_to_source_test.py skip under Bazel py_test
try:
    from PIL import Image
    _HAVE_PIL = True
except ImportError:
    _HAVE_PIL = False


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

    def test_header_bytes_shifts_the_decoded_origin_sample(self):
        # header_bytes=0: (0, 0) reads what the default (header_bytes=1)
        # layout stores at offset 0, i.e. the low byte of the file version
        # plus the high byte of (0, 0)'s own value under the default header
        # -- simplest to check directly against a purpose-built buffer whose
        # header length varies.
        for header_bytes in (0, 3):
            buf = bytearray(header_bytes + 256 * 256 * 2)
            struct.pack_into("<H", buf, header_bytes, 96)
            heights = m.read_ter(bytes(buf), header_bytes=header_bytes)
            self.assertEqual(heights[0][0], 96 / 32.0)

    def test_header_bytes_too_short_raises(self):
        buf = self._buffer({})[:100]
        with self.assertRaises(ValueError):
            m.read_ter(buf, header_bytes=3)


class ReadHeightmapPngTest(unittest.TestCase):

    def _write_png(self, path, pixels):
        size = len(pixels)
        image = Image.new("RGB", (size, size))
        image.putdata([p for row in pixels for p in row])
        image.save(path)

    @unittest.skipUnless(_HAVE_PIL, "Pillow not installed")
    def test_decodes_g_times_metres_per_unit_at_a_distinctive_pixel(self):
        size = m.TER_GRID_SIZE
        pixels = [[(0, 0, 0)] * size for _ in range(size)]
        # row != col, and a nonzero R/B (mirroring each other, as the pack
        # format requires): a row/col transposition would move this value,
        # and R leaking into the decode would too.
        pixels[3][200] = (7, 200, 7)
        with tempfile.TemporaryDirectory() as tmp:
            path = str(Path(tmp) / "heightmap.png")
            self._write_png(path, pixels)
            heights = m.read_heightmap_png(path)

        self.assertEqual(len(heights), size)
        self.assertEqual(len(heights[0]), size)
        self.assertAlmostEqual(heights[3][200], 200 * m.HEIGHTMAP_PNG_METRES_PER_UNIT)
        self.assertEqual(heights[200][3], 0.0)
        self.assertEqual(heights[0][0], 0.0)

    @unittest.skipUnless(_HAVE_PIL, "Pillow not installed")
    def test_blue_not_equal_red_raises(self):
        size = m.TER_GRID_SIZE
        pixels = [[(0, 0, 0)] * size for _ in range(size)]
        # Pack-format sanity check only (read_heightmap_png's docstring):
        # blue must mirror red on every pixel; it does not use either
        # channel in the height decode, so this is not a decode-formula test.
        pixels[3][200] = (7, 200, 9)
        with tempfile.TemporaryDirectory() as tmp:
            path = str(Path(tmp) / "heightmap.png")
            self._write_png(path, pixels)
            with self.assertRaises(ValueError):
                m.read_heightmap_png(path)

    @unittest.skipUnless(_HAVE_PIL, "Pillow not installed")
    def test_wrong_size_raises(self):
        pixels = [[(0, 0, 0)] * 128 for _ in range(128)]
        with tempfile.TemporaryDirectory() as tmp:
            path = str(Path(tmp) / "heightmap.png")
            self._write_png(path, pixels)
            with self.assertRaises(ValueError):
                m.read_heightmap_png(path)

    def test_missing_pillow_raises_value_error(self):
        with mock.patch.dict(sys.modules, {"PIL": None}):
            with self.assertRaises(ValueError):
                m.read_heightmap_png("does/not/matter.png")


class ReadHeightmapPng16Test(unittest.TestCase):

    def _write_png16(self, path, levels):
        rows = len(levels)
        cols = len(levels[0])
        image = Image.new("I;16", (cols, rows))
        image.putdata([v for row in levels for v in row])
        image.save(path)

    @unittest.skipUnless(_HAVE_PIL, "Pillow not installed")
    def test_decodes_exact_levels(self):
        levels = [[0, 100, 200, 300], [400, 500, 600, 700], [800, 900, 1000, 1100],
                  [1200, 1300, 1400, 65535]]
        with tempfile.TemporaryDirectory() as tmp:
            path = str(Path(tmp) / "heightmap16.png")
            self._write_png16(path, levels)
            decoded = m.read_heightmap_png16(path)
        self.assertEqual(decoded, levels)

    @unittest.skipUnless(_HAVE_PIL, "Pillow not installed")
    def test_257x257_wrap_sample_trims_to_256x256(self):
        levels = [[(row * 257 + col) % 65535 for col in range(257)] for row in range(257)]
        for row in range(257):
            levels[row][256] = levels[row][0]
        for col in range(257):
            levels[256][col] = levels[0][col]
        with tempfile.TemporaryDirectory() as tmp:
            path = str(Path(tmp) / "heightmap16.png")
            self._write_png16(path, levels)
            decoded = m.read_heightmap_png16(path)
        self.assertEqual(len(decoded), 256)
        self.assertEqual(len(decoded[0]), 256)
        for row in range(256):
            self.assertEqual(decoded[row], levels[row][:256])

    @unittest.skipUnless(_HAVE_PIL, "Pillow not installed")
    def test_257x257_mismatched_last_row_raises(self):
        levels = [[0] * 257 for _ in range(257)]
        levels[256][0] = 1  # row 256 != row 0
        with tempfile.TemporaryDirectory() as tmp:
            path = str(Path(tmp) / "heightmap16.png")
            self._write_png16(path, levels)
            with self.assertRaises(ValueError):
                m.read_heightmap_png16(path)

    @unittest.skipUnless(_HAVE_PIL, "Pillow not installed")
    def test_257x257_mismatched_last_column_raises(self):
        # Row 256 == row 0 (both all zero), so the row check passes -- the mismatch is only in
        # column 256 vs column 0, at a row other than 0/256, so this exercises the column check
        # on its own rather than tripping the row check first.
        levels = [[0] * 257 for _ in range(257)]
        levels[1][256] = 1  # column 256 != column 0
        with tempfile.TemporaryDirectory() as tmp:
            path = str(Path(tmp) / "heightmap16.png")
            self._write_png16(path, levels)
            with self.assertRaises(ValueError):
                m.read_heightmap_png16(path)

    @unittest.skipUnless(_HAVE_PIL, "Pillow not installed")
    def test_8bit_grayscale_raises(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = str(Path(tmp) / "heightmap8.png")
            Image.new("L", (4, 4)).save(path)
            with self.assertRaises(ValueError):
                m.read_heightmap_png16(path)

    def test_missing_pillow_raises_value_error(self):
        with mock.patch.dict(sys.modules, {"PIL": None}):
            with self.assertRaises(ValueError):
                m.read_heightmap_png16("does/not/matter.png")


class WritePng16Test(unittest.TestCase):

    @unittest.skipUnless(_HAVE_PIL, "Pillow not installed")
    def test_round_trips_through_read_heightmap_png16(self):
        # write_png16's own docstring: rows are written north-to-south (grid
        # row 0 written last); read_heightmap_png16 never flips, so decoding
        # the written PNG must equal `grid` reversed top-to-bottom
        # (m.flip_rows), not `grid` itself.
        grid = [[(row * 97 + col * 13) % 65536 for col in range(5)] for row in range(4)]
        with tempfile.TemporaryDirectory() as tmp:
            path = str(Path(tmp) / "written16.png")
            m.write_png16(path, grid)
            decoded = m.read_heightmap_png16(path)
        self.assertEqual(len(decoded), 4)
        self.assertEqual(len(decoded[0]), 5)
        self.assertEqual(decoded, m.flip_rows(grid))

    @unittest.skipUnless(_HAVE_PIL, "Pillow not installed")
    def test_round_trips_extreme_values_and_a_non_square_grid(self):
        grid = [[0, 65535, 32768], [1, 2, 3]]
        with tempfile.TemporaryDirectory() as tmp:
            path = str(Path(tmp) / "written16.png")
            m.write_png16(path, grid)
            decoded = m.read_heightmap_png16(path)
        self.assertEqual(decoded, m.flip_rows(grid))


class ReadR16Test(unittest.TestCase):

    def test_decodes_little_endian_levels(self):
        data = struct.pack("<6H", 0, 100, 65535, 1, 2, 3)
        levels = m.read_r16(data, 3, 2)
        self.assertEqual(levels, [[0, 100, 65535], [1, 2, 3]])

    def test_wrong_byte_count_raises(self):
        data = struct.pack("<6H", 0, 100, 65535, 1, 2, 3) + b"\x00"  # 13 bytes, not 12
        with self.assertRaises(ValueError):
            m.read_r16(data, 3, 2)


class LevelsToHeightsTest(unittest.TestCase):

    def test_normalise_false_maps_the_full_u16_range(self):
        heights = m.levels_to_heights([[0, 32768, 65535]], 10.0, 20.0, normalise=False)
        self.assertAlmostEqual(heights[0][0], 10.0)
        self.assertAlmostEqual(heights[0][2], 20.0)
        self.assertAlmostEqual(heights[0][1], 15.0, places=3)

    def test_normalise_true_maps_the_grids_own_range(self):
        heights = m.levels_to_heights([[100, 200], [150, 300]], 10.0, 20.0, normalise=True)
        self.assertAlmostEqual(heights[0][0], 10.0)
        self.assertAlmostEqual(heights[1][1], 20.0)
        self.assertAlmostEqual(heights[1][0], 12.5)

    def test_normalise_true_constant_grid_is_lo_everywhere(self):
        heights = m.levels_to_heights([[42, 42], [42, 42]], 10.0, 20.0, normalise=True)
        self.assertEqual(heights, [[10.0, 10.0], [10.0, 10.0]])

    def test_hi_below_lo_raises(self):
        with self.assertRaises(ValueError):
            m.levels_to_heights([[0]], 20.0, 10.0)


class FlipRowsTest(unittest.TestCase):

    def test_reverses_row_order(self):
        grid = [[1, 2], [3, 4], [5, 6]]
        self.assertEqual(m.flip_rows(grid), [[5, 6], [3, 4], [1, 2]])

    def test_idempotent_twice(self):
        grid = [[1, 2], [3, 4], [5, 6]]
        self.assertEqual(m.flip_rows(m.flip_rows(grid)), grid)


class ChooseBaseAxisTest(unittest.TestCase):

    def test_picks_the_larger_contrast_axis(self):
        size = 20
        # Flat except a strong south-to-north ramp: row (y) contrast wins.
        heights = [[10.0 * row for _col in range(size)] for row in range(size)]
        self.assertEqual(m.choose_base_axis(heights), "y")

        # Flat except a strong west-to-east ramp: column (x) contrast wins.
        heights = [[10.0 * col for col in range(size)] for _row in range(size)]
        self.assertEqual(m.choose_base_axis(heights), "x")

    def test_flat_heightmap_ties_to_y(self):
        heights = [[5.0 for _col in range(20)] for _row in range(20)]
        self.assertEqual(m.choose_base_axis(heights), "y")

    def test_non_square_grid_picks_the_larger_contrast_axis(self):
        rows, cols = 4, 8
        heights = [[10.0 * col for col in range(cols)] for _row in range(rows)]
        self.assertEqual(m.choose_base_axis(heights), "x")

        heights = [[10.0 * row for _col in range(cols)] for row in range(rows)]
        self.assertEqual(m.choose_base_axis(heights), "y")

        heights = [[5.0 for _col in range(cols)] for _row in range(rows)]
        self.assertEqual(m.choose_base_axis(heights), "y")


class StubMissionFromHeightmapTest(unittest.TestCase):

    def test_flags_opposite_edges_equidistant_from_centre_and_z_from_grid(self):
        size = 256
        heights = [[10.0 * row for _col in range(size)] for row in range(size)]
        mission = m.stub_mission_from_heightmap(heights, origin_m=m.HEIGHTMAP_PNG_TERRAIN_ORIGIN_M)

        self.assertEqual(mission.square_size_m, m.CELL_M)
        self.assertEqual(mission.terrain_origin_m, m.HEIGHTMAP_PNG_TERRAIN_ORIGIN_M)
        self.assertEqual(mission.interiors, [])

        teams = sorted(f[0] for f in mission.flags)
        self.assertEqual(teams, [1, 2])
        team1 = next(f for f in mission.flags if f[0] == 1)
        team2 = next(f for f in mission.flags if f[0] == 2)

        ox, oy, _oz = m.HEIGHTMAP_PNG_TERRAIN_ORIGIN_M
        cx = ox + size * m.CELL_M / 2.0
        cy = oy + size * m.CELL_M / 2.0
        dist1 = ((team1[1] - cx) ** 2 + (team1[2] - cy) ** 2) ** 0.5
        dist2 = ((team2[1] - cx) ** 2 + (team2[2] - cy) ** 2) ** 0.5
        self.assertAlmostEqual(dist1, dist2, places=6)

        # A pure south-to-north ramp makes y the base axis: team 1 south
        # (smaller y) of team 2, on the map's shared centre column.
        self.assertLess(team1[2], team2[2])
        self.assertEqual(team1[1], team2[1])

        # z is read straight off `heights` at the flag's own cell.
        row1 = round((team1[2] - oy) / m.CELL_M)
        col1 = round((team1[1] - ox) / m.CELL_M)
        self.assertEqual(team1[3], heights[row1][col1])

    def test_area_m_centres_on_the_grids_own_vertex_extent(self):
        # area_m is the full grid's (size - 1) * CELL_M vertex-to-vertex
        # extent shrunk by CROP_MARGIN_M on every edge, so crop_grid's own
        # margin restores that same extent -- crop_grid's own sample-count
        # convention (round(span / cell), pre-existing, unrelated to this
        # fix) then reads back (size - 1) samples per axis, not size, since
        # a span of (size - 1) * CELL_M IS (size - 1) cells. The crop is
        # centred within half a cell of the grid's true midpoint (world (size - 1) * CELL_M / 2
        # from the origin), not the size * CELL_M / 2 point one cell off it.
        size = 256
        heights = [[float(row * size + col) for col in range(size)] for row in range(size)]
        mission = m.stub_mission_from_heightmap(heights, origin_m=m.HEIGHTMAP_PNG_TERRAIN_ORIGIN_M)
        grid, origin_m = m.crop_grid(heights, mission)
        self.assertEqual(len(grid), size - 1)
        self.assertEqual(len(grid[0]), size - 1)
        ox, oy, _oz = m.HEIGHTMAP_PNG_TERRAIN_ORIGIN_M
        self.assertLessEqual(abs(origin_m[0] - (ox + (size - 1) * m.CELL_M / 2.0)), m.CELL_M / 2.0)
        self.assertLessEqual(abs(origin_m[1] - (oy + (size - 1) * m.CELL_M / 2.0)), m.CELL_M / 2.0)

    def _ramp_6x10(self):
        # A pure west-to-east ramp on a 6x10 (rows x cols) grid makes x the
        # base axis regardless of CROP_MARGIN_M or origin, so every test
        # below can share it without the band-axis choice flipping.
        rows, cols = 6, 10
        return [[10.0 * col for col in range(cols)] for _row in range(rows)], rows, cols

    def test_default_origin_centres_the_grid_on_the_world_origin(self):
        heights, _rows, _cols = self._ramp_6x10()
        cell_m = 4.0
        with mock.patch.object(m, "CROP_MARGIN_M", 4.0):
            mission = m.stub_mission_from_heightmap(heights, cell_m=cell_m)

        self.assertEqual(mission.square_size_m, cell_m)
        self.assertEqual(mission.terrain_origin_m, (-18.0, -10.0, 0.0))
        self.assertEqual(mission.area_m, (-14.0, -6.0, 28.0, 12.0))

    def test_explicit_origin_is_honoured_for_a_non_square_grid(self):
        heights, _rows, _cols = self._ramp_6x10()
        origin_m = (100.0, 200.0, 5.0)
        mission = m.stub_mission_from_heightmap(heights, origin_m=origin_m, cell_m=4.0)
        self.assertEqual(mission.terrain_origin_m, origin_m)

    def test_flags_on_the_band_indices_and_the_grids_own_cross_axis_centre(self):
        # x is the base axis (see _ramp_6x10): flags sit at row = rows // 2,
        # columns col_band // 2 and cols - col_band // 2
        # (HEIGHTMAP_PNG_FLAG_BAND_FRACTION = 0.15, so
        # col_band = round(10 * 0.15) = 2, lo/hi indices 1 and 9).
        heights, rows, cols = self._ramp_6x10()
        cell_m = 4.0
        with mock.patch.object(m, "CROP_MARGIN_M", 4.0):
            mission = m.stub_mission_from_heightmap(heights, cell_m=cell_m)

        team1 = next(f for f in mission.flags if f[0] == 1)
        team2 = next(f for f in mission.flags if f[0] == 2)
        ox, oy, _oz = mission.terrain_origin_m
        mid_row = rows // 2
        self.assertAlmostEqual(team1[1], ox + 1 * cell_m)
        self.assertAlmostEqual(team1[2], oy + mid_row * cell_m)
        self.assertAlmostEqual(team2[1], ox + 9 * cell_m)
        self.assertAlmostEqual(team2[2], oy + mid_row * cell_m)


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
        # rotation "0 0 1 90" -> yaw -90.0: parse_mis negates the raw mission angle (see its own
        # docstring).
        self.assertEqual(mission.interiors,
                         [(-750.0, 0.0, 12.5, -90.0, "~/data/interiors/bunker.dif")])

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

    def test_default_rejects_square_size_9(self):
        with self.assertRaises(m.ConverterError):
            m.parse_mis(self._mission_text(square_size="9"))

    def test_square_sizes_accepts_listed_values(self):
        mission = m.parse_mis(self._mission_text(square_size="9"), square_sizes=(8.0, 9.0))
        self.assertEqual(mission.square_size_m, 9.0)

    def test_square_size_outside_square_sizes_names_the_allowed_values(self):
        with self.assertRaises(m.ConverterError) as ctx:
            m.parse_mis(self._mission_text(square_size="10"), square_sizes=(8.0, 9.0))
        self.assertIn("8", str(ctx.exception))
        self.assertIn("9", str(ctx.exception))

    def _real_mission_header(self):
        return (
            'new SimGroup(MissionGroup) {\n'
            '    new TerrainBlock(Terrain) {\n'
            '        position = "-1024 -1024 0";\n'
            '        squareSize = "8";\n'
            '        terrainFile = "~/data/terrains/foo.ter";\n'
            '    };\n'
            '    new MissionArea(MissionArea) {\n'
            '        area = "-512 -512 1024 1024";\n'
            '    };\n')

    def test_team_from_enclosing_group_and_case_insensitive_datablock(self):
        text = (
            self._real_mission_header() +
            '    new SimGroup(Team1) {\n'
            '        new SimGroup(MainBase1) {\n'
            '            new SimGroup(MainBase1Misc) {\n'
            '                new Item() {\n'
            '                    dataBlock = "FLAG";\n'
            '                    position = "-800 0 12.5";\n'
            '                };\n'
            '            };\n'
            '        };\n'
            '    };\n'
            '    new SimGroup(team2) {\n'
            '        new Item() {\n'
            '            dataBlock = "Flag";\n'
            '            position = "800 0 12.5";\n'
            '        };\n'
            '    };\n'
            '};\n')
        mission = m.parse_mis(text)
        self.assertEqual(sorted(mission.flags), [(1, -800.0, 0.0, 12.5), (2, 800.0, 0.0, 12.5)])

    def test_flag_outside_any_team_group_without_team_field_is_ignored(self):
        text = (
            self._real_mission_header() +
            '    new Item() {\n'
            '        dataBlock = "Flag";\n'
            '        position = "0 0 12.5";\n'
            '    };\n'
            '    new SimGroup(Team1) {\n'
            '        new Item() {\n'
            '            dataBlock = "Flag";\n'
            '            position = "-800 0 12.5";\n'
            '        };\n'
            '    };\n'
            '};\n')
        with self.assertRaises(ValueError):
            m.parse_mis(text)

    def test_explicit_team_field_wins_over_enclosing_group(self):
        text = (
            self._real_mission_header() +
            '    new SimGroup(Team1) {\n'
            '        new Item() {\n'
            '            dataBlock = "Flag";\n'
            '            team = "2";\n'
            '            position = "-800 0 12.5";\n'
            '        };\n'
            '    };\n'
            '    new SimGroup(Team2) {\n'
            '        new Item() {\n'
            '            dataBlock = "Flag";\n'
            '            team = "1";\n'
            '            position = "800 0 12.5";\n'
            '        };\n'
            '    };\n'
            '};\n')
        mission = m.parse_mis(text)
        self.assertEqual(sorted(mission.flags), [(1, 800.0, 0.0, 12.5), (2, -800.0, 0.0, 12.5)])


class ClassifyInteriorTest(unittest.TestCase):

    def test_classifications(self):
        self.assertEqual(m.classify_interior("sbunk2.dif"), "building")
        self.assertEqual(m.classify_interior("~/data/interiors/stowr6.dif"), "tower")
        self.assertEqual(m.classify_interior("svpad.dif"), "pad")
        self.assertIsNone(m.classify_interior("srock8.dif"))
        self.assertIsNone(m.classify_interior("sspir4.dif"))
        self.assertEqual(m.classify_interior("dbrdg3a.dif"), "bridge")
        self.assertEqual(m.classify_interior("dmisc_nefrdbridge1.dif"), "bridge")
        self.assertIsNone(m.classify_interior("ROCKTOWER.DIF"))
        self.assertIsNone(m.classify_interior("rockbridge.dif"))
        self.assertEqual(m.classify_interior("sbrdg2.dif"), "bridge")
        self.assertEqual(m.classify_interior("stowr4.dif"), "tower")

    def test_interior_half_mm(self):
        self.assertEqual(m.interior_half_mm("tower"), m.TOWER_HALF_MM)
        self.assertIsNot(m.interior_half_mm("tower"), m.TOWER_HALF_MM)
        self.assertEqual(m.interior_half_mm("pad"), m.PAD_HALF_MM)
        self.assertEqual(m.interior_half_mm("building"), m.INTERIOR_HALF_MM)
        self.assertEqual(m.interior_half_mm("bridge"), m.BRIDGE_HALF_MM)
        self.assertIsNot(m.interior_half_mm("bridge"), m.BRIDGE_HALF_MM)
        with self.assertRaises(KeyError):
            m.interior_half_mm("rock")


class UpsampleGridTest(unittest.TestCase):

    def test_passes_through_the_originals_exactly(self):
        size = 6
        heights = [[float((row * 7 + col * 3) % 11) for col in range(size)] for row in range(size)]
        for factor in (1, 2, 3, 5):
            up = m.upsample_grid(heights, factor)
            self.assertEqual(len(up), (size - 1) * factor + 1)
            self.assertEqual(len(up[0]), (size - 1) * factor + 1)
            for row in range(size):
                for col in range(size):
                    self.assertAlmostEqual(up[row * factor][col * factor], heights[row][col],
                                           places=9)

    def test_factor_one_is_an_unchanged_copy(self):
        heights = [[1.0, 2.0], [3.0, 4.0]]
        up = m.upsample_grid(heights, 1)
        self.assertEqual(up, heights)
        self.assertIsNot(up, heights)

    def test_linear_ramp_stays_linear_away_from_the_grid_edges(self):
        # The two outer cells clamp their off-grid Catmull-Rom neighbour
        # rather than extrapolating the line (see _catmull_rom_1d's
        # docstring), so only the interior segments are checked here.
        size = 8
        factor = 4
        heights = [[10.0 * col for col in range(size)] for _row in range(size)]
        up = m.upsample_grid(heights, factor)
        for row in range(size):
            for j in range(factor, (size - 2) * factor + 1):
                self.assertAlmostEqual(up[row * factor][j], 10.0 * j / factor, places=6)

    def test_single_spike_spreads_with_the_catmull_rom_half_step_weights(self):
        size = 6
        heights = [[0.0] * size for _ in range(size)]
        heights[3][3] = 100.0
        up = m.upsample_grid(heights, 2)
        # Exact original sample (row 3, col 3) at (6, 6).
        self.assertAlmostEqual(up[6][6], 100.0, places=9)
        # One half-step away on a single axis: weight 0.5625.
        self.assertAlmostEqual(up[6][5], 0.5625 * 100.0, places=9)
        self.assertAlmostEqual(up[5][6], 0.5625 * 100.0, places=9)
        self.assertAlmostEqual(up[6][7], 0.5625 * 100.0, places=9)
        self.assertAlmostEqual(up[7][6], 0.5625 * 100.0, places=9)
        # Two half-steps away on a single axis (the outer tap): weight -0.0625.
        self.assertAlmostEqual(up[6][3], -0.0625 * 100.0, places=9)
        self.assertAlmostEqual(up[3][6], -0.0625 * 100.0, places=9)
        # Half-step away on BOTH axes: the two 1D weights multiply.
        self.assertAlmostEqual(up[5][5], 0.5625 * 0.5625 * 100.0, places=9)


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
        self.assertLessEqual(abs(origin[0]), 4.0)
        self.assertLessEqual(abs(origin[1]), 4.0)

    def test_clamps_outside_terrain_block_to_edge_value(self):
        heights = [[float(r * 256 + c) for c in range(256)] for r in range(256)]
        mission = FakeMission((2000.0, 2000.0, 1024.0, 1024.0))
        grid, _origin = m.crop_grid(heights, mission)
        expected = max(0, min(65535, int(round(heights[255][255] * 32.0))))
        self.assertEqual(grid[-1][-1], expected)

    def test_factor_matches_upsample_grids_own_sample_count_rule(self):
        # An upsample_grid(factor=2)-refined 511x511/4 m grid, cropped at
        # the same 4 m pitch and factor=2, yields exactly (base - 1) * 2 + 1
        # crop cells per axis over the same MissionArea as the un-upsampled
        # 8 m crop's own (base) cells -- not base * 2 (crop_grid's docstring:
        # re-deriving the sample count from span / output_cell_m alone would
        # silently pad one extra clamped-edge row/column here).
        size = 256
        heights = [[float(r * size + c) for c in range(size)] for r in range(size)]
        mission = FakeMission((-512.0, -512.0, 1024.0, 1024.0))
        base_grid, base_origin = m.crop_grid(heights, mission)
        base = len(base_grid)

        up_heights = m.upsample_grid(heights, 2)
        fine_grid, fine_origin = m.crop_grid(up_heights, mission, source_cell_m=4.0,
                                             output_cell_m=4.0, factor=2)
        self.assertEqual(len(fine_grid), (base - 1) * 2 + 1)
        self.assertEqual(len(fine_grid[0]), (base - 1) * 2 + 1)
        for got in base_origin:
            self.assertLessEqual(abs(got), 4.0)
        for got in fine_origin:
            self.assertLessEqual(abs(got), 2.0)


def _patterned(rows, cols):
    # Every vertex distinct from its neighbours, all heights whole metres within u16 range.
    return [[float((r * 37 + c * 11) % 2000) for c in range(cols)] for r in range(rows)]


def _u16(h):
    return max(0, min(65535, int(round(h * m.TER_HEIGHT_UNITS_PER_METER))))


class CropGridVertexSnapTest(unittest.TestCase):
    """crop_grid samples only source vertices, origin = centre of the snapped lattice."""

    def _corner_index(self, grid, origin, mission, cell, out_cell):
        rows, cols = len(grid), len(grid[0])
        ox, oy, _ = mission.terrain_origin_m
        x0 = origin[0] - (cols - 1) / 2.0 * out_cell
        y0 = origin[1] - (rows - 1) / 2.0 * out_cell
        kx, ky = (x0 - ox) / cell, (y0 - oy) / cell
        self.assertAlmostEqual(kx, round(kx), places=6)
        self.assertAlmostEqual(ky, round(ky), places=6)
        return int(round(ky)), int(round(kx))

    def _check_every_sample_is_its_vertex(self, heights, mission, wrap, cell=8.0):
        grid, origin = m.crop_grid(heights, mission, wrap=wrap)
        r0, c0 = self._corner_index(grid, origin, mission, cell, cell)
        nr, nc = len(heights), len(heights[0])
        for r, row in enumerate(grid):
            for c, got in enumerate(row):
                if wrap:
                    want = heights[(r0 + r) % nr][(c0 + c) % nc]
                else:
                    want = heights[min(max(r0 + r, 0), nr - 1)][min(max(c0 + c, 0), nc - 1)]
                self.assertEqual(got, _u16(want), (r, c))
        return grid, origin

    def test_even_count_samples_vertices_not_midpoints(self):
        heights = _patterned(256, 256)
        mission = FakeMission((-512.0, -512.0, 1024.0, 1024.0), terrain_origin_m=(-1024.0, -1024.0, 0.0))
        grid, _ = self._check_every_sample_is_its_vertex(heights, mission, wrap=False)
        self.assertEqual(len(grid) % 2, 0)
        self.assertEqual(len(grid[0]) % 2, 0)
        for row in grid:
            for a, b in zip(row, row[1:]):
                self.assertNotEqual(a, b)

    def test_odd_count_samples_vertices(self):
        heights = _patterned(256, 256)
        mission = FakeMission((-500.0, -500.0, 1016.0, 1016.0), terrain_origin_m=(-1024.0, -1024.0, 0.0))
        grid, _ = self._check_every_sample_is_its_vertex(heights, mission, wrap=False)
        self.assertEqual(len(grid) % 2, 1)

    def test_origin_within_half_a_cell_of_area_centre_and_tie_goes_plus(self):
        # Centre 0 on a vertex lattice with an even count: the west/south sample sits exactly
        # half a cell between two vertices, so the snap goes towards +x / +y.
        mission = FakeMission((-512.0, -512.0, 1024.0, 1024.0), terrain_origin_m=(-1024.0, -1024.0, 0.0))
        _, origin = m.crop_grid(_patterned(256, 256), mission)
        self.assertGreater(origin[0], 0.0)
        self.assertGreater(origin[1], 0.0)
        self.assertLessEqual(origin[0], 4.0)
        self.assertLessEqual(origin[1], 4.0)

    def test_off_tie_area_snaps_to_nearest_vertex(self):
        for shift in (-3.0, -1.0, 1.0, 3.0):
            with self.subTest(shift=shift):
                mission = FakeMission((-512.0 + shift, -512.0 - shift, 1024.0, 1024.0),
                                      terrain_origin_m=(-1024.0, -1024.0, 0.0))
                grid, origin = self._check_every_sample_is_its_vertex(_patterned(256, 256), mission,
                                                                      wrap=False)
                self.assertLessEqual(abs(origin[0] - shift), 4.0)
                self.assertLessEqual(abs(origin[1] + shift), 4.0)

    def test_refined_pitch_samples_refined_vertices(self):
        heights = _patterned(511, 511)
        mission = FakeMission((-512.0, -512.0, 1024.0, 1024.0), terrain_origin_m=(-1024.0, -1024.0, 0.0))
        grid, origin = m.crop_grid(heights, mission, source_cell_m=4.0, output_cell_m=4.0, factor=2)
        r0, c0 = self._corner_index(grid, origin, mission, 4.0, 4.0)
        for r in (0, 1, len(grid) // 2, len(grid) - 1):
            for c in (0, 1, len(grid[0]) // 2, len(grid[0]) - 1):
                self.assertEqual(grid[r][c], _u16(heights[r0 + r][c0 + c]))


class CropGridWrapTest(unittest.TestCase):

    def _run(self, heights, mission):
        return CropGridVertexSnapTest("run")._check_every_sample_is_its_vertex(
            heights, mission, wrap=True)

    def test_crop_off_the_east_and_north_edge_reads_tiled_heights(self):
        heights = _patterned(256, 256)
        # Terrain covers [0, 2048) with period 2048; the crop runs well past both far edges.
        mission = FakeMission((1900.0, 1900.0, 512.0, 512.0))
        grid, _ = self._run(heights, mission)
        clamped, _ = m.crop_grid(heights, mission, wrap=False)
        # The north-east corner block lies past both edges: clamped it is one edge value.
        self.assertEqual(len(set(clamped[-1][-5:])), 1)
        self.assertGreater(len(set(grid[-1][-5:])), 1)

    def test_crop_off_the_west_and_south_edge_reads_tiled_heights(self):
        mission = FakeMission((-300.0, -300.0, 512.0, 512.0))
        self._run(_patterned(256, 256), mission)

    def test_non_square_grid_wraps_each_axis_by_its_own_count(self):
        mission = FakeMission((400.0, 280.0, 64.0, 64.0))
        self._run(_patterned(40, 56), mission)

    def test_wrap_matches_clamp_when_the_crop_stays_inside(self):
        heights = _patterned(256, 256)
        mission = FakeMission((-256.0, -256.0, 512.0, 512.0), terrain_origin_m=(-1024.0, -1024.0, 0.0))
        self.assertEqual(m.crop_grid(heights, mission, wrap=True),
                         m.crop_grid(heights, mission, wrap=False))


class CropGridU16RuleTest(unittest.TestCase):
    """grid_u16 = clamp(round(h * TER_HEIGHT_UNITS_PER_METER), 0, 65535), half to even."""

    MISSION = FakeMission((-64.0, -64.0, 128.0, 128.0), terrain_origin_m=(-128.0, -128.0, 0.0))

    def _constant(self, h):
        grid, _ = m.crop_grid([[h] * 32 for _ in range(32)], self.MISSION)
        values = {v for row in grid for v in row}
        self.assertEqual(len(values), 1, values)
        return values.pop()

    def test_scale_is_the_ter_unit(self):
        self.assertEqual(self._constant(10.0), round(10.0 * m.TER_HEIGHT_UNITS_PER_METER))

    def test_half_units_round_to_even(self):
        unit = 1.0 / m.TER_HEIGHT_UNITS_PER_METER
        self.assertEqual(self._constant(2.5 * unit), 2)
        self.assertEqual(self._constant(3.5 * unit), 4)

    def test_negative_heights_clamp_to_zero(self):
        self.assertEqual(self._constant(-5.0), 0)

    def test_heights_above_the_u16_range_clamp_to_65535(self):
        self.assertEqual(self._constant(70000.0 / m.TER_HEIGHT_UNITS_PER_METER), 65535)
        self.assertEqual(self._constant(65535.0 / m.TER_HEIGHT_UNITS_PER_METER), 65535)


class SpawnBoxesTest(unittest.TestCase):

    def test_east_west_axis(self):
        boxes = m.spawn_boxes((-1024.0, -1024.0, 2048.0, 2048.0),
                              [(1, -800.0, 0.0, 0.0), (2, 800.0, 0.0, 0.0)],
                              m.SPAWN_BOX_MIN_BEHIND_M)
        length = 1600.0
        across = m.SPAWN_BOX_ACROSS_FRACTION * length
        xs1 = sorted({p[0] for p in boxes[1]})
        xs2 = sorted({p[0] for p in boxes[2]})
        self.assertEqual(xs1, [-1024.0, -800.0 - m.SPAWN_BOX_MIN_BEHIND_M])
        self.assertEqual(xs2, [800.0 + m.SPAWN_BOX_MIN_BEHIND_M, 1024.0])
        ys1 = sorted({p[1] for p in boxes[1]})
        self.assertEqual(ys1, [-across, across])

    def test_south_north_axis(self):
        boxes = m.spawn_boxes((-1024.0, -1024.0, 2048.0, 2048.0),
                              [(1, 0.0, -800.0, 0.0), (2, 0.0, 800.0, 0.0)],
                              m.SPAWN_BOX_MIN_BEHIND_M)
        ys1 = sorted({p[1] for p in boxes[1]})
        ys2 = sorted({p[1] for p in boxes[2]})
        self.assertEqual(ys1, [-1024.0, -800.0 - m.SPAWN_BOX_MIN_BEHIND_M])
        self.assertEqual(ys2, [800.0 + m.SPAWN_BOX_MIN_BEHIND_M, 1024.0])

    def test_rear_fraction_not_exceeding_min_behind_raises(self):
        with self.assertRaises(ValueError):
            m.spawn_boxes((-1024.0, -1024.0, 2048.0, 2048.0),
                          [(1, -10.0, 0.0, 0.0), (2, 10.0, 0.0, 0.0)], m.SPAWN_BOX_MIN_BEHIND_M)


class BuildManifestTest(unittest.TestCase):

    def test_keys_and_values(self):
        mission = FakeMission((-256.0, -256.0, 512.0, 512.0), terrain_origin_m=(-1024.0, -1024.0, 0.0))
        mission.flags = [(1, -200.0, 0.0, 10.0), (2, 200.0, 0.0, 10.0)]
        mission.interiors = [
            (-190.0, 0.0, 10.0, 90.0, "near.dif"),
            (5000.0, 5000.0, 0.0, 0.0, "far.dif"),
            (10.0, 10.0, 0.0, 0.0, "arock1.dif"),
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
        # 2 pedestals + 2 buildings (near.dif and far.dif -- no radius filter
        # any more); arock1.dif classifies to None and is skipped.
        self.assertEqual(len(manifest["structures"]), 4)
        self.assertEqual({z["team"] for z in manifest["spawn_zones"]}, {1, 2})
        self.assertEqual(manifest["skybox"], {
            "equirect": "skybox/snowy_park_01.jpg",
            "face_size": 512,
            "yaw_deg": 0.0,
        })
        # Flag z = terrain height (10 m) + FLAG_Z_OFFSET_MM (1000 mm).
        flag1 = next(o for o in manifest["objectives"] if o["team"] == 1)
        self.assertEqual(flag1["position_mm"][2], 11000.0)

    def test_cell_m_sets_cell_size_mm_and_the_crop_extent(self):
        mission = FakeMission((-256.0, -256.0, 512.0, 512.0), terrain_origin_m=(-1024.0, -1024.0, 0.0))
        mission.flags = [(1, -200.0, 0.0, 10.0), (2, 200.0, 0.0, 10.0)]
        mission.interiors = []
        heights = [[10.0 for _c in range(511)] for _r in range(511)]
        grid, origin = m.crop_grid(heights, mission, source_cell_m=4.0, output_cell_m=4.0, factor=2)
        manifest = m.build_manifest("katabatic_t2", mission, grid, origin,
                                    "skybox/snowy_park_01.jpg", cell_m=4.0)
        self.assertEqual(manifest["cell_size_mm"], 4000)
        flag1 = next(o for o in manifest["objectives"] if o["team"] == 1)
        self.assertEqual(flag1["position_mm"][2], 11000.0)

    def test_distant_tower_becomes_a_box_a_distant_rock_does_not(self):
        mission = FakeMission((-256.0, -256.0, 512.0, 512.0), terrain_origin_m=(-1024.0, -1024.0, 0.0))
        mission.flags = [(1, -200.0, 0.0, 10.0), (2, 200.0, 0.0, 10.0)]
        mission.interiors = [
            (500.0, 500.0, 0.0, 0.0, "stowr6.dif"),
            (-500.0, -500.0, 0.0, 0.0, "srock8.dif"),
        ]
        heights = [[10.0 for _c in range(256)] for _r in range(256)]
        grid, origin = m.crop_grid(heights, mission)
        manifest = m.build_manifest("katabatic_t2", mission, grid, origin,
                                    "skybox/snowy_park_01.jpg")
        # 2 pedestals + the tower; the rock is skipped.
        self.assertEqual(len(manifest["structures"]), 3)
        towers = [s for s in manifest["structures"] if s["half_mm"] == m.TOWER_HALF_MM]
        self.assertEqual(len(towers), 1)
        self.assertEqual(towers[0]["center_mm"][2], m.TOWER_HALF_MM[2])
        self.assertTrue(towers[0]["ground_relative"])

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


def _png_dims(path):
    with open(path, "rb") as f:
        data = f.read(24)
    return struct.unpack(">II", data[16:24])


class MainCliTest(unittest.TestCase):

    def _write_mis_ter_fixture(self, tmp):
        mis_path = Path(tmp) / "fixture.mis"
        ter_path = Path(tmp) / "fixture.ter"
        mis_path.write_text(
            'new SimGroup(MissionGroup) {\n'
            '    new TerrainBlock(Terrain) {\n'
            '        position = "-1024 -1024 0";\n'
            '        squareSize = "8";\n'
            '    };\n'
            '    new MissionArea(MissionArea) {\n'
            '        area = "-512 -512 1024 1024";\n'
            '    };\n'
            '    new SimGroup(Team1) {\n'
            '        new Item() { dataBlock = "Flag"; position = "-400 0 3.125"; };\n'
            '    };\n'
            '    new SimGroup(Team2) {\n'
            '        new Item() { dataBlock = "Flag"; position = "400 0 3.125"; };\n'
            '    };\n'
            '};\n')
        buf = bytearray(1 + 256 * 256 * 2)  # every sample = 100 -> 3.125 m
        for i in range(256 * 256):
            struct.pack_into("<H", buf, 1 + i * 2, 100)
        ter_path.write_bytes(bytes(buf))
        return str(mis_path), str(ter_path)

    def test_mis_ter_upsample_2_writes_expected_dimensions_and_cell_size(self):
        with tempfile.TemporaryDirectory() as tmp:
            mis_path, ter_path = self._write_mis_ter_fixture(tmp)
            out_dir = str(Path(tmp) / "out")
            rc = m.main([
                "--mis", mis_path, "--ter", ter_path, "--name", "clitest",
                "--skybox", "skybox/x.png", "--out", out_dir, "--upsample", "2",
            ])
            self.assertEqual(rc, 0)
            with open(Path(out_dir) / "clitest.json") as f:
                manifest = json.load(f)
            self.assertEqual(manifest["cell_size_mm"], 4000)
            cols_base = round((1024.0 + 2 * m.CROP_MARGIN_M) / 8.0)
            expected = 2 * (cols_base - 1) + 1
            width, height = _png_dims(Path(out_dir) / "clitest_layer0.png")
            self.assertEqual(width, expected)
            self.assertEqual(height, expected)

    def test_r16_with_mis_is_rejected(self):
        rc = m.main([
            "--r16", "unused.r16", "--r16-size", "2", "2", "--height-range-m", "0", "10",
            "--mis", "unused.mis", "--name", "x", "--skybox", "skybox/x.png", "--out", "/tmp/out",
        ])
        self.assertEqual(rc, 2)

    def test_heightmap_png16_without_height_range_is_rejected(self):
        rc = m.main([
            "--heightmap-png16", "unused.png", "--name", "x", "--skybox", "skybox/x.png",
            "--out", "/tmp/out",
        ])
        self.assertEqual(rc, 2)

    def test_r16_size_byte_mismatch_is_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            r16_path = Path(tmp) / "bad.r16"
            r16_path.write_bytes(b"\x00" * 7)  # not 2*2*2 = 8 bytes
            rc = m.main([
                "--r16", str(r16_path), "--r16-size", "2", "2", "--height-range-m", "0", "10",
                "--name", "x", "--skybox", "skybox/x.png", "--out", str(Path(tmp) / "out"),
            ])
            self.assertEqual(rc, 2)


def _grid(rows, cols):
    return [[(row * 131 + col * 17) % 65536 for col in range(cols)] for row in range(rows)]


class UnsampleGridTest(unittest.TestCase):

    def test_inverts_upsample_grid_at_offset_zero(self):
        source = [[float((row * 7 + col * 3) % 11) for col in range(5)] for row in range(5)]
        up = [[round(v * 32) for v in row] for row in m.upsample_grid(source, 2)]
        expected = [[round(v * 32) for v in row] for row in source]
        self.assertEqual(m.unsample_grid(up, 2, 0), expected)

    def test_offset_recovers_interior_originals_of_a_cropped_grid(self):
        source = [[float((row * 5 + col * 9) % 13) for col in range(6)] for row in range(6)]
        up = [[round(v * 32) for v in row] for row in m.upsample_grid(source, 2)]
        cropped = [row[1:-1] for row in up[1:-1]]
        expected = [[round(v * 32) for v in row[1:-1]] for row in source[1:-1]]
        self.assertEqual(m.unsample_grid(cropped, 2, 1), expected)

    def test_samples_at_factor_three_and_four(self):
        for factor in (3, 4):
            levels = _grid(2 * factor + 1, 3 * factor + 1)
            result = m.unsample_grid(levels, factor, 0)
            self.assertEqual(len(result), 3)
            self.assertEqual(len(result[0]), 4)
            for r, row in enumerate(result):
                for c, value in enumerate(row):
                    self.assertEqual(value, levels[r * factor][c * factor])

    def test_non_square_grid_with_offset(self):
        levels = _grid(7, 11)  # (7-1-2)/2 = 2, (11-1-2)/2 = 4
        result = m.unsample_grid(levels, 2, 1)
        self.assertEqual(result, [[levels[1 + 2 * r][1 + 2 * c] for c in range(5)]
                                  for r in range(3)])

    def test_smallest_valid_grid(self):
        self.assertEqual(m.unsample_grid([[42]], 2, 0), [[42]])
        levels = _grid(3, 3)
        self.assertEqual(m.unsample_grid(levels, 2, 1), [[levels[1][1]]])

    def test_values_are_copied_unchanged(self):
        levels = [[0, 65535, 1], [7, 9, 8], [65535, 3, 0]]
        self.assertEqual(m.unsample_grid(levels, 2, 0), [[0, 1], [65535, 0]])

    def test_input_is_not_modified(self):
        levels = _grid(5, 5)
        before = [list(row) for row in levels]
        m.unsample_grid(levels, 2, 0)
        self.assertEqual(levels, before)

    def test_violations_raise_value_error(self):
        cases = {
            "factor 1": (_grid(5, 5), 1, 0),
            "factor 0": (_grid(5, 5), 0, 0),
            "offset == factor": (_grid(5, 5), 2, 2),
            "negative offset": (_grid(5, 5), 2, -1),
            "width does not fit": (_grid(5, 6), 2, 0),
            "height does not fit": (_grid(6, 5), 2, 0),
            "too small for offset": (_grid(1, 1), 2, 1),
            "empty grid": ([], 2, 0),
            "empty rows": ([[], []], 2, 0),
            "ragged rows": ([[1, 2, 3], [1, 2], [1, 2, 3]], 2, 0),
        }
        for name, (levels, factor, offset) in cases.items():
            with self.subTest(name):
                with self.assertRaises(ValueError):
                    m.unsample_grid(levels, factor, offset)

    def test_width_and_height_errors_name_the_failing_axis(self):
        with self.assertRaisesRegex(ValueError, "width"):
            m.unsample_grid(_grid(5, 6), 2, 0)
        with self.assertRaisesRegex(ValueError, "height"):
            m.unsample_grid(_grid(6, 5), 2, 0)


class UnsampleManifestTest(unittest.TestCase):

    def _manifest(self, **extra):
        manifest = {"name": "x", "cell_size_mm": 4000}
        manifest.update(extra)
        manifest["layers"] = [{"heightmap": "x_layer0.png", "style": {"a": [1, 2]}}]
        manifest["objectives"] = [{"kind": "flag_stand", "team": 1}]
        return manifest

    def test_multiplies_cell_size_and_refine(self):
        result = m.unsample_manifest(self._manifest(refine=4), 2)
        self.assertEqual(result["cell_size_mm"], 8000)
        self.assertEqual(result["refine"], 8)

    def test_absent_refine_becomes_the_factor_after_cell_size(self):
        source = self._manifest()
        result = m.unsample_manifest(source, 3)
        self.assertEqual(result["refine"], 3)
        keys = list(result)
        self.assertEqual(keys.index("refine"), keys.index("cell_size_mm") + 1)
        self.assertEqual([k for k in keys if k != "refine"], list(source))

    def test_other_keys_equal_and_in_order(self):
        source = self._manifest(refine=2)
        result = m.unsample_manifest(source, 2)
        self.assertEqual(list(result), list(source))
        for key in source:
            if key not in ("cell_size_mm", "refine"):
                self.assertEqual(result[key], source[key])

    def test_input_not_modified_and_result_is_a_deep_copy(self):
        source = self._manifest(refine=2)
        snapshot = json.loads(json.dumps(source))
        result = m.unsample_manifest(source, 2)
        self.assertEqual(source, snapshot)
        result["layers"][0]["style"]["a"].append(3)
        self.assertEqual(source, snapshot)

    def test_violations_raise_value_error(self):
        two_layers = self._manifest()
        two_layers["layers"] = two_layers["layers"] * 2
        no_layers = self._manifest()
        del no_layers["layers"]
        missing_cell = self._manifest()
        del missing_cell["cell_size_mm"]
        cases = {
            "two layers": two_layers,
            "no layers": no_layers,
            "missing cell_size_mm": missing_cell,
            "float cell_size_mm": self._manifest(cell_size_mm=4000.5),
            "zero cell_size_mm": self._manifest(cell_size_mm=0),
            "bool cell_size_mm": self._manifest(cell_size_mm=True),
            "non-int refine": self._manifest(refine=1.5),
            "zero refine": self._manifest(refine=0),
        }
        for name, manifest in cases.items():
            with self.subTest(name):
                with self.assertRaises(ValueError):
                    m.unsample_manifest(manifest, 2)


class UnsampleModeTest(unittest.TestCase):

    def _source(self, tmp, rows=9, cols=5, **extra):
        manifest = {"name": "fx", "cell_size_mm": 4000}
        manifest.update(extra)
        manifest["layers"] = [{"heightmap": "fx_layer0.png"}]
        manifest["skybox"] = "skybox/x.png"
        manifest_path = Path(tmp) / "fx.json"
        manifest_path.write_text(json.dumps(manifest, indent=2) + "\n")
        png_path = Path(tmp) / "fx_layer0.png"
        m.write_png16(str(png_path), _grid(rows, cols))
        return manifest, manifest_path, png_path

    @unittest.skipUnless(_HAVE_PIL, "Pillow not installed")
    def test_rewrites_heightmap_and_manifest(self):
        with tempfile.TemporaryDirectory() as tmp:
            manifest, manifest_path, png_path = self._source(tmp, refine=2)
            before = m.read_heightmap_png16(str(png_path))
            rc = m.main(["--unsample", str(manifest_path), "--factor", "2", "--offset", "0"])
            self.assertEqual(rc, 0)
            self.assertEqual(_png_dims(png_path), (3, 5))
            self.assertEqual(m.read_heightmap_png16(str(png_path)),
                             m.unsample_grid(before, 2, 0))
            text = manifest_path.read_text()
            self.assertTrue(text.endswith("\n"))
            written = json.loads(text)
            self.assertEqual(list(written), list(manifest))
            expected = dict(manifest, cell_size_mm=8000, refine=4)
            self.assertEqual(written, expected)

    @unittest.skipUnless(_HAVE_PIL, "Pillow not installed")
    def test_offset_crops_the_outer_ring(self):
        with tempfile.TemporaryDirectory() as tmp:
            _, manifest_path, png_path = self._source(tmp, rows=7, cols=11)
            before = m.read_heightmap_png16(str(png_path))
            rc = m.main(["--unsample", str(manifest_path), "--factor", "2", "--offset", "1"])
            self.assertEqual(rc, 0)
            self.assertEqual(_png_dims(png_path), (5, 3))
            self.assertEqual(m.read_heightmap_png16(str(png_path)),
                             m.unsample_grid(before, 2, 1))
            self.assertEqual(json.loads(manifest_path.read_text())["refine"], 2)

    def test_rejections_exit_2_and_leave_both_files_untouched(self):
        cases = {
            "with --rezone": ["--rezone", "{m}"],
            "with an input route": ["--r16", "x.r16", "--r16-size", "2", "2"],
            "with --name": ["--name", "x"],
            "with --out": ["--out", "{tmp}/out"],
            "factor 1": ["--factor", "1"],
            "offset equal to factor": ["--factor", "2", "--offset", "2"],
            "grid does not fit": ["--factor", "3"],
        }
        for name, extra in cases.items():
            with self.subTest(name), tempfile.TemporaryDirectory() as tmp:
                _, manifest_path, png_path = self._source(tmp)
                manifest_bytes = manifest_path.read_bytes()
                png_bytes = png_path.read_bytes()
                args = ["--unsample", str(manifest_path)] + [
                    a.format(m=manifest_path, tmp=tmp) for a in extra]
                with mock.patch("sys.stderr"):
                    rc = m.main(args)
                self.assertEqual(rc, 2)
                self.assertEqual(manifest_path.read_bytes(), manifest_bytes)
                self.assertEqual(png_path.read_bytes(), png_bytes)


if __name__ == "__main__":
    unittest.main()
