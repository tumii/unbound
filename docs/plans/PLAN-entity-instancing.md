# PLAN-entity-instancing: entity draws as instanced batches from one record buffer

Status: ready
Pair: high
Backlog source: docs/backlog/MAJOR3-render-mesh-lod.md (item "draw count"; split out of docs/plans/PLAN-mesh-lod.md piece 4)
Concept sources: none (render-only; no guidance row covers draw submission)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The entity pass issues one GPU draw per recorded primitive: a CORE heavy alone records hundreds, and step P-PERF-09's 16 CORE heavies record thousands each frame. A draw costs about the same whether it has 40 triangles or 20,000, so the frame time goes into recording draws, not into triangles.
This plan moves every entity draw's per-draw data into one storage buffer uploaded once per frame. Consecutive draws of the same mesh then become one instanced draw, and the opaque list is ordered by mesh first.
The image stays the same: probe draw-instancing-1 rendered byte-identical frames both ways.

## Scope

- In:
  - Per-frame record buffer: every draw of the opaque, tube, translucent, outline and ghost-shell lists writes one `EntityInstance` record (today's vertex plus fragment uniforms, unchanged) into a GPU storage buffer, uploaded in a copy pass before the scene pass.
  - Batches: the opaque list is stably ordered by mesh range. Every list is then cut into runs of equal mesh ranges, and each run is one `SDL_DrawGPUIndexedPrimitives` with `num_instances` equal to the run length.
  - `entity.vert`, `entity.frag` and `tube.vert` read the record by index instead of from per-draw uniforms. The entity pipelines push one 16-byte draw parameter block per batch. The tube pipeline pushes it next to its unchanged `TubeVertUniforms`.
  - A scene-upload hook in `GpuContext::renderFrame`.
- Out (non-goals and follow-ups):
  - Shrinking the record (lighting table, mvp built in the shader): the record stays today's 144 + 176 bytes so the output stays bit-identical.
  - Fewer `add*` calls or cheaper CPU-side draw building (`render.agents`): stripe chains as skinned tubes and sub-pixel skipping are later pieces of PLAN-mesh-lod.
  - Batching tube skins with each other (each tube keeps its own `TubeVertUniforms` push, one draw each).
  - Multi-draw indirect, bindless.
  - `debug_mode` of `SDL_CreateGPUDevice` (no measured gain here, see "Current state").
  - The 2D backend, terrain, structures, sky, bloom.

## Current state

- `EntityRenderer` (`src/unbound/render/entity_renderer.{hpp,cpp}`, target `//src/unbound/render:entity_renderer`):
  - `begin()` clears five lists: `m_opaque`, `m_translucent`, `m_ghost_shell`, `m_outline` of `PendingDraw`, and `m_tubes` of `TubeDraw`. The `add*` calls append to them.
  - `render(cmd, pass)` (`entity_renderer.cpp:957-1067`) binds the shared vertex and index buffers once. The `record` lambda (`:972-1001`) then builds, per `PendingDraw`, an `EntityVertUniforms` (144 B: mvp, normal_matrix, radius_range) and an `EntityFragUniforms` (176 B: palette from the draw, glow and rim zeroed while `m_emissive` is false, tone_glow, `setFragLighting(draw.lighting)`, view with `skinPatternSwitch(draw.skin)` in w, clip, then `applyMeshView(frag, m_mesh_view)`). It pushes both and issues one `SDL_DrawGPUIndexedPrimitives(pass, num_indices, 1, first_index, vertex_offset, 0)`.
  - The order is fixed: opaque (or the opaque wire pipeline in `k_wireframe`), then tubes (tube or tube-wire pipeline, `TubeVertUniforms` 1232 B on vertex slot 0 plus the fragment block built at `:1011-1021`), then return in `k_clay`.
    - In `k_wireframe`, only the translucent list follows, unsorted, through the opaque wire pipeline.
    - Otherwise these follow: translucent, outline and ghost-shell, each `std::stable_sort`ed by `view_depth_mm` descending, each with its own pipeline.
  - Shaders are created by `createShader` (`:155-170`) with `num_uniform_buffers = 1` and no storage buffers. `m_tube_pipeline` uses `tube.vert` with `entity.frag` (`:320-325, :411-414`).
  - `MeshRange {first_index, num_indices, vertex_offset}` is private (`entity_renderer.hpp:542-546`).
- Uniform layouts: `EntityVertUniforms` and `EntityFragUniforms` live in `src/unbound/render/entity_shader_uniforms.hpp` (`static_assert` 144 and 176). `applyMeshView` lives in `mesh_view_uniforms.hpp:27`. `TubeVertUniforms` lives in `tube_skin.hpp:64` (1232 B).
- Shaders: `src/unbound/render/shaders/entity.vert` (`layout(set = 1, binding = 0) uniform VertParams`, outputs at locations 0-7), `entity.frag` (`layout(set = 3, binding = 0) uniform FragParams { ... } u;`, 33 uses of `u.`), and `tube.vert` (`layout(set = 1, binding = 0) uniform TubeParams`, the same outputs 0-7). The `.spv` files are checked in; after an edit, `tools/shaders/recompile.sh` regenerates them and `--check` names stale ones (`docs/STATUS.md` "Shaders").
- `GpuContext::renderFrame` (`gpu_context.{hpp,cpp}`, `:219-245`) starts `render.passes`, runs `ImGui_ImplSDLGPU3_PrepareDrawData` (its own copy pass) and begins the scene pass. It calls `scene_draw(cmd, pass)` when `scene_draw && has_depth`. It has no hook before the scene pass. Its one caller is `renderer3d_impl.cpp:1950`, whose lambda calls `m_entity->render(cmd, pass)` at `:1968`.
- Depth is reversed-Z with `k_depth_compare_op = SDL_GPU_COMPAREOP_GREATER` (`gpu_context.hpp:33`), which is strict. Between two opaque surfaces at exactly equal depth, the one drawn first wins.
- SDL 3.4.14 (`MODULE.bazel:95`), Vulkan only (SPIR-V, `gpu_context.cpp:21`):
  - SPIR-V resource sets (`SDL_gpu.h:2700-2712`): vertex storage buffers in set 0, vertex uniforms in set 1, fragment storage buffers in set 2, fragment uniforms in set 3. The binding index is the slot.
  - `SDL_BindGPUVertexStorageBuffers` is at `SDL_gpu.h:3445`. `SDL_BindGPUFragmentStorageBuffers` is its fragment twin.
  - `SDL_gpu.h:1535-1540`: `first_instance` is not portable with built-in instance IDs, "always pass 0". So the batch's first record goes in a pushed uniform, not in `first_instance`.
  - A uniform push writes into a ring buffer and the next draw rebinds the descriptor sets (`SDL_gpu_vulkan.c:5476-5495, 7820ff`).
- Measured (probe draw-instancing-1, `generated/probe/draw-instancing-1/`, BASE `6c4a7e0`; AMD RX 7700 XT, RADV, 1920x1080 offscreen; 16x8 unit spheres of 256 triangles; per-draw path = two pushes of 144 + 176 B plus a draw, as today; instanced path = upload of 160 B records plus one draw):

  | draws | per-draw record / frame (µs) | instanced record / frame (µs) | image |
  |---|---|---|---|
  | 1,000 | 147 / 314 | 7 / 162 | identical (hash equal, 0 differing pixels) |
  | 5,000 | 718 / 1,301 | 20 / 311 | identical |
  | 27,000 | 3,989 / 5,620 | 83 / 990 | identical |

  - With `debug_mode` true the figures are the same (5,658 vs 5,620 µs per frame at 27,000). No validation layer is installed on this machine.
  - The probe's records are 160 B; this plan's are 320 B. The copy is about 8.6 MB per frame at 27,000 draws, and the probe's 27,000-draw record time (83 µs) includes copying 4.3 MB.
- Per-agent draw counts today (probe agent-draws-3, `generated/probe/agent-draws-3/`, BASE `3986fe3`; mesh model, pitch level; draws = opaque + translucent + outline + ghost + tubes):

  | suit | MERC | CORE | DEEP |
  |---|---|---|---|
  | light | 350 | 372 | 133 |
  | medium | 643 | 685 | 197 |
  | heavy | 695 | 790 | 289 |

  - CORE heavy, by group:
    - carrier arms 541 (540 opaque, 1 tube);
    - thrusters 112 (96 opaque, 16 tubes);
    - suit body 107 (72 opaque, 7 translucent, 28 tubes);
    - weapon boxes 18;
    - arm 12 (2 tubes).
  - That is 47 tube draws per CORE heavy; tubes stay one draw each under this plan.
  - P-PERF-09's 16 CORE heavies record 16 x 790 = 12,640 draws.
  - The probe's per-draw path scales linearly (about 0.148 µs of recording per draw at 1,000, 5,000 and 27,000). At 12,640 draws that is about 1.9 ms of recording, against about 0.04 ms batched.
  - After this plan, those 16 agents issue the 752 tube draws, about one batch per distinct opaque mesh range, and the translucent runs.
- iGPU baseline from `docs/PLAYTEST.md` P-PERF-10 (16 CORE heavies, before the agent cull): `render.agents` 3.1 ms, `render.passes` 4.5 ms.
- Issues touched: none closed. `low-26-09-03-00-entity-renderer-test-seam.md` stays open; this plan adds a headless seam for batching only, not for the primitive geometry.

## Design

### Files

- New leaf `src/unbound/render/entity_instances.{hpp,cpp}`, target `//src/unbound/render:entity_instances`, deps `:entity_shader_uniforms` only. It holds the record layout, the draw parameter block, the batch rule, the opaque order and the capacity rule. No SDL.
- `entity_renderer.{hpp,cpp}`:
  - `MeshRange` becomes `using MeshRange = EntityMeshRange;`, with the same field names.
  - New public `prepare(SDL_GPUCommandBuffer*)`.
  - Private members: `SDL_GPUBuffer* m_instance_buffer`, `SDL_GPUTransferBuffer* m_instance_upload`, `std::uint32_t m_instance_capacity` (records), `bool m_prepared`, and one `std::vector<EntityDrawBatch>` per list plus the tubes' first record.
  - `render` is rewritten. `createShader` takes the uniform and storage-buffer counts.
- `gpu_context.{hpp,cpp}`: `using SceneUpload = std::function<void(SDL_GPUCommandBuffer*)>;` and a trailing parameter `SceneUpload const& scene_upload = {}` on `renderFrame`. It is called after `ImGui_ImplSDLGPU3_PrepareDrawData` and before the scene pass begins, under the same condition as `scene_draw` (`scene_draw && has_depth`).
- `renderer3d_impl.cpp:1950`: passes `[&](SDL_GPUCommandBuffer* cmd) { m_entity->prepare(cmd); }` as `scene_upload`.
- Shaders and their `.spv`: `entity.vert`, `entity.frag`, `tube.vert`.
- `src/unbound/render/BUILD.bazel`: the new target, its test target (the tester's), and `:entity_instances` in `entity_renderer`'s deps.
- No new package edge (render to render only); `scripts/dependency_rules.txt` is unchanged.

### Record buffer, per frame

`prepare(cmd)`, called once per frame between the last `add*` and `render`:

1. Sorting.
   - Sort `m_translucent` stably by `view_depth_mm` descending, except in `MeshView::k_wireframe`, where it keeps submission order (today's behaviour).
   - Sort `m_outline` and `m_ghost_shell` stably the same way.
   - These sorts move out of `render`.
2. Record order in the buffer:
   - opaque in `opaqueRecordOrder` order;
   - then one record per tube draw, in submission order;
   - then translucent, outline and ghost-shell, each in its sorted order.
3. Batches.
   - `runBatches` cuts each `PendingDraw` list's ranges, in record order, into batches, with `first_record` at the list's offset in the buffer.
   - Tubes are not batched: tube `k` uses record `tube_offset + k`.
4. Packing.
   - Each `PendingDraw` record is exactly what today's `record` lambda pushes: `vert` = mvp, normal_matrix, radius_range `{start, end, 0, 0}`; `frag` = palette, glow and rim (zero while `!m_emissive`), tone_glow, lighting, view with skin, clip, then `applyMeshView`.
   - Each tube record has `vert` zero-filled and `frag` exactly what today's tube loop pushes.
5. Capacity: `m_instance_capacity = entityInstanceCapacity(record_count, m_instance_capacity)`. When it grows, release and recreate `m_instance_buffer` (`SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ`) and `m_instance_upload` (`SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD`) at `capacity * sizeof(EntityInstance)` bytes.
6. Upload:
   - `SDL_MapGPUTransferBuffer(..., cycle = true)`, write the records, unmap.
   - On `cmd`, run one copy pass with `SDL_UploadToGPUBuffer(..., cycle = true)` of `record_count * sizeof(EntityInstance)` bytes.
   - With zero records, no copy pass.
7. Set `m_prepared = true`. `begin()` resets it to false.

### Draws

`render(cmd, pass)`:
- Draws nothing unless `m_prepared`.
- Binds the shared vertex and index buffers once, as today.
- The lists and pipelines follow today's order and mesh-view rules exactly; only the issuing changes:
  - After every `SDL_BindGPUGraphicsPipeline`, bind `m_instance_buffer` with `SDL_BindGPUVertexStorageBuffers(pass, 0, ...)` and `SDL_BindGPUFragmentStorageBuffers(pass, 0, ...)`.
  - Per batch: `SDL_PushGPUVertexUniformData(cmd, 0, &EntityDrawParams{first_record}, 16)`, then `SDL_DrawGPUIndexedPrimitives(pass, mesh.num_indices, count, mesh.first_index, mesh.vertex_offset, 0)`.
  - Per tube: push `TubeVertUniforms` on vertex slot 0 and `EntityDrawParams{tube_offset + k}` on vertex slot 1, then draw `index_count` with one instance.
  - `render` never calls `SDL_PushGPUFragmentUniformData`.

### Shaders

The C layout of `EntityInstance` equals the std430 layout of the GLSL struct, because every member is a `vec4`, a `vec4` array or a `mat4`.

- **`entity.vert`**
  - Drops `VertParams`.
  - Adds `struct EntityInstance { mat4 mvp; mat4 normal_matrix; vec4 radius_range; vec4 frag[11]; };` and `layout(std430, set = 0, binding = 0) readonly buffer EntityInstances { EntityInstance inst[]; };`.
  - Adds `layout(set = 1, binding = 0) uniform DrawParams { uvec4 first_record; } d;` and `layout(location = 8) flat out uint v_instance;`.
  - The record index is `d.first_record.x + uint(gl_InstanceIndex)`. `mvp`, `normal_matrix` and `radius_range` are read from it with the same arithmetic as today, and the index is written to `v_instance`.
- **`entity.frag`**
  - Replaces the uniform block with `struct EntityFragBlock { the same eight members in the same order };`, `struct EntityInstance { mat4 mvp; mat4 normal_matrix; vec4 radius_range; EntityFragBlock frag; };` and `layout(std430, set = 2, binding = 0) readonly buffer EntityInstances { EntityInstance inst[]; };`.
  - Adds `layout(location = 8) flat in uint v_instance;`.
  - Declares a global `EntityFragBlock u;`, assigned `inst[v_instance].frag` as the first statement of `main()`, so the 33 `u.` uses stay as they are.
- **`tube.vert`**
  - Adds `layout(set = 1, binding = 1) uniform DrawParams { uvec4 first_record; } d;` and `layout(location = 8) flat out uint v_instance;`, and writes `v_instance = d.first_record.x;` in `main()`.
  - `TubeParams` is unchanged.
- **Shader resource counts:** `entity.vert` has 1 uniform buffer and 1 storage buffer; `entity.frag` has 0 and 1; `tube.vert` has 2 and 0.
- **Comments:** update the header comments of all three shaders, and the `EntityRenderer` class comment's "Draw API shape" and `render` Doxygen, to describe the record buffer. Today's comments describe per-draw pushes.

### Numbers

- `sizeof(EntityInstance) == 320` and `offsetof(EntityInstance, frag) == 144` (today's 144 + 176). `sizeof(EntityDrawParams) == 16` (one std140 `uvec4`).
- `k_min_entity_instance_capacity = 1024` records (engineering choice: 320 KB, above one agent's draws).
- The capacity is a power of two and never shrinks.

### Equal-depth order

Opaque draws are reordered by mesh, so between two opaque surfaces of different draws at exactly equal depth, a different one may win than before. The order is a pure function of the recorded lists, so the winner does not flicker from frame to frame. The art-critic acceptance names this as the only allowed difference.

### Public API sketch

```cpp
// src/unbound/render/entity_instances.hpp
namespace unbound::render3d {

/// \brief A contiguous index range within the entity renderer's shared vertex and index buffers,
///   drawn with a base vertex offset: indices `[first_index, first_index + num_indices)`, each
///   added to `vertex_offset`.
struct EntityMeshRange {
    std::uint32_t first_index = 0;
    std::uint32_t num_indices = 0;
    std::int32_t vertex_offset = 0;
    friend bool operator==(EntityMeshRange const&, EntityMeshRange const&) = default;
};

/// \brief One entity draw's data as the entity shaders read it from the record buffer: `vert` is
///   what entity.vert reads (mvp, normal matrix, radius range), `frag` what entity.frag reads
///   (palette, glow, tone glow, light, tone specular, view, clip, exposure). Byte layout equals the
///   std430 struct `EntityInstance { mat4 mvp; mat4 normal_matrix; vec4 radius_range;
///   EntityFragBlock frag; }` of the shaders: 320 bytes, `frag` at byte 144.
struct EntityInstance {
    EntityVertUniforms vert;
    EntityFragUniforms frag;
};
static_assert(sizeof(EntityInstance) == 320);
static_assert(offsetof(EntityInstance, frag) == 144);

/// \brief The vertex uniform block pushed once per batch: `first_record` is the record index of
///   the batch's first instance; the shader reads record `first_record + instance index`. 16 bytes
///   (std140 `uvec4`, x used).
struct EntityDrawParams {
    std::uint32_t first_record = 0;
    std::uint32_t unused[3] = {};
};
static_assert(sizeof(EntityDrawParams) == 16);

/// \brief One instanced draw: `record_count` instances of `mesh`, reading records
///   `[first_record, first_record + record_count)`.
struct EntityDrawBatch {
    EntityMeshRange mesh;
    std::uint32_t first_record = 0;
    std::uint32_t record_count = 0;
};

/// \brief The smallest record buffer capacity is this many records.
inline constexpr std::uint32_t k_min_entity_instance_capacity = 1024;

/// \brief The order in which an opaque list's draws are written to the record buffer: a
///   permutation of `[0, meshes.size())` listing draw indices.
/// \detail Draws are ordered by `vertex_offset`, then `first_index`, then `num_indices`, all
///   ascending; draws with equal ranges keep their submission order (stable). So every distinct
///   range forms one contiguous run. Empty input gives an empty result.
[[nodiscard]] std::vector<std::uint32_t> opaqueRecordOrder(
    std::span<EntityMeshRange const> meshes);

/// \brief The batches drawing `meshes_in_record_order`, whose first record sits at
///   `first_record`: one batch per maximal run of consecutive equal ranges, in order.
/// \pre `first_record + meshes_in_record_order.size()` fits in `std::uint32_t`.
/// \detail Batch `k` starts where batch `k - 1` ends; the first starts at `first_record`; the
///   counts sum to `meshes_in_record_order.size()`; no two neighbouring batches have equal ranges.
///   Equal ranges that are not adjacent form separate batches, so the record order, and with it
///   the draw order, is kept exactly. Empty input gives no batch.
[[nodiscard]] std::vector<EntityDrawBatch> runBatches(
    std::span<EntityMeshRange const> meshes_in_record_order, std::uint32_t first_record);

/// \brief The record buffer capacity, in records, after a frame that needs `needed` records with
///   capacity `current`: `current` when `needed <= current`, otherwise the smallest power of two
///   that is at least `max(needed, k_min_entity_instance_capacity)`. Never shrinks.
/// \pre `needed <= 2^31`.
[[nodiscard]] std::uint32_t entityInstanceCapacity(std::uint32_t needed, std::uint32_t current);

}  // namespace unbound::render3d
```

```cpp
// src/unbound/render/entity_renderer.hpp (new and changed members)

/// \brief Writes this frame's records and uploads them on `cmd`: sorts the translucent list
///   (submission order kept in `MeshView::k_wireframe`), the outline and the ghost-shell lists
///   back to front by view depth, orders the opaque list by `opaqueRecordOrder`, packs one
///   `EntityInstance` per recorded draw and tube piece (the values `render` pushed per draw
///   before: palette, glow and rim zero while begin()'s `emissive` is false, lighting, view
///   direction and skin, clip, then `applyMeshView` of the current mesh view), grows the record
///   buffer by `entityInstanceCapacity`, and records one copy pass on `cmd` (none when nothing is
///   recorded).
/// \pre Called once per frame after the last add* and before `render`, on the frame's command
///   buffer outside any render pass.
void prepare(SDL_GPUCommandBuffer* cmd);

/// \brief Records the accumulated draws into `pass` as instanced batches over the record buffer
///   `prepare` uploaded: the lists, pipelines and mesh-view rules of the class comment, one
///   `SDL_DrawGPUIndexedPrimitives` per `runBatches` batch (one per tube piece), the batch's
///   `EntityDrawParams` pushed on vertex slot 0 (slot 1 for tube pieces, after their
///   `TubeVertUniforms` on slot 0). No fragment uniforms are pushed.
/// \pre `pass` is begun by the caller with the matching colour and depth targets.
/// \detail Draws nothing when `prepare` has not run since the last `begin()`.
void render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass);
```

```cpp
// src/unbound/render/gpu_context.hpp (changed)

/// \brief Callback recording copy passes the scene pass reads, on the frame's command buffer
///   before the scene pass begins.
using SceneUpload = std::function<void(SDL_GPUCommandBuffer*)>;

/// (renderFrame's Doxygen gains:) `scene_upload` runs on the frame's command buffer after the
///   ImGui upload and before pass 1 begins, exactly when `scene_draw` runs (non-empty and the
///   depth texture available); an empty `scene_upload` is skipped.
void renderFrame(SDL_FColor clear_color, float glow_strength, SceneDraw const& scene_draw = {},
                 std::vector<std::uint8_t>* screenshot_out = nullptr,
                 SceneUpload const& scene_upload = {});
```

### Blast radius

| changed header | target | dependents (`rdeps`, of 1443 rules) |
|---|---|---|
| `gpu_context.hpp` | `//src/unbound/render:gpu_context` | 40 |
| `entity_renderer.hpp` | `//src/unbound/render:entity_renderer` | 30 |
| `entity_instances.hpp` (new) | `//src/unbound/render:entity_instances` | 0 today |

- `entity_shader_uniforms.hpp` (37 dependents) and `tube_skin.hpp` are not edited.
- The `gpu_context.hpp` edit is one defaulted trailing parameter: step 1, alone.
- Size:
  - 11 changed files plus 3 regenerated `.spv`: the 2 new `entity_instances` files, 2 `gpu_context`, 2 `entity_renderer`, `renderer3d_impl.cpp`, `BUILD.bazel`, 3 shaders.
  - One module (`render`).
  - About 90 to 120 coder turns.

### Derived data

- The three `.spv` files are regenerated with `tools/shaders/recompile.sh`, and `--check` stays clean.
- No snapshot, wire, map, kernel hash, hold table or mesh table changes. Mesh uploads and `MeshRange` values stay the same.

## Acceptance criteria

- `src/unbound/render/entity_instances.hpp` declares the API sketch above with its `static_assert`s. `//src/unbound/render:entity_instances` depends only on `:entity_shader_uniforms`.
- `entity_renderer.cpp` contains no `SDL_PushGPUFragmentUniformData`. Its only `SDL_PushGPUVertexUniformData` calls push `EntityDrawParams` (slot 0 for entity pipelines, slot 1 for tube pipelines) and `TubeVertUniforms` (slot 0).
- In `render`, every `SDL_DrawGPUIndexedPrimitives` takes its instance count from an `EntityDrawBatch` (1 for a tube piece) and passes `first_instance` 0.
- `render` binds the record buffer as vertex and fragment storage buffer after every `SDL_BindGPUGraphicsPipeline`.
- `prepare` is called through `renderFrame`'s `scene_upload` in `renderer3d_impl.cpp`. `render` draws nothing without it.
- `entity.vert`, `entity.frag` and `tube.vert` contain no `VertParams` or `FragParams` uniform block. `tools/shaders/recompile.sh --check` exits 0.
- The pipelines and their order, cull, blend and fill modes are unchanged (a diff of the `make_pipeline` calls shows only the shader-creation arguments).
- `bazel test //src/unbound/render:entity_instances_test` passes, and `tools/run_tests.sh` is green.
- Art critic, on before/after shots (main vs branch) of `tools/scene_viewer/scenes/fidelity_sheet.sh` (every faction and suit, shaded, wireframe and clay), `buckler_b_dome.sh` (ghost list), `shield_flash_a_t0.sh` (translucent and outline shells) and `suit_shading_d_fight_and_spawn_zone.sh`: no visible difference in any shot. The only allowed change is which of two opaque surfaces at exactly equal depth shows, and it must not flicker between consecutive shots.

## Test contract

`entity_instances` (headless, gtest):

- `opaqueRecordOrder`
  - Empty input gives empty output.
  - One element gives `{0}`.
  - The result is always a permutation of `[0, n)`.
  - All-equal ranges give the identity (stable).
  - Alternating ranges A, B, A, B, A (the stripe pattern: sphere, cylinder, ...) give A's indices in submission order, then B's, where A < B by the stated key.
  - Ranges differing only in `vertex_offset`, only in `first_index` or only in `num_indices` each order by that field.
  - Equal ranges stay contiguous and in submission order in every case.
- `runBatches`
  - Empty input gives no batch.
  - n equal ranges give one batch `{range, first_record, n}`.
  - A, A, B, A gives three batches with counts 2, 1, 1 (non-adjacent equal ranges are not merged).
  - For any input:
    - batch starts are contiguous from `first_record`;
    - counts sum to n;
    - neighbouring batches differ.
  - `first_record` large, but with `first_record + n` still in range, is applied to every start.
  - Feeding `opaqueRecordOrder`'s order gives exactly one batch per distinct range.
- `entityInstanceCapacity`
  - `needed <= current` gives `current` (including `(0, 0)`, which gives 0, and `(5, 4096)`, which gives 4096).
  - `needed` 1 with `current` 0 gives `k_min_entity_instance_capacity`.
  - `needed == k_min_entity_instance_capacity` gives it; `k_min_entity_instance_capacity + 1` gives twice it.
  - A `needed` just above a power of two gives the next power of two.
  - The result is always a power of two or equal to `current`, and never below `needed`.
- Layout: `sizeof(EntityInstance) == 320`, `offsetof(EntityInstance, frag) == 144`, `sizeof(EntityDrawParams) == 16`.
- Smoke: a list modelled on one agent, built in this order:
  - rigid ranges R1..R5, once each;
  - 40 primitive draws cycling through four distinct ranges S1, C1, S2, C2 (sphere and cylinder at two round levels);
  - R1 again.

  `runBatches` over the list in `opaqueRecordOrder` order gives exactly 9 batches: 5 rigid (R1's of count 2) and 4 primitive (count 10 each). The counts sum to 46.
- Do not test:
  - `k_min_entity_instance_capacity`'s value beyond its use as the floor;
  - GPU calls, shaders or `EntityRenderer` (no GPU in the test sandbox; the art-critic shots and P-PERF-12 cover them);
  - the probe's timings.

## Playtest steps

- P-PERF-12 Entity draws batched (target machine and the iGPU machine, 1920x1080, server cfg as P-REN-70, `suit_model = mesh`; chat `/force bot spawn 1 16 h`; F3 Profile window):
  - Note `render.passes`, `render.agents`, `render.acquire` and the `main` frame time, facing the 16 CORE heavies at about 10 m. Do this on the build before the merge and on the build after it.
  - Correct: after the merge, `render.passes` falls by most of the per-draw recording time: about 1.9 ms on the RX 7700 XT for the scene's 12,640 entity draws (probes agent-draws-3 and draw-instancing-1); more on the iGPU machine. `render.agents` is about unchanged. The suits look the same.
  - Wrong: `render.passes` unchanged; any suit part missing, black or in the wrong colour; glow or wireframe/clay views (`--mesh-view` or the graphics menu) changed.
  - Over-corrected: not applicable.
  - Report all eight figures per machine.

## Sequencing

1. **`gpu_context`:** add `SceneUpload` and the trailing `scene_upload` parameter, called before the scene pass as specified, plus the Doxygen. No caller passes it yet. Builds green; no behaviour change.
2. **`entity_instances`:** add the `.hpp`/`.cpp` and the BUILD target. Builds green and is unused.
3. **Record buffer and batched draws:** in `entity_renderer`, `MeshRange` becomes an alias of `EntityMeshRange`, and `prepare`, the record buffer members, the batched `render` and `createShader` counts are added. In the shaders, `entity.vert`, `entity.frag` and `tube.vert` change as specified, followed by `tools/shaders/recompile.sh`. `renderer3d_impl.cpp` passes `scene_upload`, and BUILD gets the deps.
   - This is one commit: the shaders and the binding code only work together. Each piece compiles alone, but a tree with only one half renders wrong.
4. **Comments:** update the `EntityRenderer` class comment and the three shader header comments to the record buffer.

Disjoint from plans that do not touch `src/unbound/render/entity_renderer.*`, `gpu_context.*`, `renderer3d_impl.cpp` or the entity shaders. It conflicts with any plan editing those files.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Probe results with passed sanity lines: draw-instancing-1 (BASE `6c4a7e0`), agent-draws-3 (BASE `3986fe3`).
- [x] Playtest and issue IDs are free or exist (P-PERF-12 next free); no scene shot times added; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the shared-header edit is a step of its own; the plan fits the size limit.
- [x] Simulation invariants untouched (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
