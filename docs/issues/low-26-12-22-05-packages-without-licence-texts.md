# The packages carry no licence texts

Area: dist
Where: `dist/BUILD.bazel` (`:data`, `:linux_bin`, `:windows_bin`, `:raw_ubd_zip`), `maps/dangerous_crossing_t2_source/skybox/`

`dist/BUILD.bazel` names no licence file, so the client and server packages hold neither the project's `LICENSE.md` nor the notices of the libraries compiled into them. `third_party/json` (in the client and in `map_compile`) is MIT and asks for its notice in every copy.
Found with it: `maps/dangerous_crossing_t2_source/skybox/` holds the same `kloofendal_overcast_puresky.jpg` as `maps/t2_dangerous_crossing_source/skybox/`, but not its `LICENSE.txt` (Poly Haven, CC0), so `unbound-maps-raw-ubd.zip` ships the image without its origin. CC0 asks for no credit, but `LICENSE.md` claims everything outside `third_party/` for the project.
Done when every package holds `LICENSE.md` and the notices of what it links, checked by the layout tests, and both skybox folders name the origin. Wanted before a public release.
