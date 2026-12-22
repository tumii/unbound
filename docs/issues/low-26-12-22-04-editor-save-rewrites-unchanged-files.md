# Saving a map in the editor rewrites files that did not change

Area: maps
Where: `maps/tools/editor/model.js` (`toBundle`, `fromBundle`), `maps/tools/editor/frames.js` (`decode`)

`toBundle` encodes every layer PNG anew and writes `editor.json`, so one edited box leaves five changed files in `git status`: the manifest, an untracked `editor.json` and three layer images with the same samples in another compression (seen in Chromium on a copy of `ubdev_testbed`). Close by, all harmless for the shipped maps: a file name that is not valid UTF-8 comes back changed from `decode`, so a save writes it a second time under the new name (the server accepts such names; neither header says so), and `fromBundle` drops files named `__proto__` or `constructor`, which a downloaded bundle then lacks.
Done when a save sends an untouched layer's original bytes, and the frame contract says what happens to a name that is not UTF-8.
