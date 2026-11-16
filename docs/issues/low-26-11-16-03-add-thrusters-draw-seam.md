# addThrusters piece counts are untestable

Area: render-3d, tests
Where: `src/unbound/render/entity_effects.hpp` (`addThrusters`)

`addThrusters` draws straight into a `render3d::EntityRenderer`, which needs a real `SDL_GPUDevice`, so no test can check what a pod draws: a main pod's trunk drawing more pieces than a foot pod's (CORE, DEEP), a MERC main's two stilt frusta against a foot pod's one, or a DEEP main's knee joint sphere. A pure helper that returns a pod's trunk spans, stilt segments and joint primitives, which `addThrusters` then draws, would make these testable. Done when such a seam exists and the counts are pinned.
