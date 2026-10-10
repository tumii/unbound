# ter_to_source.py: PNG16 input and upsample test

Area: tools
Where: tools/ter_to_source.py

Close the gaps in `tools/ter_to_source.py`; done when each item below is resolved.

- [ ] (a) No tool reads a PNG16 source back into the converter (the 256 x 256 input was reconstructed by hand). A `--from-png16` route would make regeneration reproducible.
- [ ] (b) There is no CLI-level test for `ter_to_source.py --upsample`.
