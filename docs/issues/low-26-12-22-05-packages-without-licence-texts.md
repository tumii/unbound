# The packages carry no licence texts

Area: dist
Where: `dist/BUILD.bazel` (`:data`, `:linux_bin`, `:windows_bin`, `:raw_ubd_zip`)

`dist/BUILD.bazel` names no licence file, so the client and server packages hold neither the project's `LICENSE.md` nor the notices of the libraries compiled into them. `third_party/json` (in the client and in `map_compile`) is MIT and asks for its notice in every copy.
Done when every package holds `LICENSE.md` and the notices of what it links, checked by the layout tests. Wanted before a public release.
