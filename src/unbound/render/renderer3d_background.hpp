/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <memory>

#include "src/unbound/render/mesh_quality.hpp"
#include "src/unbound/render/renderer_api.hpp"

// The 3D backend's factories for interactive runs: the faction suit meshes are built on worker
// threads after construction, so the window shows its first frame at once.
namespace unbound {

/// \brief `create3dRenderer(window, width, height, ui_scale_percent, mesh_quality)`, except
///   that the faction suit meshes are built on worker threads (`SuitMeshBuilder` with
///   `suitMeshBuildThreads(std::thread::hardware_concurrency())`): construction builds only
///   `buildStartSuitMeshUpload(mesh_quality)`. Until the builder is ready a `k_mesh` scene is
///   drawn as `k_body` (`effectiveSuitModel`); the first `drawFrame` after it is ready swaps the
///   full upload in and prints `[render] suit meshes ready after <s.s> s (upload <ms> ms)` to
///   stdout. From then on every frame draws as `create3dRenderer`'s would. Destroying the
///   renderer before then waits for the suit builds in flight.
/// \pre as `create3dRenderer`.
std::unique_ptr<Renderer> create3dRendererBuildingSuits(void* window, int width, int height,
                                                        int ui_scale_percent,
                                                        render::MeshQuality mesh_quality);

/// \brief The same for `map`: then every stage of `mapStages(map)` in order, as
///   `create3dRenderer(window, map, ...)`.
/// \pre as `create3dRenderer(window, map, ...)`.
std::unique_ptr<Renderer> create3dRendererBuildingSuits(void* window, GameMap const& map, int width,
                                                        int height, int ui_scale_percent,
                                                        render::MeshQuality mesh_quality);

}  // namespace unbound
