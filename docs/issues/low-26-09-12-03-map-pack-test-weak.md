# map_pack_test smoke test too weak and reads private symbol

Area: tools
Where: maps/tools/map_pack_test.py

`map_pack_test.py`'s smoke test asserts `check_bundle` clean, not the byte-exact pack-to-unpack diff the acceptance criterion names (a manual diff on all sources was identical). It also reads the module-private `_PNG_SIGNATURE`. Make the test assert a byte-exact round trip of every map source and use a public constant.
