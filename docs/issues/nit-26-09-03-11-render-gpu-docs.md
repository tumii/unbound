# GpuContext brief and shader constant prefix

Area: docs
Where: GpuContext::renderFrame; bounds_grid.frag k_min_line_width_mm

Done when both are corrected.

- [ ] (a) `GpuContext::renderFrame`'s `\brief` still says 'swapchain texture'; the hidden-window exception is only in the `\detail`. Update the brief.
- [ ] (b) `k_min_line_width_mm` in the shader carries a `k_` prefix without a source comment.
