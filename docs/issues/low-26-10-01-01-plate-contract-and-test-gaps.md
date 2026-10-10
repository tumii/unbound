# Close plate contract and test gaps

Area: render-3d
Where: addThrusters; FrameScene::suit_model; bodyPartOf; shin/forearm tube arc and facet values, 'no chevrons' fallback; light shoulder pod own-cup-limit clear direction, scale-mail overlap, strap/band tests

Suit plate tests and contracts. Done when each item below is fixed.

- [ ] (a) [addThrusters; FrameScene::suit_model; bodyPartOf] The lap-drop clause promises 1 mm shoulder clearance that its 1.9t cap can break (not reached on current data); no test checks the shoulder clearance or that no undersuit shows through a chevron; the `addThrusters` mesh path is untested (no draw seam); the chevron lip clause's "outer height + half.y" wording; a back-row housing may stick out of a lobe; back-row housings interpenetrate; `FrameScene::suit_model` still defaults to `k_body`; the boot-shin choice `center.right < 0` lives in two places; `bodyPartOf` falls back to the first part silently; frame time with plates is unmeasured.
- [ ] (b) [shin/forearm tube arc and facet values, 'no chevrons' fallback] Shin/forearm tube arc and facet values are repeated as test literals (no named constants). The 'no chevrons' fallback is unexercised. The 2t pull-back on rings outside the chevrons' x range is untested. Add named constants and the two missing tests.
- [ ] (c) [light shoulder pod own-cup-limit clear direction, scale-mail overlap, strap/band tests] Tests pin the light shoulder pods' clear direction at the own-cup limit (found by probing; breaks on a retune of the light's shoulder). The scale-mail overlap float conversion and the chest `x_s` reading are test-side choices. Strap and band geometry is tested by counts only. Make the tests robust to retuning.
