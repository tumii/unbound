# addThrusters piece counts are untestable

Area: render-3d, tests
Where: `src/unbound/render/entity_effects.hpp` (`addThrusters`)

`addThrusters` draws straight into a `render3d::EntityRenderer`, which needs a real `SDL_GPUDevice`, so no test can check what a pod draws: a main pod's trunk drawing more pieces than a foot pod's (CORE, DEEP), a MERC main's stilt, a CORE trunk's lead-in, or where a DEEP trunk's rings start (`thrusterRingClearArcMm`); those are tested at pose level only. A pure helper that returns a pod's trunk spans, stilt segments and joint primitives, which `addThrusters` then draws, would make these testable. Done when such a seam exists and the counts are pinned.
