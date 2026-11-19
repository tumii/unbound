# Buckler dome and projector draws have no GPU-free test seam

Area: render-3d, tests
Where: `render/entity_effects.hpp` `addBucklerDome`, `addBucklerProjector`; `render/entity_renderer.hpp` (`EntityRenderer` needs an `SDL_GPUDevice*`, draw records private)

The contracts of `addBucklerDome` (dome alpha scaled by the open share, break flash from `bucklerFullDomeShell`, nothing when lowered with no flash, no half-capsule draw) and `addBucklerProjector` (nothing when lowered, no opaque sphere) are untested: no test can construct an `EntityRenderer` or read what it queued. A plan's test contract assumed such a seam exists. Done when a pure helper (for example `bucklerDomeDraw(state, presentation, now, effect) -> std::optional<HemisphereDraw>` and a projector twin that the `add*` functions forward to) or a draw-sink interface carries these cases in `entity_effects_test.cc`.
