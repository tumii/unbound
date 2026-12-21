# Saving a map source can leave a folder the editor no longer lists

Area: serve
Where: `src/unbound/serve/map_editor_api.cpp` (`saveMap`)

List and open accept a source whose one root manifest has any name; save requires `<n>.json` and keeps the files it was not sent. For a folder whose manifest is `level.json`, saving the opened files back is refused with 400, and saving with `<n>.json` returns 200 but leaves two manifests, so the map drops out of the list and is 404 to open or bake. No source in the repo is affected: every manifest is named after its folder. Also, a save naming both `a` and `a/b` passes the checks and then fails on disk with 500, after files may already be replaced. Done when save refuses both cases before it writes, or handles them.
