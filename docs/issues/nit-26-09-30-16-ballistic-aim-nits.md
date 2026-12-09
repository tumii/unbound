# Ballistic aim test tolerances have no header anchor

Area: docs
Where: src/unbound/physics/ballistic_aim.hpp (`ballisticAimTarget`), ballistic_aim_test.cc

The tolerances `ballistic_aim_test.cc` checks the aim against (1 degree, 0.5 %, max(1.5 m, 5 %)) have no header anchor. Options: (1) state them in `ballisticAimTarget`'s Doxygen as the accuracy contract (recommended), (2) keep them test-local as named constants with a comment.

Decided: option (1): state the tolerances in `ballisticAimTarget`'s Doxygen as its accuracy contract.
