# clip_edit unit test depends on fc-match being installed

Severity: nit. Area: tools/clip_edit tests.

`edit_test.py` `_real_run_with_fc_match` fakes `subprocess.run` but not `shutil.which`, and `_resolve_font` asks `shutil.which("fc-match")` first. On a host without fc-match, `test_fc_match_font_with_colon_refused` fails with "no font found" instead of checking the colon refusal, and the fc-match failure test passes only by accident.

Fix: fake `shutil.which` in the helper too (or skip with a reason when fc-match is absent, as the smoke test does).
