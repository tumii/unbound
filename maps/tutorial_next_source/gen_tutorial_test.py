"""gen_tutorial.py against its docstring: writing reproduces the checked-in outputs, --check exits 0
when both match and 1 naming the first differing output, build() returns {file name: bytes},
read_png16 gives rows with row 0 southmost."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "gen_tutorial.py")
OUTPUTS = ("tutorial_next.json", "tutorial_next_layer0.png")

sys.path.insert(0, HERE)
import gen_tutorial  # noqa: E402


def run(script, *args):
    return subprocess.run([sys.executable, script, *args], capture_output=True, text=True,
                          check=False)


class GenTutorialTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.script = os.path.join(self.dir, "gen_tutorial.py")
        shutil.copy(SCRIPT, self.script)

    def tearDown(self):
        shutil.rmtree(self.dir)

    def read(self, root, name):
        with open(os.path.join(root, name), "rb") as f:
            return f.read()

    def test_no_args_writes_the_checked_in_outputs_byte_for_byte(self):
        self.assertEqual(run(self.script).returncode, 0)
        for name in OUTPUTS:
            self.assertEqual(self.read(self.dir, name), self.read(HERE, name), name)

    def test_check_exits_zero_when_both_match(self):
        run(self.script)
        result = run(self.script, "--check")
        self.assertEqual(result.returncode, 0, result.stdout)

    def test_check_exits_one_naming_a_differing_output(self):
        run(self.script)
        for name in OUTPUTS:
            with open(os.path.join(self.dir, name), "ab") as f:
                f.write(b"x")
            result = run(self.script, "--check")
            self.assertEqual(result.returncode, 1, name)
            self.assertIn(name + " differs", result.stdout)
            run(self.script)

    def test_check_does_not_write(self):
        result = run(self.script, "--check")
        self.assertEqual(result.returncode, 1)
        for name in OUTPUTS:
            self.assertFalse(os.path.exists(os.path.join(self.dir, name)), name)

    def test_build_returns_the_outputs_by_file_name(self):
        outputs = gen_tutorial.build()
        self.assertEqual(sorted(outputs), sorted(OUTPUTS))
        for name, data in outputs.items():
            self.assertIsInstance(data, bytes)
            self.assertEqual(data, self.read(HERE, name), name)

    def test_read_png16_row_zero_is_the_south_edge(self):
        """The volcano stands in the north-west corner; the south edge is lowland."""
        rows = gen_tutorial.read_png16(os.path.join(HERE, "tutorial_next_layer0.png"))
        self.assertGreater(len(rows), 1)
        self.assertGreater(max(rows[-1]), max(rows[0]))


if __name__ == "__main__":
    unittest.main()
