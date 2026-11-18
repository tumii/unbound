# Entity record upload: size wrap, extra copy, leftover comments

Area: render/entity pass
Where: render/entity_renderer.cpp `prepare`; render/BUILD.bazel `entity_vert` comment; render/shaders/*.vert|frag

Done when each item below is fixed or judged not worth it.

- [ ] (a) `prepare` computes the buffer size as `static_cast<std::uint32_t>(capacity * sizeof(EntityInstance))`, which wraps above 2^24 records and would let the `memcpy` overrun the transfer buffer; `entityInstanceCapacity`'s `\pre` admits that range. Unreachable in practice (worst case about 12,640 draws); clamp or check.
- [ ] (b) Each frame `prepare` builds a local `std::vector<EntityInstance>` (about 4 MB at 12,640 draws) and copies it into the mapped transfer buffer; the count is known before mapping, so records could be written straight into the mapping. P-PERF-12 shows whether it matters.
- [ ] (c) The `entity_vert` comment in render/BUILD.bazel still says "(item 2b)", a plan reference.
- [ ] (d) The shaders use trailing field comments; `docs/GUIDELINES.md` forbids inline comments. Decide whether the rule covers GLSL.
