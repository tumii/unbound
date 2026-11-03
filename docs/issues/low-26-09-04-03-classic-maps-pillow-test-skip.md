# Pillow cases in ter_to_source_test.py skip under Bazel py_test

Area: build/hygiene
Where: maps/tools/ter_to_source_test.py

Inside Bazel's py_test sandbox Pillow is not on `sys.path`, so the two Pillow cases in `ter_to_source_test.py` skip there (`OK (skipped=2)`); they run only under plain `python3 -m unittest`. Provide Pillow to the test target.
