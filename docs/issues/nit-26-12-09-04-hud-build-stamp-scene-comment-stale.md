# hud_build_stamp.sh header names the stamp without the game version

Severity: nit
Where: tools/scene_viewer/scenes/hud_build_stamp.sh, header comment

The comment describes the correct picture as `<8 hex>_lnx tutorial_tdm`; stamp line 1 is now `<version>_<8 hex>_lnx` (e.g. `2650A_e95cb747_lnx`), so a reader checking shots against the comment expects the wrong string.
Done when the comment names `<version>_<8 hex>_lnx`.
