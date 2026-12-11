# Playtest triage: per-step tables

Appendix to `2026-12-11-playtest-triage.md`. One table per group of headings, as the triage agents wrote them; line numbers are from before the cleanup. Verdicts: DROP-OBSOLETE, DROP-SUPERSEDED, DROP-COVERED (applied unless the report lists the step as kept), KEEP-AUTO with its route (a) scene_trace, (b) scene_viewer + art critic, (c) replay/route/bench, (d) unit or loopback test, (e) new capability, KEEP-HUMAN. REWRITE and DECISION notes mark partial rewrites and decisions.

---

## Triage: MOV, VIS, COLOR, MAP (118 steps)
ID | verdict | route (KEEP-AUTO) | evidence / reason

### MOV
P-MOV-01 | KEEP-AUTO | (a)+(b) | hover height objective via scene_trace ski hover; dish/shimmer via scene_viewer (ski_dish_a_shape_blend.sh)
P-MOV-02 | KEEP-HUMAN | - | fall-line feel; "grounded over small crests / big jumps fly" automatable (a)
P-MOV-03 | KEEP-HUMAN | - | edge-mode feel; speed-loss per mode and 1.5 s swing could be (a)
P-MOV-04 | KEEP-AUTO | (a) | rolling_hills pipes: no stick/no damage/speed kept; pipe_skate_test.cc:188/216 cover a synthetic chain only
P-MOV-05 | KEEP-HUMAN | - | PARTIAL: bullets 2-3 (toward/away tilt, stop-and-hold) superseded by P-MOV-22 bullets 1-3; jump bullet "1.4 s cooldown" stale (k_jump_min_interval = 800 ms, unbound/kinematics/suit.hpp:30, guidance/deviation-jump-min-interval.md); bullet 4 "Judge whether ... should stop braking" is a DECISION
P-MOV-06 | KEEP-HUMAN | - | ramp feel; PARTIAL: last sentence "shipped compiled rolling-hills .map.ubd (from PNG source) skis the same" obsolete: every map is a build product of its source (docs/status/maps.md:7)
P-MOV-07 | DROP-SUPERSEDED | - | P-MOV-26 bullet 1 (shallow fast ski landing keeps speed, no armor loss) is the current version; "heavy loses the same share" covered by landing_test.cc:216 EverySuitLosesTheSameArmorShareForTheSameLanding
P-MOV-08 | DROP-OBSOLETE | - | numbers predate the contact rule (e0a862b 2026-11-07 deleted the old landing/wall/crash rules); a 14 m/s drop is now under k_contact_safe_speed 15 m/s (unbound/game/contact.hpp:18) = free, not ~0.6 %; the rest is covered: surface_impact_test.cc:274 (everyday free, wall run <=1 %), :229 (tangent slope free), landing_test.cc:341 (steeper costs more)
P-MOV-09 | DROP-SUPERSEDED | - | crash amounts now P-MOV-25 bullet 4; covered by physics_world_test.cc:4262 (lighter loses >= heavier's share), :4359 (friendly-fire-off teammates bounce unhurt), FastLightDoesNotTunnelThroughAStandingHeavy; "centre of mass vs equal halves" decided by the contact rule (both take the reduced-mass demand, :4220)
P-MOV-10 | KEEP-HUMAN | - | DECISION ("TTK acceptable?"), no setup or criterion; better a Decide issue
P-MOV-23 | KEEP-HUMAN | - | judge + tutorial pipe; bullet 1 (energy left 40/30/20 %, one dash mark at 60/70/80 %, second dash refused) and bullet 2 heights are (a)/(d) (suits.hpp dash 600/1400/3200; hud_bar_values_test); "stronger than before" wording relative
P-MOV-24 | KEEP-HUMAN | - | "higher than before / no more health than before" baseline (2026-11-06 blast model) no longer comparable; rewrite with absolute heights, then (a)
P-MOV-25 | KEEP-AUTO | (a) | all bullets numeric (quarter armor at ~33 m/s, third at 150 km/h, 29 %/4 % crash, bounce); landing_test.cc:26 pins no amounts on purpose, so scene_trace runs on testbed
P-MOV-26 | KEEP-HUMAN | - | 400 deg/s and 2 m swerve are tuning judgements; bullets 1-3 numeric (a) (ski_approach_test/ski_approach_step_test cover the rule)
P-MOV-12 | DROP-COVERED | - | //src/unbound/physics:authored_actions_test, authored_actions_test.cc:2475 JumpWithJetTest.AGroundedJumpAndJetBothApplyAndLiftHigherThanTheJetAlone (every suit, jump+jet vz > jet alone)
P-MOV-14 | KEEP-AUTO | (d) | ski_terminal_test.cc:219 rides the skatepark midline pipe (steered) within 0.90-1.01 of the drag closed form and below frictionless; extend to omni + 115-140 km/h window
P-MOV-15 | KEEP-AUTO | (d) | same test with omni vs steered (closed form already orders them: SkiTerminalSpeedTest.StrictlyIncreasesWithSlopeAndOmniStaysBelowSteered)
P-MOV-16 | KEEP-AUTO | (a) | heavy on skatepark upper-floor slope; closed form + SkiTerminalStepTest cover the physics
P-MOV-17 | KEEP-HUMAN | - | DECISION: shared level jet top speed is a fact (thrust/drag equal ~44 m/s); only "is heavy flight too fast" remains
P-MOV-18 | DROP-OBSOLETE | - | "both land harder than before" is relative to the 2026-10-29 drag change; landing replaced by the contact rule 2026-11-07 (e0a862b); every suit now loses the same share for the same landing (landing_test.cc:216); fall cost now in P-MOV-25 bullet 1
P-MOV-21 | KEEP-AUTO | (a) | scene_trace look/ski/attach actions on ubd_skatepark: fall line, no clamp, lock holds once formed
P-MOV-22 | KEEP-HUMAN | - | "Judge the 30 degree tilt in a fight"; tilt rate / climb share / no swing bullets (a); scenes ski_board_e_lock_steer.sh, ski_board_f_lock_tilt.sh
P-MOV-27 | KEEP-AUTO | (d) | roof_walk_test.cc:205 covers a synthetic tunnel roof; rabbit_hole_map_test covers tunnels not roofs; add tutorial + rabbit_hole roof walks
P-MOV-20 | KEEP-HUMAN | - | DECISION: issue 26-11-18-09 is "done when the developer accepts the pop after P-MOV-20"; camera roll judge

### VIS
P-HUD-62 | KEEP-AUTO | (b) | tools/scene_viewer/scenes/hud_build_stamp.sh (header still says P-HUD-52/no version, ISSUE 26-12-09-04); line format covered by build_stamp_text_test.cc:20
P-HUD-61 | KEEP-AUTO | (b) | PARTIAL: "the scene viewer cannot show this" stale: since cca1535 (2026-12-09) the viewer draws with the ego palette from the config colour keys (scene_runner.hpp:45-55); setup "/force map ubdev_rolling_hills" cannot reach an internal map (chat_commands_test.cc ForceMapCannotReachAnInternalMap) -> /dev_test_map
P-HUD-60 | KEEP-AUTO | (e) | two-client loopback harness for remote beam start/lifetime; same /force map setup defect as P-HUD-61
P-VIS-01 | KEEP-AUTO | (b) | logic covered (knowledge_test.cc:138 rings, knowledge_marker_test.cc:22 fill order, overview_test.cc:438/445 absent/sparse); scene_viewer --knowledge for the drawn result
P-VIS-02 | KEEP-AUTO | (b) | gain/loss/LOS covered (knowledge_test.cc:393,412,425); PARTIAL: issue 26-09-13-04 item (h) closed (2138287, 2026-11-23): drop the "readable at all? see (h)" clause
P-VIS-03 | KEEP-AUTO | (d) | body-sphere ring through walls is knowledge logic (sphereQuarters tests); add a 12-25 m vs 30 m case
P-VIS-04 | KEEP-AUTO | (b) | vis_a_laser_track.sh; "decay needs a human" stale: knowledge_test.cc:451 ATrackedEnemyHasFullInformationUntilTheTrackRunsOutThenDecays, turret mark :307
P-VIS-05 | KEEP-AUTO | (b) | vis_b_teamless.sh; spectator part via --spectator-hud ("F8" in text vs key 8)
P-VIS-06 | KEEP-HUMAN | - | readability judge, DECISION for issue 26-10-20-00; tint itself (b)
P-VIS-07 | KEEP-HUMAN | - | DECISION ("Acceptable, or should any clear teammate count?"), k_vision_rays_per_agent design
P-VIS-08 | KEEP-AUTO | (e) | loopback client harness (spawn/team switch/map change); unit coverage local_knowledge_test.cc:111, knowledge_worker_test.cc:145/175
P-VIS-09 | KEEP-AUTO | (e) | frame/profile capture on a GPU box (issue 26-10-28-04) + (b) tube follows body
P-VIS-10 | KEEP-AUTO | (e) | two-client loopback harness; net_session_test.cc:944 covers a joiner's mark reaching teammates; frame time human/GPU
P-VIS-11 | KEEP-HUMAN | - | logo-animation taste (misfiled under VIS); stills/frames from make_logo_anim.py could go to the art critic without a display

### COLOR
P-COLOR-01 | KEEP-AUTO | (b) | scene_viewer --body-color/--effect-color/--suit-model; capsule "effect-colour band?" is a DECISION
P-COLOR-02 | KEEP-AUTO | (b) | config colour keys reach the viewer palette (scene_runner.hpp:45)
P-COLOR-03 | KEEP-AUTO | (b) | override look; "live, no restart" and spectate need (e)/human
P-COLOR-04 | KEEP-AUTO | (b) | ui_a_hud.sh at 720p; known collision issue 26-09-15-02
P-COLOR-05 | KEEP-AUTO | (b) | --deployables/--laser; color_d_mines.sh covers part
P-COLOR-06 | KEEP-AUTO | (b) | --backend 2d
P-COLOR-07 | KEEP-AUTO | (b) | two agents under override, ego palette
P-MERC-01 | KEEP-AUTO | (b) | roam bots, three suits, third person
P-MERC-02 | KEEP-AUTO | (b) | canonical scheme
P-MERC-03 | KEEP-AUTO | (b) | --backend 2d
P-MERC-04 | KEEP-AUTO | (b) | --scoreboard/--funnel-stage; PARTIAL: "prompt says 'or click MERC'" obsolete: that prompt was deleted with the join prompt (1d156c7, 2026-11-01)
P-MERC-05 | KEEP-AUTO | (e) | headless browser screenshots of the --configure page
P-COLOR-09 | KEEP-AUTO | (b) | the step only asks for screenshots for the art critic: scene_viewer --backend 2d with a mine and alert
P-COLOR-08 | KEEP-AUTO | (e) | joining-client loopback harness (palette before first spawn)

### MAP
P-MAP-01 | KEEP-AUTO | (c) | route_search for travel times; PARTIAL: orientation/flip-rows/"T:A 4 m cells are a guess"/"README command" obsolete: classics now converted from original data (t1_to_source 7c96b69, ta_to_source 610041b; TA 5.12 m from bundles, maps.md:7), no per-map README
P-MAP-02 | KEEP-AUTO | (b) | ui_d_map_select.sh both backends; PARTIAL: testbed has five circle zones, not six (ubdev_testbed.json)
P-MAP-03 | KEEP-AUTO | (b) | PARTIAL: path testbed.json is now ubdev_testbed.json; refusal text "OUTSIDE THE PLAY AREA" removed with the join prompt (1d156c7); refusal covered by spawn_select_test.cc:674
P-MAP-04 | KEEP-AUTO | (a)+(b) | wall/tower/sphere contacts scene_trace; PARTIAL: "./play --map ubd_drop": ./play has no --map flag (cli_args.cpp ignores unknown args) -> map_path or /force map ubd_drop
P-MAP-05 | KEEP-HUMAN | - | taste + DECISIONS (density, raise rings 10 m?); spawns on tower tops (a); same --map setup defect
P-MAP-06 | KEEP-AUTO | (e) | editor JS harness/headless browser (issue 26-09-13-12: QuickJS decided)
P-MAP-07 | KEEP-AUTO | (e) | editor JS harness
P-MAP-08 | KEEP-AUTO | (e) | editor JS harness (messages exist in model.js/editor.js)
P-MAP-09 | KEEP-AUTO | (e) | PARTIAL: testbed.json path now ubdev_testbed.json; map_pack round trip covered by map_pack_test.py:347
P-MAP-10 | KEEP-AUTO | (e) | server half covered (map_editor_server_test.py:167 names, :433 bake 409, :460 full loop with //maps:ubdev_testbed); PARTIAL: "17 names ... tutorial last", "baking //maps:testbed", testbed.json path stale (40 *_source stems, targets by stem since 1befd61)
P-MAP-11 | KEEP-AUTO | (e) | editor JS; dropdown names are ubd_tutorial/ubd_drop now
P-MAP-12 | DROP-COVERED | - | //tools/scene_viewer:scene_trace_test, scene_trace_test.cc:38 TwoAgentSceneProducesPositiveDamageAndStaysDeterministic runs trace_a_two_agents.sh's own args
P-MAP-13 | KEEP-AUTO | (a)+(b) | PARTIAL rewrite: DC T2 flagstand tower replaced by own source with frustum bases and roof tunnel (2767a8c, 2026-11-24); tapered-face ski/lock/2D trapezoid still apply to the base frustums
P-MAP-14 | KEEP-AUTO | (e) | editor JS (DC T2 roof still has top_inset_mm)
P-MAP-15 | DROP-OBSOLETE | - | flag-height tower tunnel gone: DC T2 rebuilt (2767a8c) with a roof tunnel 18 m over the flag floor and a drop (dangerous_crossing_t2_test.cc:74,123,137), checked by P-MAP-85 steps 1-2; "DC T2 draws no outlines" false since 9eeed19 (black outlines, P-MAP-101); issue 26-09-13-02 (c) closed (bae7b28)
P-MAP-16 | KEEP-AUTO | (e) | editor JS (DC T2 keeps 2 cuts)
P-MAP-17 | KEEP-AUTO | (a) | scene_trace ski runs on ubdev_pipe_park; pipe_skate_test covers a synthetic chain
P-MAP-18 | KEEP-AUTO | (b) | look via scene_viewer/2D backend; frame-time clause needs (e) GPU frame-time capture
P-MAP-19 | KEEP-AUTO | (e) | editor JS
P-MAP-20 | KEEP-AUTO | (a) | pipe launch reaches tunnel height: scene_trace; bank look (b)
P-MAP-21 | KEEP-HUMAN | - | judge chaining at speed
P-MAP-22 | KEEP-HUMAN | - | chainability judge; map_a_skatepark_towers.sh for look
P-MAP-23 | KEEP-AUTO | (b)+(a) | joins/pits/stadium ends look; ride bumps (a)
P-MAP-24 | KEEP-HUMAN | - | 2-human cap time, FPS (e GPU), screenshots (b)
P-MAP-25 | KEEP-AUTO | (a)+(b) | valley ski run numeric; volcano/crater look (b); "matters in play" judge
P-MAP-84 | KEEP-AUTO | (a)+(b) | geometry pinned by dangerous_crossing_t1_test.cc:114-300; remaining: heavy route without scraping (a), look (b)
P-MAP-85 | KEEP-AUTO | (a)+(b) | geometry pinned by dangerous_crossing_t2_test.cc:123-282; route (a), look (b)
P-MAP-86 | KEEP-AUTO | (a)+(b) | body misplaced at section end (after P-MAP-89); geometry pinned by dangerous_crossing_ta_test.cc
P-MAP-87 | KEEP-AUTO | (b) | map_h_rock_garden.sh, stills exist; taste notes for art critic
P-MAP-88 | KEEP-AUTO | (a) | no-lock covered (ski_step_test.cc:2629, ski_field_test.cc:1564/1603, unstructured_rock_smoke_test.cc:90); dome spawn, heavy through trilithon (a)
P-MAP-89 | KEEP-AUTO | (a) | grapple --do on capsule features
P-MAP-90 | KEEP-HUMAN | - | DECISION: issue 26-11-25-02 is "done when ... the developer accepts the look (P-MAP-90)"; boots/rock contact (a), light (b), frame rate (e)
P-MAP-91 | KEEP-AUTO | (e) | editor JS; PARTIAL: python one-liner path rock_garden.json is now ubdev_rock_garden.json
P-MAP-92 | KEEP-AUTO | (b)+(a) | geometry pinned raindance_t1_test.cc:111-301; bullet 5 art-critic/issue 26-11-25-10
P-MAP-93 | KEEP-AUTO | (b)+(a) | raindance_t2_test.cc:113-337; 5 cm lip feel human
P-MAP-94 | KEEP-AUTO | (b)+(a) | raindance_ta_test.cc:87-339; taste bullet 5
P-MAP-95 | KEEP-AUTO | (b) | raindance_ta_test.cc:365-521 pins forward towers, heaps, bridge
P-MAP-96 | KEEP-AUTO | (b)+(a) | PARTIAL: "team 2's pad has a kept voxel pile touching its rim" obsolete (pile is rock features clear of the pad: maps.md:7, katabatic_ta_test.cc:682); bullet 3 covered :341
P-MAP-97 | KEEP-AUTO | (b) | route covered katabatic_ta_test.cc:536 SmokeCentreTowerRouteThroughDoorUpShaftIntoRoom; sill judge human
P-MAP-98 | KEEP-HUMAN | - | judges (heap reads as pile, boxy stones); geometry katabatic_ta_test.cc:581-682; body misplaced under P-MAP-103
P-MAP-99 | KEEP-HUMAN | - | DECISION bullet 5 (podium skirt); PARTIAL: (4) "two pagodas" obsolete (house replaced one: arx test :436, P-MAP-108); (1) base superseded by P-MAP-108/P-MAP-111 base bullets; (2)(3) covered :187,:222,:311
P-MAP-100 | KEEP-AUTO | (b)+(a) | PARTIAL: (3) "trough runs straight into the hillside" obsolete (end blocks: arx test :1200, P-MAP-107/111); (5) "ramps ... still old pieces (part 3)" obsolete (P-MAP-102 landed)
P-MAP-101 | KEEP-AUTO | (b) | outlines on classics; known-ref ISSUE 26-09-13-02 (c) closed (bae7b28); frame rate vs before (e)
P-MAP-102 | KEEP-AUTO | (a)+(b) | PARTIAL: (2) "ski under a jump: the gap below is open" obsolete (jumps solid from the floor: arx test :1151, P-MAP-107)
P-MAP-103 | KEEP-HUMAN | - | PARTIAL: (1) puddles and (3) mini bridge superseded by P-MAP-111; (2) covered :1434/:1448; (4) DECISION issue 26-11-25-24; trailing "1. The heap..." items belong to P-MAP-98
P-MAP-104 | KEEP-AUTO | (d) | spawn sampling over each widened zone never inside walls (widen_spawn_zones_test covers zone shape); run-to-flag time human
P-MAP-105 | DROP-COVERED | - | map_catalog_test.cc:230 ListedCatalogueHasNoDevMapAndNoTutorial (shipped maps), chat_commands_test.cc:1555/1567 (list/force only listed maps), map_editor_server_test.py:460 (bake target named by stem)
P-MAP-106 | KEEP-HUMAN | - | DECISION only (downhill 2.5-3 m wall); geometry covered dangerous_crossing_t1_test.cc:227/242/263, dangerous_crossing_t2_test.cc:194/208/229; walk duplicated by P-MAP-84 step 5, P-MAP-85 step 4
P-MAP-108 | KEEP-AUTO | (b) | arx geometry :364-526 covered; look and terrain patches (b)
P-MAP-117 | KEEP-AUTO | (a) | alley walk-up time scene_trace; crawl space :1649 and symmetry :1703 covered
P-MAP-115 | KEEP-AUTO | (b)+(a) | katabatic_t2_test.cc:463-573 pins villages; fillet dashes (b); buried-block judge human
P-MAP-112 | KEEP-AUTO | (a)+(b) | katabatic_t2_test.cc:168-438 + katabatic_t2_window_test.cc; window/route (a); judges human
P-MAP-111 | KEEP-AUTO | (b) | mini bridge :1482-1537, notch :404, plaza :859, ends :1200, puddles :1632/1638 covered; slot/1.3 m step are DECISIONS
P-MAP-107 | KEEP-AUTO | (b) | ends :1200/:1221, faces :1247, jumps :1151/:1171 covered; "higher than before" clause stale
P-MAP-109 | KEEP-AUTO | (b) | see-through hairlines at fixed camera spots; issue 26-11-28-19
P-MAP-113 | KEEP-HUMAN | - | sight/ceiling/flight taste; body misplaced under P-MAP-114; (e) is a DECISION; sight-line guard pinned by stalactite_map_test
P-MAP-114 | KEEP-AUTO | (a)+(b) | legs D, E; PARTIAL: legs (A), (B) superseded by P-MAP-118 (tutorial reworked 7efa684 2026-12-01, 6ef6750 2026-12-06)
P-MAP-122 | KEEP-HUMAN | - | reads-as / feel judgements
P-MAP-123 | KEEP-HUMAN | - | ramp/ring feel, cramped judge; wedge deflection (a)
P-MAP-124 | KEEP-AUTO | (d) | map test: bounds inset from terrain edge, spawns and flag hills inside
P-MAP-121 | KEEP-AUTO | (b) | colour look, stills exist
P-MAP-120 | KEEP-AUTO | (b) | only (c) remains; (a),(b),(d) covered by arx_novena_ta_test.cc:1725, :1755, :1748
P-MAP-118 | KEEP-AUTO | (a)+(b) | wall/ring geometry pinned by gen_tutorial tests (38d35fa); ride+disc-jump (a); taste bullet human
P-MAP-119 | KEEP-AUTO | (b)+(a) | gate/medium look (b); walkability (a)
P-MAP-116 | KEEP-HUMAN | - | PARTIAL: (c) "no suit walks through ... Wrong: a gap a suit walks through" obsolete (ring has 8 walk-through joints, maps.md:13; P-MAP-123 (3)); (d) "14 m clear" stale (19-29 m rounded gates, P-MAP-119 (a)); (e) load time (e)
P-MAP-110 | KEEP-HUMAN | - | PARTIAL: Ramp bullet "broad curve ... smooth slopes" obsolete (narrow ramp, 75 deg flanks, bowls inside: maps.md:13; P-MAP-119 (c), P-MAP-123 (1))

---

## WPN triage (PLAYTEST.md lines 73-463; includes stray P-MOV-13 and P-MOV-28..40 that sit under the WPN heading)
## ID | verdict | route (KEEP-AUTO) | evidence / reason
P-MOV-13 | KEEP-AUTO | (a)+(e) | Lock on contact / no lock looking at wall / jump leaves and no re-lock: scene_trace with ski+W+jump on skatepark. "Low frame rate" part needs (e) client frame-rate throttle in a loopback harness. attach_mode/attach_with_ski still in configs/default.input.cfg:51,53.
P-WPN-01 | KEEP-AUTO | (a)+(e)+human | Placement 2 m ahead, refill 50 s, replace, refund-on-dash: scene_trace. Interception rate vs lobbers: (a). Joiner sees barrel track: (e) loopback harness. "Turret reads as a turret" (P-WPN-02 last bullet) human.
P-WPN-02 | KEEP-AUTO | (a)+human | Arming 3 s, step-in/out, chain in one tick, hover mine settle/vanish: scene_trace. "judge per suit whether 3 s is enough", "blast ignoring friendly_fire reads right?", "mine too visible?" are DECISIONS/taste -> human. chassis names `mine`/`ground_mine` still valid (game_config_fields.cpp:129).
P-WPN-03 | KEEP-AUTO | (a)+(b) | Pips 1/2, no refill while standing, refused second placement: sim/HUD state (a)/(d). Ball lost beyond ~5 m / shield shell look: (b) deployables.sh.
P-WPN-04 | KEEP-AUTO | (a)+(e) | Beam target choice, 100 m / fresh-spawn rules: scene_trace. Beam/tube visibility per team, joiner within 1 s: (e) loopback harness. Rewrite nits: map "katabatic" is now katabatic_t2/katabatic_ta; "heavy large weapon" laser is now the guided latch.
P-WPN-05 | KEEP-AUTO | (a)+(b)+(e) | Payload push order impulse>explosive>shock: scene_trace numeric. Host/joiner same look: (e) loopback + (b). Mine row after flag throw: (a)/(d).
P-WPN-06 | KEEP-AUTO | (a) | Bolt stick/ride/0.5 s blast, sticky 2 s, loose bolts, impaler vanishes, thumper 5 s air burst (fuse.hpp:35 hard_fuse 5 s): all objective sim events.
P-WPN-07 | KEEP-AUTO | (a)+human | Mortar bounce/fuse timings objective. "Shell back on its shooter ... fine?" is a DECISION.
P-WPN-08 | KEEP-AUTO | (a) | Ball nudge ~7 m/s, bolt on shell, grenades bounce apart, GL L 2.5/s and thumper 1.25/s (weapons.hpp cooldowns 400/800 ms). Juggling "Over" is feel. Overlaps P-WPN-64 bullet 1 (ball nudge).
P-WPN-09 | KEEP-AUTO | (a) | Switch timings objective. PARTIAL OBSOLETE: "~0.02 s" side-arm draw is now 50 ms (combat.md k_sidearm_switch_divisor; P-WPN-84 (3)); "grenades (G)" - G is bind_voice_mid_5, throw is F (configs/default.input.cfg:20,73).
P-WPN-10 | KEEP-AUTO | (b)+(e) | Muzzle placement per suit/view: scene_viewer (weapons_*.sh, framing_a_large_first_person.sh). Joiner bullet: (e); overlaps P-WPN-29 (remote muzzle at three pitches) which is the stricter form.
P-WPN-11 | KEEP-AUTO | (b)+human | Barrel alternation, centre pellet on crosshair: weapons_h_chaingun_l_alternate.sh, weapons_f_shotgun_first_person.sh. "covers ~45 % ... acceptable?" duplicates P-WPN-28's question and issue 26-10-18-10 (DECISION). "distracting?" human.
P-WPN-12 | KEEP-AUTO | (a)+human | Knockback m/s per weapon/suit numeric. PARTIAL OBSOLETE: bullet 2 "impaler burst (half the push now): light jolts a few m/s" contradicted by later P-WPN-65 ("Impaler S burst ... the bot barely moves. Wrong: it slides away as before", contact model aeef007); bullet 3 "Disc S/M/L jump ... same height" contradicted by later P-WPN-63 ("Disc M and L ... visibly higher, M 1.25x, L 1.5x"). Largely superseded by P-WPN-63..66.
P-WPN-13 | KEEP-AUTO | (a)+(c)+human | Mark landing along bearing while moving: scene_trace. Frame time with lobbing bots: (c) bench. "Judge arm-slot lob mix" human. REWRITE: needs "guided on" (shoulder weapons start unguided, combat.md); "GL L near 200 m may burst short" superseded by P-WPN-105 (stops at ~130 m).
P-WPN-14 | KEEP-AUTO | (a)+(b) | Barrel pitch vs mark distance, settle within ticks. PARTIAL SUPERSEDED: bullet 3 (spawn unguided, toggle, rows "(guided)", respawn unguided) = P-WPN-103 bullets 1-2 + P-WPN-102; main bullet overlaps P-WPN-75 (near/far/hill marks, settles, lands on dot). Bullet 2 "crosshair ladder ... want a mark at landing point?" - crosshair now has link/tick/X marks (tools/scene_viewer/scenes/guided_crosshair.sh), so the question is stale.
P-WPN-15 | KEEP-AUTO | (a)+(b) | Spin-up 1/4,1/2,3/4 s (spinup.hpp:26-28) and HUD bar fill: scene_trace + weapons_pips_a.sh. "ok for a cold gun?" / "L too sluggish" human.
P-WPN-16 | KEEP-AUTO | (a)+(e)+human | Warm-up gate objective. PARTIAL OBSOLETE: "tapping V" - V is bind_voice_menu, laser is Mouse Middle (KEYS.md); "Heavy switching to chaingun L/mortar: laser appears just after gun in position" assumes the old always-on large laser - shoulder weapons now start unguided (combat.md, 11f305306). "arm snap a pop?" human.
P-WPN-17 | KEEP-AUTO | (a)+(b) | Arm-row grey 0.5 s, hand gun on back 0.15 s, first shot when grey gone: readiness_b_arm_deploy.sh / readiness_a_sidearm_draw.sh + trace.
P-WPN-18 | KEEP-AUTO | (a)+(b) | Hook arc, run-back 0.4 s, sky 40 m, cancel: scene_trace. Hook head legibility at 720p: (b) readiness_c_grapple.sh/arm_d_grapple_line.sh.
P-WPN-19 | KEEP-AUTO | (a)+(e) | Pull ~20 m/s mid-way, bob settle, 1/7 mass ratio, no yank on 180 flick, reload sweep 1.5 s, rope gone on kill: scene_trace. Two-client hook: (e).
P-WPN-20 | KEEP-AUTO | (a)+(b) | Wrap/unwrap/snap: grapple_e_pole_wrap.sh + trace. PARTIAL OBSOLETE: bullet 3 ("faint pink tint beyond 40 m ... ground: grey orb ... sky: no orb") - ground orb colour dropped (d19807f "drop the ground orb colour"), reach sphere gone (P-WPN-57 "Wrong: the reach sphere still drawn"), ground/sky now red X (P-WPN-93). Superseded by P-WPN-93.
P-WPN-21 | KEEP-AUTO | (a)+(e) | Which hits cut the rope: scene_trace with a second scripted agent; client-side display (e).
P-WPN-22 | KEEP-AUTO | (a)+(e)+human | Throw distance ~16 m, wall drop, plant: scene_trace. "noticeably heavier" feel human. PARTIAL OBSOLETE: "shock/kinetic grenade" - no kinetic grenade payload (choices explosive/impulse/shock/rubber, game_config_fields.cpp:131); the impulse case is P-WPN-80.
P-WPN-23 | KEEP-AUTO | (a) | PARTIAL SUPERSEDED: bullet 2 planted-flag hops (disc 1 m beside, mortar ~26 m/s, explosive grenade at base) re-tuned by flag damping, now P-WPN-62 bullet 1 (7c06c98bb, 12-10); bullet 1 "disc on flying flag throws it tens of metres" contradicted by P-WPN-62 bullet 2 ("knocked aside, clearly less than before"). Keep only chaingun drift, GL/ball bounce off cloth, direct pole shot.
P-WPN-24 | KEEP-AUTO | (a)+(b) | Out-of-map fade, no explosion, flag stays in, hits at edge: scene_trace. Railgun beam through wall look: (b).
P-WPN-25 | DROP-COVERED | - | src/unbound/server/game_server_test.cc GameServerPouchTest: RespawnRightAfterDeathKeepsTheSpentCount (:4614), TimeDeadAgesTheCarriedPouchByTheRefillRule (:4634), ResetAgentToAnotherItemAppliesCarriedPouchForThatItem (:4660, capacity clamp), ResetWorldForgetsEveryPouch (:4706), ADuelRoundEndRefills... (:4871), ASliceWarsRoundEnd... (:4923), ACarrierWhoDiesWithTheFlagRespawnsFromZero... (:4839).
P-WPN-26 | KEEP-AUTO | (d)+(e)+human | Kill-line text "(midair N m)", "cratered", fits 720p: ui/feed test + (b). Pling/ka-tching audio cues: (e) audio render + event check; "directional" human.
P-WPN-27 | KEEP-AUTO | (e) | Joiner prediction of cues (one round trip later, lone thump on rejection), wall-lock/grapple classification, replay feed: (e) loopback harness with ping + audio event log. record_replays still a server key.
P-WPN-28 | KEEP-HUMAN | - | First-person framing of heavy guns + DECISION "L guns blocking the upper-left view acceptable" (issue 26-10-18-10 tracks it; framing_a_large_first_person.sh shows it). Could become a Decide: on the issue.
P-WPN-29 | KEEP-AUTO | (e) | Remote muzzle at look -80/0/+80 from a client: loopback harness with two clients (or (b) if scene_viewer renders a remote agent's shots). Supersedes P-WPN-10 bullet 5.
P-WPN-30 | KEEP-AUTO | (a)+human | Push/damage per distance numeric. PARTIAL OBSOLETE: "losing roughly 90 hp from the push (a tenth of the blunt rule)", "whether 35 m reach and 10 % feel right", "a light took about 263 hp" - the 10 % share was removed (310ea9a "boom blaster: every part deals its push damage", 11-06) and push doubled (b78fc83, 11-14); P-WPN-63 bullet 4 and P-WPN-77 carry the current expectation.
P-WPN-31 | KEEP-AUTO | (a)+(e) | Ricochet fade, lift at 85 vs 60 deg: scene_trace. Lagged joiner boom jump: (e) loopback with netem/latency injection. Recoil doubled since (b78fc83): "at 60 deg only the recoil" may read differently.
P-WPN-32 | KEEP-AUTO | (a) | Energy 1/5 per shot (shockwave.hpp energy_cost 800 of heavy 4000), refusal, teammate push without damage, flag/carrier: scene_trace.
P-WPN-34 | KEEP-HUMAN | - | Look (boom_blaster_a_fire.sh covers the slab) + "loudest gun" audio judgement; known issue 26-10-19-09.
P-WPN-35 | KEEP-AUTO | (b) | Mortar rounded box held/hung: weapons_k_mortar_two_shots.sh / carriers_a_heavy_back.sh.
P-WPN-36 | DROP-OBSOLETE | - | "six marks per shot, an even ring of five around one centre": shotgun now fires 8 pellets, centre + regular heptagon (weapons.hpp:131 pellets = 8; weapon_table.hpp:59-67 k_shotgun_pattern; 6c047b2 "Shotgun fires eight pellets ... heptagon ring"). Current pattern check is P-WPN-47 bullet 2; evenness is static_asserted (weapon_table.hpp:106).
P-WPN-37 | KEEP-AUTO | (b) | Shell shapes, orientation in flight, left hand on heavy: scene_viewer stills.
P-WPN-38 | KEEP-AUTO | (b)+human | Ball launcher shape at 720p first/third person; "so small it vanishes" taste.
P-WPN-39 | DROP-COVERED | - | src/unbound/physics/rubber_contact_test.cc StraightFallOnAPatchReboundsAtFullSpeedAndCostsNothing (:134), TheSameFallOffThePatchHurtsAndReboundsSlower (:149), WalkingOnAPatchNeverLeavesTheFloor (:226); unbound/game/rubber_payload_test.cc EveryRubberThrowableBurstsWithNoPushAndNoDamage (:71). Pink flash look is tools/scene_viewer/scenes/rubber_a_patch.sh.
P-WPN-40 | DROP-COVERED | - | rubber_contact_test.cc FlyingIntoAWallInsideACornerBurstReflectsTheHorizontalSpeed (:178, no damage) + floor rebound (:134).
P-WPN-41 | KEEP-AUTO | (a) | Ground-mine case covered (rubber_smoke_test.cc:198), but the hover mine 1 m above ground case is not (test :223 covers only a burst far from every surface).
P-WPN-42 | DROP-COVERED | - | src/unbound/physics/rubber_round_test.cc BouncyRoundInItsWindowReboundsAtFullSpeedOnAPatch (:104) vs BouncyRoundOffThePatchReboundsSlower (:112).
P-WPN-43 | KEEP-AUTO | (d)+(e) | Side-arm list exclusivity and arm list (small + railgun): loadout UI model test (weaponFitsLoadout rule in game/loadout.hpp). Loadout screen per suit is ImGui -> (b) ui_c_loadout_screen.sh with combo open is a new scene_viewer capability.
P-WPN-44 | KEEP-HUMAN | - | Mostly "Judge" taste questions on the crossbow. PARTIAL SUPERSEDED: bullet 1 "one thin bar ... Over-corrected: too small to read as a crossbow ... enough?" was answered by the 50 % longer bar (111c21c, now P-WPN-90). Bolt-per-second "feel like a side arm" is a DECISION.
P-WPN-45 | KEEP-AUTO | (a)+human | Feed damage direct vs feet, deployable chunks: scene_trace numeric. Numbers "about 104, 19, 125, 9 hp" predate the damage-model rework (e066924 blasts as push plus yield, aeef007 direct hits by contact, 310ea9a boom parts deal push damage): VERIFY/rewrite. "Judge whether bouncers hitting that hard is right" = DECISION.
P-WPN-46 | KEEP-HUMAN | - | Sim==rule is covered (weapon_ttk_sim_test.cc ArmorReductionSimTest:529, EverySlotRowKillsEverySuitOnTheModelledTick:378); left are tuning numbers 3/5/9 and "chaingun feels like nothing on heavy". Info page table/viewer markers agree: (d) info page test.
P-WPN-47 | KEEP-HUMAN | - | Mostly role/feel judgements (shuriken reason to exist = DECISION). Objective: shotgun ring centred (projectile_test.cc:2572 centre pellet), 2D fan spread (weapon_table.hpp comment + 2D up_mix), "numbers updated" vague.
P-WPN-48 | KEEP-AUTO | (d)+(e) | Same numbers in card, sign, browser tab, info page: one generated-number cross-check test. Browser tab "never run in a test" -> (e) headless browser capture of --configure. Numbers "splash dps 563 / dps 588" predate the 5/6 GL damage of P-WPN-63 (e066924, 11-06): VERIFY. "Judge: two amounts to add?" human.
P-WPN-49 | KEEP-AUTO | (d)+(e) | No blank TTK cell and Notes: info page test; viewer marker placement "never been run": (e) headless browser screenshot. "Mortar on heavy reads 5.90 s" predates damage-model rework (line last touched 61a211a 11-06 01:53, before e066924 22:31): VERIFY. Swing timing vs table covered by MeleeKillsEverySuitOnTheModelledTick (weapon_ttk_sim_test.cc:432).
P-WPN-50 | KEEP-AUTO | (a)+human | One-shot at 320 km/h, quarter at 150, retract, press rules, fire lock: scene_trace. PARTIAL STALE NUMBERS: "one-shot 103 / 193 / 300" and "about 100 armour" -> P-WPN-66 (later, d8d1e4a) says ~101/192/300 and 113; card format covered by loadout_stats_test.cc:454.
P-WPN-51 | KEEP-AUTO | (b)+human | Lance look and band glow: speed_lance_a_deploy.sh / speed_lance_b_rings.sh. Band thresholds "103 / 193" stale -> ~101/192 (P-WPN-66). Readability from 20-40 m human (issue 26-11-03-08).
P-WPN-52 | KEEP-AUTO | (b)+(e) | Hold pose: speed_lance_c_hold.sh (+ speed_lance_hold_scene_test.cc). Second player's hands: (e).
P-MOV-28 | KEEP-AUTO | (b)+(e) | Flight pose and mains lit: body_motion_b_ski_and_flight.sh, thruster_*.sh. Full-lean upper mains "unphotographed: scene viewer runs out of energy" -> (e) scene_viewer energy override. "reads as curled" human.
P-MOV-29 | KEEP-AUTO | (b)+human | Looking down per suit/faction: body_motion_a_standing_pitch.sh, core_beard_a_heads.sh. STRUCTURE BUG: its Correct/Wrong/Also bullets (lines 244-249) sit under P-MOV-33. Chin-on-yoke "say whether it shows" human (issue 26-11-18-05).
P-MOV-30 | KEEP-AUTO | (a)+human | Step-up heights 0.1/0.15 rise, 0.3/0.5 stop, 10 cm/20 cm ledge, perch: scene_trace with --structure boxes. (5) perch "judge" human.
P-MOV-32 | KEEP-AUTO | (a) | Edge drop only when centre over edge on rabbit_hole: scene_trace.
P-MOV-31 | KEEP-AUTO | (b)+human | Step dip duration/shape: numeric part via stepDipAt unit tests; look "wobble/lag" human; (5) judge.
P-MOV-33 | KEEP-AUTO | (a)+human | 1 brake to stop, 2 hover times 2/2.6/4.5 s, 3 no return to spot: scene_trace. "Judge whether too generous", "nearly free climb decay acceptable" are DECISIONS.
P-MOV-35 | KEEP-HUMAN | - | Watch a route video. Step 2's "return_ms equals step 1's" covered by tools/route_replay/route_replay_test.cc RecordRouteReplay.GrabAndCaptureMatchRollRoute (:238); grab/carry/cap covered by scene_replay_route_smoke_test.cc. Left: humanly flyable look.
P-MOV-36 | KEEP-HUMAN | - | Judge high/low legs and flicks in video. "dangerous_crossing_t2's winner uses the modes family" is objective (c).
P-MOV-37 | KEEP-AUTO | (c) | "Moves from the first frame after spawn" is numeric from route_replay output. PARTIAL OBSOLETE: names `generated/route-baseline-air/<map>.replay.ubd`, but those files are `.ubreplay` (ls), and the `.ubreplay` suffix is refused since 0ef620f (12-09; route_replay_test.cc:129, config_server.hpp:44). Must regenerate.
P-MOV-38 | KEEP-HUMAN | - | Compare survey gates/launches with the map by eye; survey files exist (generated/route-baseline-air/survey-*.txt); --survey still in route_io.cpp:79.
P-MOV-39 | KEEP-HUMAN | - | Judge winners. "leaves the play area / launch uphill" objective. Watch `.replay.ubd` files: generated/route-baseline-site holds only `.ubreplay` (refused since 0ef620f).
P-MOV-40 | KEEP-AUTO | (c) | Return times vs site baseline numeric (route_search summary). Same stale `.ubreplay` files in generated/route-baseline-depth; baseline times predate later kernel changes (flag line 12-06, blast cover 12-08) - re-baseline.
P-WPN-53 | KEEP-AUTO | (a)+(b)+(e) | Sim off/on covered by left_hand_laser_test.cc:203/235/261 and left_hand_test.cc LaserWantedBusyTest; visuals human_hands_d_laser_busy.sh; joiner timing (e). PARTIAL OBSOLETE: bullet 5 "mortar drawn (its laser is always on)" - shoulder weapons start unguided now (combat.md; 11f305306).
P-WPN-62 | KEEP-AUTO | (a)+human | Planted/flying flag pushes after damping: scene_trace numeric; "pushes look unchanged" relative to before = human. Fresh (12-10).
P-WPN-63 | KEEP-AUTO | (a)+(b) | Disc/grenade damage and launch speeds stated numerically (10 vs 6 m/s, 20 vs 12, 125 vs 150): scene_trace. Loadout impulse line / tutorial popup text: (d)/(b). Phrased against "before" (11-06).
P-WPN-64 | KEEP-AUTO | (a) | Ball ~7 m/s per hit, S vs L disc deflection: scene_trace. Overlaps P-WPN-08 bullet 1.
P-WPN-65 | KEEP-AUTO | (a) | Hits-to-kill and shove speeds per weapon: scene_trace / weapon_ttk_sim_test (sim==table already covered at :378). Shuriken one-shot closing speed threshold: (a).
P-WPN-66 | KEEP-AUTO | (a)+(d) | Swings to kill 3/8, lance 113, rings ~101/192/300: scene_trace; loadout strings "per hit 213/106/113 + speed²" partly covered by loadout_stats_test.cc:454 (format, not values).
P-WPN-67 | KEEP-AUTO | (d)+(e) | Card lines covered by loadout_stats_test.cc MeleeStatLinesTest.BucklerNamesItsBlockCostDrainAndSetup (:470); combo order, tutorial booth sign, info page/browser card unphotographed -> (e) scene_viewer combo-open + headless browser capture.
P-WPN-68 | DROP-COVERED | - | src/unbound/physics/buckler_step_test.cc ThePoolFollowsTheDrainFromTheCommitTickOn (:128), TheSameRunWithoutTheBucklerEndsAboveItsStart (:147), APistolMagazineChangeRetractsItOnTheTickTheReloadStarts (:246), AnEmptyPoolRetractsItAndOnlyAFreshPressRaisesItAgain (:213); laser: unbound/kinematics/left_hand_test.cc ARaisedBucklerAloneMakesItBusy (:313) + ABusyHandWantsNoLaser (:343). Drain 20/s = 2/1/0.5 % of 1000/2000/4000.
P-WPN-69 | KEEP-HUMAN | - | Mechanics covered (buckler_block_test.cc ApplyFrontalDamageTest :175/:190/:224/:137/:144; buckler_block_smoke_test.cc:135). Only "Judge: is 2 energy per hitpoint too strong on the heavy?" remains = DECISION.
P-WPN-70 | KEEP-AUTO | (b) | Buckler pose at pitches: buckler_a_pose.sh + buckler_pose_scene_test.cc. "Known: snaps up" accepted.
P-WPN-71 | KEEP-AUTO | (b)+(e)+human | Dome/lens/tint look: buckler_b_dome.sh; 2D (b with --backend 2d); spectator follow view (e). "Report" items (rings at 90/120 FOV, visibility at 30 m) human.
P-WPN-72 | KEEP-HUMAN | - | Mechanics covered by buckler_step_test.cc BucklerShotDropTest (:336 chaingun first round, :404 grenade release, :435 held key never re-raises, :447/:458 cooldown refuse/raise, :413). Only "Judge: does 0.7 s + 0.2 s feel right" remains = DECISION.
P-WPN-73 | KEEP-AUTO | (b)+(e)+human | Flare/pop look: buckler_c_block_flash.sh + buckler_block_flash_scene_test.cc; swapped roles over network (e). "Judge 400/150 ms" = DECISION.
P-WPN-74 | KEEP-AUTO | (b) | Hand-held barrel on tracer line at all pitches: steep_aim_a_hand_held_side.sh, hands_a_pistol_pitch.sh. "nothing changes against the previous build" relative.
P-WPN-75 | KEEP-AUTO | (a)+(b)+(e) | Barrel launch tilt and shells on dot: scene_viewer (weapons_k_mortar_two_shots.sh / guided_crosshair.sh); remote viewer (e).
P-WPN-76 | KEEP-AUTO | (b)+human | Robot-arm barrels on the view line: rails_*.sh. "say whether it is visible enough to matter" (issue 26-11-11-06) human.
P-WPN-77 | KEEP-HUMAN | - | "Judge whether the push now reads as exceptional knockback" + relative "further than before". Numeric throw distance could be (a).
P-WPN-78 | DROP-COVERED | - | src/unbound/physics/melee_line_test.cc ResolveMeleeHitsLineTest.AWallBetweenStopsTheSwingAndWithoutItTheHitLands (:311, no damage, no push), AnAttackerPressedAgainstAWallOnItsLeftStillReachesATargetInTheOpen (:215), ATerrainRidgeAboveTheLineBlocksAndOneBelowItDoesNot (:281), ResolveSpeedLanceHitsLineTest.AWallBetweenRefusesTheTargetAndTheLanceStaysOut (:370), AShockBatonSwingStoppedByAWallGivesNoOvercharge (:324), MeleeLineSmokeTest (:476).
P-WPN-80 | DROP-COVERED | - | src/unbound/physics/flag_step_test.cc StepWorldFlagIntegrationTest.ConcdFlagOfARestingCarrierPlantsAboutFiveMetresAlongTheHit (:3312), ThrownKineticHitOnACarrierConcsTheFlagAtTheDocumentedVelocity (:3265), ConcDropIgnoresTheVerticalPartOfTheGrenadeVelocity (:1200), ResolveFlagTouchesCatchTest.TheLauncherCannotTakeItOneTickBeforeTheGraceEnds/TakesItOnceTheGraceHasPassed (:3828/:3843).
P-WPN-82 | KEEP-AUTO | (a) | Impacts on the rabbit_hole tunnel wall (path rule, combat.md k_impact_off_path_mm): scene_trace impact points vs wall on the real map.
P-WPN-83 | KEEP-AUTO | (e) | Local bot part covered: buckler_dome_collision_test.cc ALateralRoundStopsOnTheDomeAndIsPaidInEnergyForEverySuit (:143), TheRoundStopsWhereSweptSphereDomeEntryTouches (:156), TheLateralRoundFromBehindCrossesTheFlatFaceWithoutAHit (:334). Remaining: second client's shots/tracers -> loopback harness.
P-WPN-84 | KEEP-AUTO | (a)+(b) | 16 rounds, ~14 rps, 0.65 s reload, auto resume, 50 ms draw: scene_trace; pips: weapons_pips_a.sh (step says already seen). Damage vs disc/chaingun S: (a).
P-WPN-85 | KEEP-AUTO | (a)+(b) | Semi-auto 6.7/s, 6 rounds, 0.5 s reload, laser off during reload (left_hand_test.cc:257 covers the laser), loadout order. PARTIAL OBSOLETE: "Known for now: the revolver uses the pistol's shape" - revolver has its own model (frame, drum: combat.md; P-WPN-88/89). Tutorial booth unphotographed (b).
P-WPN-86 | KEEP-HUMAN | - | Colour tone judgement (darker gold vs brown) + sound. "placeholder magazine" wording stale (revolver reloads a drum, P-WPN-89).
P-WPN-87 | KEEP-AUTO | (b) | Pistol shorter/slimmer than shotgun, rounds from front face: sidearm stills. PARTIAL OBSOLETE: (2) "a chunky block ... until its model lands" and (3) "the models plan replaces it" - revolver model landed (P-WPN-88/89, combat.md "drawn as a square frame ... round drum").
P-WPN-88 | KEEP-AUTO | (b)+human | Side-arm model shapes: stills; (2) silhouettes told apart at 5/20 m human. (1) and (3) overlap P-WPN-89.
P-WPN-89 | KEEP-AUTO | (b) | Plain solids, no dark disc, drum seated once: stills (judge bore shading human).
P-WPN-90 | KEEP-AUTO | (b)+human | Stills already in generated/sv/impaler-xs-arms/; "reads as a crossbow" human (issue 26-11-04-04 (a)).
P-WPN-91 | KEEP-AUTO | (d)+(e) | Names/former tokens covered by unbound/common/weapon/weapon_token_test.cc ImploderRenameTest (:77/:93/:107); HUD name not cut off: (b); --configure loadout tab and info page: (e) headless browser.
P-WPN-92 | DROP-COVERED | - | src/unbound/serve/info_page/info_page_order_test.py test_rows_start_with_lead_families_in_order (:65) and test_weapon_table_lists_graph_rows_first_in_matrix_order (:83) on the generated page; LEAD_FAMILIES (make_info_page.py:473) is exactly the step's order with imploder before impaler.
P-WPN-93 | KEEP-AUTO | (b) | Stills in generated/sv/grapple-aim-legibility/; strafing lag (b with motion). Known issue 26-11-30-12.
P-WPN-94 | DROP-COVERED | - | src/unbound/physics/flag_line_test.cc FlagLineSmokeTest.NoGrabThroughAStandDeckAndAGrabOnTheDeckBesideTheFlag (:439), AnEnemyStandingOnTheStandBetweenDoesNotBlockAGrab (:363), AReturnThroughADeckIsRefusedAndAllowedWithoutIt (:303), AWallAcrossALevelLineBlocks... (:149).
P-WPN-95 | KEEP-AUTO | (a) | Rule tested (explosion_cover_test.cc:360 FullyCoveredAgentIsNeitherPushedNorDamaged) but the over-corrected case (burst on the platform beside you) hits open issue 26-12-08-10 (seated centre blocks shallow lines): needs a real-map scene_trace on raindance_t1.
P-WPN-96 | KEEP-AUTO | (a) | Partial cover tested (explosion_cover_test.cc:393) but a burst on a far slope is the seated-centre case of issue 26-12-08-10; real-map scene_trace.
P-WPN-97 | KEEP-HUMAN | - | "jump height matches what you remember" is memory/feel; 5-8 m floor burst watch is ISSUE 26-12-08-10 (could be (a)).
P-WPN-98 | KEEP-AUTO | (a) | Planted flag behind a pillar vs open 2-3 m: scene_trace on raindance_t1 (planted-flag cover not directly tested; flying flags are, explosion_cover_test.cc:448/:626/:637).
P-WPN-99 | KEEP-AUTO | (a) | Rope cut and resting grenade behind walls: scene_trace; no rope-cut cover test found.
P-WPN-100 | KEEP-HUMAN | - | DECISION on branch blast-push-t2 (branch exists; issue nit-26-12-08-13 "Decided: wait for playtest P-WPN-100"). Not a test.
P-WPN-101 | KEEP-HUMAN | - | Same DECISION (splash fairness) on branch blast-push-t2; tutorial overshoot objective (a).
P-WPN-81 | KEEP-AUTO | (a) | Disc burst on the wall face at your height, shallow-angle disc flies on, mine stays your side: scene_trace on skatepark.
P-WPN-55 | KEEP-AUTO | (b) | Side arms shorter than small guns, folded arms on gun: stills. PARTIAL OBSOLETE: "open arms ... 88 mm each side, capped by the light suit's view" - bar is now 132 mm per limb and demoted from the view-ray check (111c21c "Impaler XS bar 50 percent longer: half span 66 mm, demoted from the held-gun ray check"); P-WPN-90 is the current check.
P-WPN-56 | KEEP-AUTO | (b)+(e) | Fixed-size dot, none in sky: stills at two distances; joiner's dot (e).
P-WPN-57 | KEEP-AUTO | (b) | Droop at 40 m and no reach sphere: stills (generated/sv/grapple-aim-flight exists). PARTIAL SUPERSEDED: ground/sky red-X parts duplicate P-WPN-93 bullets 2-3; "arcs from beside your head" contradicts P-WPN-93 "from the launcher" (both edited in 4eee9cb).
P-WPN-58 | KEEP-AUTO | (b)+(c)+(e) | Streak start at barrel while strafing: scene_viewer motion stills or replay capture at 25 %; joined client refused shots: (e). "laser on" now means guided on (rewrite nit).
P-WPN-59 | KEEP-AUTO | (b)+(e)+human | Tracer from top barrel tip: stills/replay. Joiner ring stutter "Judge" human.
P-WPN-60 | KEEP-AUTO | (b)+(e) | Grip grey vs hand: stills; combo list order (e); tutorial signs (b). PARTIAL: tutorial bullet lists only SPEED LANCE / SWORD / SHOCK BATON but the melee row now has a buckler booth too (maps/ubd_tutorial_source/gen_tutorial.py:187-188). Trail colour question = issue 26-09-20-00 (a) (human).
P-WPN-61 | KEEP-AUTO | (b)+human | Baton head shape: shock_baton_a.sh; visibility at contact (issue 26-09-20-02 (c)) human.
P-WPN-102 | KEEP-AUTO | (d) | Latch rules covered at function level (ballistic_aim_test.cc NextGuidedTest :814 held key keeps latch, :843 switch-tick press, :853 fresh unguided); the respawn-with-held-key path and chaingun laser after the combined press need a game_server/session test or scene_trace with a respawn.
P-WPN-103 | KEEP-AUTO | (a)+(b) | Toggle shared by both shoulders, rows "(guided)" (hud_bar_values_test.cc:881/:895), grenade lands on mark (GuidedToggleSmokeTest :1261); row-fits-badge look (b).
P-WPN-104 | KEEP-AUTO | (b) | Arm launcher pitch vs mark distance, claws on gun: stills at marks.
P-WPN-105 | KEEP-AUTO | (a)+(b) | Out-of-reach elevation hold and short bursts covered in part (ballistic_aim_test.cc:1608, :1659 GL); mortar ~280 m and barrel draw (b)/(a).

---

## Triage: sections REP (59 steps, incl. 23 P-MOD-* that sit under the REP heading) and ARM (59 steps)
ID | verdict | route (KEEP-AUTO) | evidence / reason

### ARM
P-ARM-01 | KEEP-AUTO | (b) | static held-gun and hand placement at fixed pitches; the scene_viewer can pose it (`--weapons --slot --do look:`)
P-ARM-02 | KEEP-HUMAN | - | "acceptable?" is a decision. PARTIAL: "left arm stretched along the aim at every pitch" assumes the laser is on by default; shoulder weapons now start unguided (11f3053, KEYS bind_marker_laser, P-WPN-103)
P-ARM-03 | KEEP-AUTO | (b) | clipping at fixed pitches per suit and weapon; "report which clips at -20" could be a measure in arm_layout (d)
P-ARM-04 | KEEP-AUTO | (b) | third-person bullets (b); bullet 2 "does your viewmodel shiver" stays human; bullet 4 (hits at the crosshair) is mostly covered by projectile_test.cc:2554/2563 (launch ray through the aim point)
P-ARM-05 | DROP-SUPERSEDED | - | tube draw and put-away path = P-ARM-70 (same phases, timed); stow tubes = P-ARM-62; utility-arm lift = P-ARM-57; its Known "26-09-15-06 (d)" no longer exists (the issue file has only (a), (c)), and status/animation.md says the heavy clears the hanging large gun (asserted)
P-ARM-06 | DROP-SUPERSEDED | - | hang and draw of the heavy large gun = P-ARM-71; draw/stow at +-89 and 0.4 s, plus the large<->arm switch = P-ARM-19 bullets 2 and 4; crosshair hits at 10 m = P-ARM-04 bullet 4; written in the carrier era (last touched 10-12)
P-ARM-07 | KEEP-AUTO | (b) | loadouts given, testbed stills. PARTIAL: "(idle silhouette above the head ok?)" is answered for medium/heavy by the straight-back hang with the top below the helmet (20344e1, b0bd8ea; P-ARM-71/81). P-ARM-19 borrows its loadouts, so keep it
P-ARM-08 | KEEP-AUTO | (b) | rail and claw stills. PARTIAL: bullet 2 "broad flat rail" and bullet 4 "flat rail under the gun, broad fixed clamp" are obsolete: the rail is 40 mm since 4f1530d, checked by P-ARM-27
P-ARM-09 | KEEP-AUTO | (b) | reload stills at fixed times. PARTIAL: pistol bullet obsolete: "white magazine sticks out of the left fist" is now "the magazine slides down onto the open palm" (status/animation.md side-arm reload; P-ARM-77 (1))
P-ARM-10 | KEEP-AUTO | (b) | rig_*.sh stills; the live bullets stay human. PARTIAL: the "hand-over" rig script is gone (rig_e deleted in 8076876 "carrier pairs removed"; only rig_a/b/c/d/f/g exist)
P-ARM-61 | KEEP-AUTO | (b) | rig_f_flag_reach.sh at distances and azimuths; the "no pop" at full speed stays human
P-ARM-62 | KEEP-AUTO | (b) | static tubes per team and suit (`--ego-team`)
P-ARM-63 | KEEP-AUTO | (b) | tubes_a_switch.sh frame by frame; the replay at 25 % stays human
P-ARM-69 | KEEP-AUTO | (b) | explicit 820-900 ms frames in tubes_a_switch.sh
P-ARM-70 | KEEP-AUTO | (b) | timed frames 300-950; "judge at 60 Hz flip" stays human. PARTIAL: Known "arm-slot guns meet the tube paths (ISSUE 26-11-28-01)": the issue was closed in b0bd8ea; per status the medium is clear (asserted) and the light is clear except impalers (<= 10 mm)
P-ARM-71 | KEEP-AUTO | (b) | listed scene scripts at listed times; "crowd the chase camera" stays human
P-ARM-72 | DROP-OBSOLETE | - | (2) "releases near 80 degrees on the light" contradicts status/animation.md ("light about -40 down and +50 up") and P-ARM-73; (4) "heavy: left hand stays at ready (expected)" contradicts P-ARM-73 and status (heavy support rows -40..35). (1) is covered by P-ARM-73/80, (3) the laser by P-ARM-13 bullet 3
P-ARM-73 | KEEP-AUTO | (b) | stills at pitches 0, +-40, +-50; pops during the sweep stay human
P-ARM-74 | DROP-COVERED | - | left_elbow_ready_test.cc:503 (heavy ready pistol -> small gun with no elbow jump), :470/:486 (first switch tick keeps the left arm, no ms step moves the elbow far), :339 (no jump at either interval end), :380/:402 (over-correction side)
P-ARM-77 | KEEP-AUTO | (b) | reload stills; (4) "a second player sees the same" needs a loopback remote-pose check (e)
P-ARM-78 | DROP-OBSOLETE | - | the ring link was replaced by a knee fork that is drawn at rest (54635dc "fork ... drawn at rest and on the arc and hidden in the hand"); "at 100 no ring" is now wrong; the "Decide: ... change in SA-6b?" has been decided; superseded by P-ARM-82. NOTE: P-ARM-24 (REN section) still points to P-ARM-78 and says "no link is drawn at rest"
P-ARM-76 | KEEP-AUTO | (b) | reload pose at +-89; (3) second player (e)
P-ARM-75 | KEEP-AUTO | (b) | (1)-(2) stills at pitches; (3) motion at full speed stays human
P-ARM-12 | KEEP-AUTO | (b) | static model checks. PARTIAL: "carrier arms thin" is obsolete (carrier pairs removed, 8076876)
P-ARM-13 | KEEP-HUMAN | - | two clients, laser trailing during fast swings. PARTIAL: "Heavy with the large weapon: beam on without middle mouse while drawn" contradicts the guided toggle (11f3053; P-WPN-103 "Wrong: the beam on right after spawn")
P-ARM-14 | KEEP-AUTO | (b) | hand stills. PARTIAL: "Back view: each carrier arm ends in a small closed clamp ... empty carriers' clamps open" is obsolete (8076876); "stowed blade stops short of the gun": melee rests as a 10 cm grip on the left forearm (P-ARM-25)
P-ARM-15 | KEEP-HUMAN | - | lean feel, "noise?"; the flight-legs part overlaps P-ARM-85 (legs swing into the plume)
P-ARM-16 | KEEP-HUMAN | - | foot slide, "how bad?"
P-ARM-17 | KEEP-HUMAN | - | "carving or broken?", wall-lock feel
P-ARM-18 | KEEP-AUTO | (d) | game_host loopback test: the joiner's held weapon replicates at spawn, a swap plays once, not on every snapshot
P-ARM-19 | KEEP-AUTO | (b) | stills at +-89, -60..60. PARTIAL: the silhouette bullet ("medium's arm rises up the helmet's back like a fin", "heavy's twin first segments stand as posts", "drawn gun rides above the helmet") is stale since the straight-back hang (20344e1, b0bd8ea; P-ARM-71/81: level arm, top below the helmet)
P-ARM-21 | KEEP-AUTO | (b) | the scene_viewer command is in the step
P-ARM-28 | KEEP-AUTO | (b) | framing_a_large_first_person.sh
P-ARM-29 | KEEP-AUTO | (b) | third-person still of the large gun on the shoulder
P-ARM-30 | KEEP-HUMAN | - | "reads as a run", float feel (gait_a_run.sh gives partial stills)
P-ARM-31 | KEEP-AUTO | (b) | feet never cross: frame sequence of a strafe
P-ARM-32 | KEEP-HUMAN | - | "judge the stamp", input-lag feel
P-ARM-33 | KEEP-HUMAN | - | running viewmodel, size of the pop
P-ARM-34 | KEEP-AUTO | (b) | CORE arm stills (`--ego-team 1`)
P-ARM-35 | DROP-OBSOLETE | - | "arms look as before this plan" is relative to 11-02; DEEP arms changed since (telescope rings P-ARM-37, 5b075e940) and the tubes were reworked (P-ARM-62..70)
P-ARM-36 | KEEP-HUMAN | - | first-person smoothness and flicker
P-ARM-37 | KEEP-AUTO | (b) | faction_c_tubes.sh
P-ARM-38 | KEEP-AUTO | (b) | static mortar draw, DEEP
P-ARM-39 | DROP-OBSOLETE | - | "as before this telescope look" is relative to 11-02; the CORE/MERC tubes were reworked since (P-ARM-62..70, 11-23..12-01)
P-ARM-40 | KEEP-HUMAN | - | DECISION ("decide whether that stands"); visuals (b) via armour_core_a_views.sh
P-ARM-41 | KEEP-AUTO | (b) | first-person stills, team 1
P-ARM-42 | KEEP-HUMAN | - | DECISION ("from behind nearly nothing shows: decide"); visuals (b)
P-ARM-43 | KEEP-AUTO | (b) | "never measured or shot": the scene_viewer can pose a look of +60
P-ARM-44 | KEEP-HUMAN | - | debris fade in motion
P-ARM-45 | KEEP-AUTO | (d) | the gun stays in the slice plane at every cursor angle (numeric aim-clamp test); the joiner part is a loopback test (e)
P-ARM-46 | KEEP-AUTO | (b) | hand_carry_a_switch.sh. PARTIAL: "the left hand points the laser with the rail": the arm weapon is a shoulder weapon that now starts unguided (KEYS bind_marker_laser, 11f3053): verify
P-ARM-47 | KEEP-HUMAN | - | "Judge: whether the carried gun blocks aiming"
P-ARM-48 | KEEP-HUMAN | - | "Judge ... pop at full speed"
P-ARM-49 | KEEP-HUMAN | - | the step says it is not seen in the scene viewer, judge by eye
P-ARM-52 | KEEP-HUMAN | - | lean feel, remote players
P-ARM-66 | KEEP-HUMAN | - | judge the snap and the chicken wing
P-ARM-68 | KEEP-HUMAN | - | "reads as a cane handle?"
P-ARM-64 | KEEP-AUTO | (b) | static shingle stows, gaps
P-ARM-65 | KEEP-HUMAN | - | DECISION ("say whether either is acceptable"); visuals (b)

## REP (with the P-MOD steps that sit under the REP heading)
P-MOD-89 | KEEP-AUTO | (e) | (a)-(c) covered: flag_denials_test.cc:167/297/306/356 and flag_denial_smoke_test.cc:77; (d) summary layout and click-to-replay need "match summary screen in scene_viewer"
P-MOD-90 | KEEP-AUTO | (e) | text and tone covered: event_log_test.cc:538-597; the fit at 720p needs event-log staging (the step says the scene_viewer cannot stage it)
P-MOD-91 | DROP-COVERED | - | game_host_test.cc:6682 GameHostSmokeTest.WarmupLoadoutPicksWhileAliveAreTheBodiesTheMatchGoesLiveIn (listen host and joiner over loopback, pick while alive, /ready, go-live suit and spawn hold); :6654 AReserveOnlyPickOverTheSuitCapGoesLiveInTheBodysLoadout (cap fallback)
P-MOD-92 | KEEP-AUTO | (d) | game_host_test.cc:5331 covers the promotion building a default body; add team area, medium, and "a fresh host stays bodiless"
P-MOD-93 | DROP-COVERED | - | match_stats_test.cc:1518 ACarrierKilledAgainAfterRespawningIsNoCarrier, :1533 ACapturerKilledRightAfterItsCaptureIsNoCarrier
P-MOD-94 | KEEP-AUTO | (d) | game_host_test.cc:7366 covers a refused switch keeping the role (missing team); add the suit-cap refusal
P-MOD-95 | DROP-COVERED | - | host_commands_test.cc:246 (unknown stem: map unchanged, "failed to load" line); game_host_test.cc:5285 (the requester alone hears it), :5294 (a gone requester's reply reaches everyone); host_commands.cpp:88/116 route the reply
P-MOD-96 | KEEP-AUTO | (d) | chat refusals covered (local_commands_test.cc:635-648); add the startup fallback line and the config-page greying
P-MOD-97 | KEEP-AUTO | (d) | server_clamp_test.cc partly covers it; a loopback test for the host backend and joiner demotion
P-MOD-98 | KEEP-AUTO | (d) | game_server_test.cc:7381 covers TDM rows across intermission; add CTF role points on Tab
P-MOD-16 | KEEP-AUTO | (e) | headless app harness (spawn screen state, respawn spot and suit); "developer: leg B as heavy" stays human
P-MOD-17 | KEEP-AUTO | (e) | booth equip and refusal flow; prop size judge stays human
P-MOD-18 | KEEP-AUTO | (d) | tutorial bots_test.cc scope (cluster scripts, respawn 5 s, turret)
P-MOD-19 | KEEP-AUTO | (e) | UI gating of L and loadout keys
P-MOD-20 | KEEP-HUMAN | - | "easy to reach and leave?", glow look
P-MOD-21 | KEEP-AUTO | (e) | spawn-pick clicks and respawn location
P-MOD-22 | KEEP-AUTO | (e) | key-name texts and respawn facing (facing also (d) director tests)
P-MOD-23 | KEEP-HUMAN | - | PARTIAL: obsolete bullets: "Leg A ... from the roof's north-east corner to the wall east of A" and "roof's east end under leg A's walls" (wall now on A's rim, 7efa684/c0ccf09, P-MAP-114/118); "Leg D: two blue pads" (now building grey, c0ccf09, P-MAP-114 (D)); "Leg E: the large orb and two small orbs" (one orb, c0ccf09, status/modes.md:11, P-MAP-114 (E))
P-MOD-24 | KEEP-HUMAN | - | view and visibility judgements
P-MOD-25 | KEEP-HUMAN | - | "can you see the hole coming"
P-MOD-26 | KEEP-HUMAN | - | readability; its two questions duplicate the open Decide items 26-10-27-10 (f), (g)
P-MOD-27 | KEEP-AUTO | (e) | HUD rows match held weapons after 10 deaths (objective); letters (b)
P-MOD-28 | KEEP-HUMAN | - | judge model sizes, easter egg; the popup list predates the TARGETING LASER popup (status/modes.md:11)
P-REP-01 | KEEP-AUTO | (d) | chat bullets covered: chat_commands_test.cc RecordChatCommandTest (:1454-1520), local_commands_test "local play does not record"; file creation and growth by a loopback test; label (b)
P-REP-02 | KEEP-AUTO | (d) | record over loopback, run replay_info: no truncation, orphan_deltas 0, ring duration
P-REP-03 | KEEP-HUMAN | - | smoothness, reversed sound
P-REP-04 | KEEP-HUMAN | - | browser and replay UI clicking
P-REP-05 | KEEP-HUMAN | - | feel, tuning values. PARTIAL: "five spectator_* graphics settings": they live in the game config (configs/default.game.cfg:21-25); the fly-to bullet overlaps P-REP-31
P-REP-06 | KEEP-AUTO | (b) | `--spectator-hud --spectator-rows`. PARTIAL: "followed player's bars sit just under the score bar" is obsolete: a follow draws the player layout (efc05e5; presentation.md:28)
P-REP-07 | KEEP-HUMAN | - | stutter, memory after 20 min
P-REP-08 | KEEP-AUTO | (b) | `--killcam-label`, banner placement at two sizes
P-REP-09 | KEEP-HUMAN | - | readability over a busy frame, smoothing
P-REP-10 | KEEP-AUTO | (d) | killcam_test.cc KillCamSkipDelayTest covers part; key handling (e)
P-REP-11 | KEEP-AUTO | (e) | screen flow after death; contrast question stays human
P-MOD-72 | KEEP-AUTO | (d) | mostly covered: game_server_spot_test.cc:141-230, spot_line_smoke_test.cc:71; marker-turret lock and the 5 s re-mark remain
P-MOD-73 | KEEP-AUTO | (d) | mostly covered: match_stats_test RolePoints, game_server_role_points_test.cc; near-flag and FLEX bonus remain
P-REP-12 | KEEP-HUMAN | - | speed-curve feel and sound pitch
P-REP-13 | KEEP-AUTO | (d) | the joiner's kill-cam finds the fatal shot (issue 26-10-11-05 open)
P-REP-14 | KEEP-AUTO | (c) | replay frame dumps compared to live; format-1 rejection (d)
P-REP-15 | KEEP-AUTO | (c) | replay frames at 25 %
P-REP-16 | KEEP-AUTO | (c) | plume direction in replay frames
P-REP-17 | KEEP-AUTO | (e) | match summary and highlight screen not stageable
P-REP-19 | KEEP-AUTO | (a) | trace_g_aim_lead.sh digest kill line -> make it a smoke test; the visual half (b)
P-REP-21 | KEEP-AUTO | (e) | edit_smoke_test.py checks only codec and duration; needs frame and audio probes
P-REP-22 | KEEP-AUTO | (c) | frame count line, HUD content of frames by an image agent; audio sync (e)
P-REP-23 | KEEP-AUTO | (c) | track shots in frames; step 2 covered by replay_capture_test.cc:451
P-REP-24 | KEEP-AUTO | (c) | frame count and ramps; pitch "stairs" stays human
P-REP-25 | KEEP-AUTO | (e) | interactive replay with scripted keys (Home, F7, keypad +); step 4 CLI error (d)
P-REP-26 | KEEP-HUMAN | - | taste; DECISION items "decided by the developer"
P-REP-27 | KEEP-AUTO | (e) | black midpoint luma, silent 8x audio: frame and audio probes
P-REP-28 | KEEP-AUTO | (c) | frames already shot; the "worth smoothing" judge stays human
P-REP-29 | KEEP-HUMAN | - | three players. PARTIAL: "wrist laser (V)": V is the voice menu, the laser is Mouse Middle (KEYS.md:56-57)
P-REP-30 | DROP-COVERED | - | scene_replay_route_smoke_test.cc:126 KatabaticRouteGrabsAndCaptures (same route via scene_replay, asserts grab and capture in the digest, grab < capture); scene_replay_run_test.cc:847 RouteRunnerClosesOnTheEnemyStand; demo_c's own Correct is the digest
P-REP-31 | KEEP-HUMAN | - | glide feel; the setup is still valid (tumi.game.cfg:23-24 still 60/30)
P-REP-32 | KEEP-AUTO | (c) | replay capture per self_view, image agent; kill-cam and live spectate part (e)
P-REP-33 | KEEP-AUTO | (e) | the timeline takes no markers in the scene_viewer and captures carry none
P-REP-34 | KEEP-HUMAN | - | watch the video. PARTIAL: the gameplay bullet is superseded by P-REP-49 (advent 02 redo c69a88a); the Known "spectating | up next strip ... in every gameplay frame" is stale (capture HUD sets drop the queue line, P-REP-35 (3))
P-REP-35 | KEEP-AUTO | (c) | step 3 frames by an image agent; the queue-line placement (b)
P-REP-36 | KEEP-AUTO | (c) | capture frames by an image agent

---

## REN triage (docs/PLAYTEST.md lines 634-1082, 162 steps)
ID | verdict | route | evidence / reason
P-ARM-22 | KEEP-AUTO | b | steep_aim_a_hand_held_side.sh, hands_a_pistol_pitch.sh pitch sweep; hand-on-grip/forearm-through-gun objective; "Over: gun hides behind arm" stays human
P-ARM-24 | KEEP-HUMAN | - | REWRITE rest bullet: "no link is drawn at rest (ring only during draw, P-ARM-78)" is wrong now: fork drawn at rest (docs/status/animation.md:12 "The fork is drawn at rest and on the arc"; P-ARM-82); rest/draw parts could go (b) sidearm_a_snap.sh/readiness_a_sidearm_draw.sh
P-ARM-25 | KEEP-AUTO | b | 25 ms / 250 ms grab/slide timeline is frame-objective: scene viewer --do melee --at (hands_e_melee_left.sh, melee_pitch_a/b.sh)
P-ARM-26 | KEEP-AUTO | b | already a scene script with exact times (human_hands_b_laser_melee_reload.sh); in-game 720p "stud reads as part of hand" human
P-ARM-27 | KEEP-AUTO | b | rails_a..g_*.sh cover rail/claw/saddle and first-person grapple sliver
P-ARM-23 | KEEP-HUMAN | - | judge whether the measured 5 cm dip shows; known part duplicates ISSUE 26-10-19-02 (a)
P-REN-01 | KEEP-HUMAN | - | body-model look; live suit_model switch sub-bullet already covered (config_menu_test.cc NamedLiveFieldsOfMixedDomainsAreLive lists suit_model)
P-REN-02 | KEEP-HUMAN | - | REWRITE bullet 1: "no pack" (mesh now has the spine ridge, pack_shell_a_views.sh header) and "DEEP a dark smooth figure" (DEEP plate mail/grey plates, P-REN-05/P-REN-35/P-REN-78); motion + first-person sub-bullets still valid
P-REN-03 | KEEP-HUMAN | - | REWRITE: Helmet sub-bullet obsolete (one generic dome + row of 6/8 optics; heads are per faction now: CORE domes+beard P-REN-82/85, MERC slit P-REN-38/86, DEEP V optics P-REN-44); Known ISSUE 26-10-11-00 closed (file deleted in c204d22)
P-REN-04 | KEEP-HUMAN | - | REWRITE optics sub-bullet: per-suit V-optic counts apply to DEEP only, P-REN-44 checks it; joints sub-bullet still valid
P-REN-05 | KEEP-HUMAN | - | DEEP mail/torso taste; last sub-bullet "with no pack" outdated by the spine ridge; issues cited exist
P-REN-06 | KEEP-HUMAN | - | robot arms look; note CORE arms are striped tentacle tubes now (P-REN-71/P-REN-102), "armour-coloured sleeves" holds for MERC/DEEP only
P-REN-07 | KEEP-HUMAN | - | REWRITE: "housings shade like their part" (housings undrawn, ISSUE 26-11-02-13); contact-patch sub-bullet: fade/widen/gone-at-6 m covered by contact_shadow_test.cc:55,80 and "none in body" is wrong (renderer3d_impl.cpp:1528-1535 draws it for mesh and body, not capsule)
P-REN-08 | KEEP-HUMAN | - | friend/foe and class read at 30-50 m
P-REN-09 | KEEP-HUMAN | - | REWRITE close-up sub-bullet: "back orbs ride the pack's wings and chest housings, foot orbs their housings", "no stalk" (CORE trunks/DEEP antennae/MERC stilts now), closed ISSUE 26-10-24-02, foot-orb layout (heel orbs bare on the boot, presentation.md); rest is flame/feel
P-REN-10 | KEEP-HUMAN | - | ski dish morph/lag feel; static shapes in ski_dish_a_shape_blend.sh, ski_board_*.sh
P-REN-11 | KEEP-HUMAN | - | debris feel; physics bullets (no sinking, no sticking on walls, momentum, blast direction) largely covered by debris_test.cc StepDebrisTest/SpawnDebrisTest
P-REN-12 | KEEP-HUMAN | - | glow taste at 0/100/200 (stills possible with --glow-percent)
P-REN-13 | KEEP-AUTO | b+e | tracer visibility at 50 m: weapons_i_chaingun_m_tracer_side.sh, weapons_k_chaingun_l_far_mark.sh; joiner bullet needs (e) loopback client+server harness
P-REN-14 | KEEP-AUTO | b | step already carries the scene_viewer --predict command; beam look on a crossing bot stays human
P-REN-15 | KEEP-HUMAN | - | camera feel; wall-lock roll numbers could be (b) via --tilt-percent
P-REN-16 | KEEP-AUTO | b | 2D capsule + boxes, compass presence: scene_viewer --backend 2D
P-REN-17 | KEEP-HUMAN | - | REWRITE: "vertical yellow line" for the 2D boundary is purple now (world/play_bounds.hpp:41-44 default purple; P-REN-34)
P-REN-18 | KEEP-HUMAN | - | port framing taste; "third_2_enabled off: C skips port 2" covered by shell/cameras_test.cc:150 ToggleViewCyclesFirstThroughEnabledPortsBackToFirst
P-REN-19 | KEEP-AUTO | e | frame-time capture on a GPU box; overlaps P-PERF-09 (mesh vs body measured), only the capsule baseline is extra
P-REN-20 | KEEP-AUTO | b | map_b_skatepark_canyon_rim.sh/outline_a_maps.sh; entrance colours match gen_skatepark.py
P-REN-21 | DROP-OBSOLETE | - | pack wings gone: 02190f6 "pack ridge cut landed"; pack_shell_a_views.sh header "no shoulder wing"; Known ISSUE 26-10-24-02 closed
P-REN-22 | DROP-OBSOLETE | - | "every orb that lit on the previous build" = wing-era pack; bracket undrawn (ISSUE 26-11-02-13); flame checks live on in P-REN-124/129/131
P-REN-23 | DROP-SUPERSEDED | - | P-REN-59 (switch through every slot, tubes vs ridge/torso) and P-ARM-58; its knowns are issues 26-10-20-03/04/05, which rest on undrawn bracket code (26-11-02-13)
P-REN-24 | KEEP-HUMAN | - | REWRITE: "each heel orb sits low at the heel on a stilt or trunk from the shin" (heel orbs are bare on the boot with no trunk, presentation.md; P-REN-118); in-game flame sub-bullet superseded by P-REN-120; boot bulk read stays
P-REN-25 | KEEP-AUTO | b | armor_shins_a_views.sh, deep_plates_b_lineup.sh; boot-flame bit in game
P-REN-26 | KEEP-AUTO | b | scene viewer commands in the step + deep_plates_d_first_person.sh; arms-in-motion stays human
P-REN-27 | KEEP-AUTO | b | scene viewer commands + deep_plates_c_medium_motion.sh; running/flame bits human
P-REN-28 | KEEP-AUTO | b | self_view_a_levels.sh, --self-view; each level's part list is objective
P-REN-29 | KEEP-AUTO | b | self_view_a_levels.sh; REWRITE "capsule: ... shadow present" is wrong (no contact shadow for capsule, renderer3d_impl.cpp:1534)
P-REN-30 | KEEP-HUMAN | - | only "no hitch" left; "menu marks field live" covered by config_menu_test.cc NamedLiveFieldsOfMixedDomainsAreLive (self_view); candidate to fold into P-REN-28
P-REN-31 | KEEP-HUMAN | - | look/bounce judgments; blink schedule covered by rubber_patch_visual_test.cc:60-87 RubberPatchBlinkTest
P-REN-32 | KEEP-AUTO | b | wall/pillar painting is objective: rubber_a_patch.sh with --rubber-patch at a corner
P-REN-33 | DROP-COVERED | - | rubber_patch_visual_test.cc:228-267 RubberPatchSliceCircleTest (cut circle; "ARadiusOrMoreOffThePlaneMisses"), renderer_test.cc:949 (2D slice coordinate), RubberPatchBlinkTest (blink, gone at lifetime)
P-REN-34 | KEEP-AUTO | b | purple grid: scene viewer near bounds; REWRITE flag-patch half superseded by P-REN-145 (same Wrong/Over text)
P-REN-35 | KEEP-HUMAN | - | faction skin taste, shimmer in motion
P-REN-36 | DROP-SUPERSEDED | - | CORE eyes at 1.5/5/20 m in P-REN-45, seated domes in P-REN-82, chin when looking down in P-REN-85; "smooth dark head" outdated (CORE slate blue, P-REN-78)
P-REN-37 | KEEP-AUTO | b | gun-through-dome at aim is objective (or a clearance test); also-check cites closed ISSUE 26-11-01-08 (353d1ab), drop that clause
P-REN-38 | KEEP-HUMAN | - | MERC helmet read at 5/30 m
P-REN-39 | KEEP-HUMAN | - | ear stump vs idle heavy weapon (b-able); also-check bullets are perception
P-REN-86 | KEEP-HUMAN | - | MERC head taste ("Judge" items), stills via fidelity_sheet.sh
P-REN-40 | DROP-SUPERSEDED | - | P-REN-53 (CORE every suit, same jets, nozzle swing, flame from trunk end) + P-REN-105/106 (trunk into nozzle, thickness)
P-REN-52 | KEEP-HUMAN | - | REWRITE: "foot trunks from the lower shin" (heel orbs have no trunk, presentation.md; P-REN-118)
P-REN-53 | KEEP-HUMAN | - | trunk motion while jetting
P-REN-54 | KEEP-HUMAN | - | judge lower-back rings, ISSUE 26-11-02-11 (a)
P-REN-55 | KEEP-HUMAN | - | REWRITE: "every orb on a straight thin stilt" excludes the heel orbs now (bare, no stilt)
P-REN-56 | DROP-OBSOLETE | - | "the pack ends at the lowest stow and nothing is below it" contradicted: ridge now falls below the stow floor into a foot where main trunks root (presentation.md "below the stow floor it widens"; P-REN-123/124/132)
P-REN-57 | DROP-SUPERSEDED | - | "flames/tubes as before" relative to the ridge cut; P-REN-59 (switch, tubes) and P-REN-124/131 (jets per direction) check it on the current back
P-REN-123 | KEEP-HUMAN | - | ridge fall taste; stills b-able
P-REN-59 | KEEP-HUMAN | - | tube motion unphotographed; settles ISSUE 26-10-19-02 (decision input)
P-REN-60 | KEEP-AUTO | b | pack_shell_a_views.sh "Correct" comment states the MERC panel/tube check
P-REN-62 | KEEP-HUMAN | - | step says the viewer misreads the stack, judge in game
P-REN-63 | KEEP-AUTO | b | flag_a_stand_third_person.sh, flag_b_carried_first_person.sh, flag_d_faction_lineup.sh
P-REN-64 | KEEP-AUTO | b | heavy faces: fidelity_sheet.sh / mannequin_b_heads.sh
P-REN-65 | DROP-SUPERSEDED | - | P-REN-72 bullet 1 (skatepark lower floor under each canyon rim and entrance, ceiling ends in a clean line), newer
P-REN-66 | KEEP-AUTO | d | agent_cull_test.cc AgentDrawReachTest only bounds lance and flame; extend to every attachment; merge with P-REN-70 (flag/debris/own body are its extra)
P-REN-67 | KEEP-AUTO | d | stars per map is manifest data (skybox "stars"); a map-manifest test or sky_a_sun.sh
P-REN-68 | KEEP-HUMAN | - | DECISION (sun size, diameter_deg 1.5?); REWRITE bullet 3: katabatic_t2 has a moon disc now (katabatic_t2.json diameter_deg 1.06; P-REN-112)
P-REN-69 | KEEP-AUTO | b | map_c_rabbit_hole.sh, map_d_testbed_ceiling.sh; overlaps P-REN-72, merge
P-REN-70 | KEEP-AUTO | d+b | reach vs attachments (buckler dome, lance, rope, shadow) unit-checkable in agent_cull_test; scene viewer camera at frame edge
P-REN-71 | KEEP-HUMAN | - | LOD popping/shimmer perception
P-REN-74 | KEEP-HUMAN | - | first person in rock; ties to PLAN-view-through-geometry; eye-clear rule could get a (d) sweep
P-REN-72 | KEEP-AUTO | b | map_a/b/c/d/f scripts per spot; strafing shimmer human
P-REN-73 | KEEP-HUMAN | - | ski lens on upper floors in motion
P-REN-78 | KEEP-HUMAN | - | exposure taste
P-REN-79 | KEEP-AUTO | b | fourteen pictures per suit, clay has no pattern: run fidelity_sheet.sh and count/inspect
P-REN-80 | KEEP-HUMAN | - | DECISION: Decide ISSUE 26-11-14-17 (a) (flameless reversal)
P-REN-81 | DROP-COVERED | - | terrain_chunk_cull_test.cc:160 NoChunkWithAVisibleVertexIsOutside (no chunk with a visible vertex is culled), :181 default frustum keeps all
P-REN-76 | KEEP-HUMAN | - | camera vs walls; input for ISSUE 26-09-13-00
P-REN-77 | KEEP-AUTO | e | NVIDIA/Windows GPU runner; AMD part human
P-REN-75 | KEEP-AUTO | b | map_g_testbed_paints.sh
P-REN-41 | DROP-SUPERSEDED | - | orphan "same as [P-REN-40] as DEEP"; P-REN-54 repeats the jet check on DEEP antennae, P-REN-105 the DEEP bell joint
P-REN-42 | DROP-SUPERSEDED | - | orphan "same in FFA (MERC): orbs unchanged"; P-REN-55 (MERC stilts standing and jetting)
P-REN-43 | KEEP-AUTO | d | flame origin/direction per faction is pose math: unit test over factions (note MERC orbs slide, P-REN-130)
P-REN-44 | KEEP-AUTO | b | DEEP optics at 1.2/5 m: mannequin_b_heads.sh / faction_b_heads.sh
P-REN-45 | KEEP-HUMAN | - | DECISION: keep wide CORE eye set or move in
P-REN-82 | KEEP-AUTO | b | fidelity_sheet.sh core; art-critic judge items
P-REN-84 | KEEP-HUMAN | - | round outlines in game; 16-heavy frame rate needs (e) GPU capture
P-REN-83 | DROP-COVERED | - | config_menu_test.cc:509 MeshQualityNeedsARelaunch (no live tag), game_config_test.cc:3777-3813 (parse + save round trip); ultra look kept in P-REN-84's ultra bullet
P-REN-124 | KEEP-HUMAN | - | trunk roots while jetting; judge items
P-REN-126 | KEEP-HUMAN | - | anvil vs arms through draws and full pitch
P-REN-127 | KEEP-AUTO | b | step gives the scene viewer --structure line
P-REN-128 | KEEP-HUMAN | - | roots through jets, pitch, switches
P-REN-125 | KEEP-HUMAN | - | MERC fall; flames never photographed
P-REN-88 | KEEP-HUMAN | - | close-up roundness + iGPU timing (e) frame-time capture
P-REN-90 | KEEP-HUMAN | - | structure roundness + iGPU timing (e)
P-REN-91 | KEEP-AUTO | b | deep_plates_h_mail_hip_shoulder.sh (+ --ego-team 1)
P-REN-95 | KEEP-HUMAN | - | judge medium flare (decision) and in-game motion
P-REN-96 | KEEP-HUMAN | - | heavy root bundle in game
P-REN-97 | DROP-SUPERSEDED | - | P-REN-99 (DEEP medium tasset, mains' flames pass behind it, flame through plate is Wrong) + P-REN-129 (mains through a lean); its Correct/Wrong/Known bullets are misplaced under P-REN-100 (lines 933-935, blame 168ee72)
P-REN-98 | DROP-OBSOLETE | - | "heavy two per foot along the boot's outer edge, ahead of the ankle; nothing behind the heel; trunks from the shin" vs presentation.md "heel orbs are bare orbs ... at the boot's back-bottom heel corners ... with no trunk"; P-REN-118
P-REN-99 | KEEP-HUMAN | - | in-game flame vs tasset
P-REN-100 | DROP-OBSOLETE | - | buckler lens replaced: 2b717d3 "the buckler is a half dome again, with a projector bubble on the fist"; 5de0a60 "dead buckler emitter path"; P-REN-117 makes the fist bubble Correct (P-REN-100 calls it Wrong). Delete lines 928-935 (933-935 are P-REN-97's)
P-REN-101 | KEEP-HUMAN | - | judge ISSUE 26-11-18-06
P-REN-92 | KEEP-AUTO | b | arm_pad_a_roots.sh
P-REN-93 | KEEP-HUMAN | - | seat form in motion, report
P-ARM-53 | KEEP-HUMAN | - | arm pose continuity; item 4 (round leaves from hand) could be (a) scene_trace
P-ARM-54 | KEEP-HUMAN | - | throw in view; item 4 (landing spots within a hand) (a) scene_trace numeric
P-ARM-57 | KEEP-HUMAN | - | DECISION: should the arm return as fast as it lifts
P-ARM-56 | KEEP-HUMAN | - | interrupted switch at 25 %
P-ARM-55 | KEEP-AUTO | b | tubes_b_hand_back.sh
P-REN-89 | KEEP-HUMAN | - | note medium/heavy boots are carved surface-nets solids now (presentation.md, P-REN-119); "round heel" holds for the light loft boot
P-REN-94 | KEEP-HUMAN | - | same note as P-REN-89 (flat end caps = light loft boot)
P-REN-85 | KEEP-HUMAN | - | beard; judge ISSUE 26-11-15-02
P-REN-46 | KEEP-HUMAN | - | DECISION ISSUE 26-11-02-08 (i); REWRITE "...boots and chin": no milky dome on the CORE chin any more (P-REN-64)
P-REN-47 | KEEP-HUMAN | - | CORE boot skin
P-REN-48 | KEEP-HUMAN | - | DECISION (line on rim vs seam) + motion
P-REN-49 | KEEP-HUMAN | - | DECISION chevron vs open book (26-11-02-15 (b))
P-REN-50 | KEEP-HUMAN | - | DECISION posts only from behind (26-10-21-19 (f))
P-REN-51 | KEEP-HUMAN | - | DECISION fix or accept (26-11-02-15 (a))
P-ARM-58 | KEEP-AUTO | b | fast switch sequence is scriptable (--do switch:..@t); measureSwitchParts already measures the overlap
P-ARM-59 | KEEP-HUMAN | - | reach speed during fast turns/switches
P-ARM-60 | KEEP-HUMAN | - | steep look-down; say whether ISSUE 26-11-18-05 (a) shows
P-ARM-80 | KEEP-HUMAN | - | elbow judge items; stills exist
P-ARM-81 | KEEP-AUTO | b | step gives arm_layout_a_hang.sh + tubes_a_switch.sh --arm-item weapon
P-ARM-82 | KEEP-HUMAN | - | judge ISSUE 26-12-01-08 (fork reads as outline?)
P-ARM-84 | KEEP-AUTO | b | melee during switch is a timed --do sequence
P-ARM-85 | KEEP-HUMAN | - | leg swing feel; "say whether skydiver pose reads right" decision
P-REN-102 | KEEP-HUMAN | - | tube arm bands; F3 render.agents vs P-PERF-12 needs (e)
P-REN-104 | KEEP-HUMAN | - | shoulder flames while leaning, unphotographed
P-REN-105 | KEEP-AUTO | b | thruster_a/b/d/e_*.sh trunk-to-bell joins
P-REN-106 | KEEP-HUMAN | - | judge tucked vs touching
P-REN-107 | KEEP-HUMAN | - | trail look at range, judge ISSUE 26-11-18-12; render.jet_trails share (e)
P-REN-108 | KEEP-HUMAN | - | local-light judge; local_lights_a_world.sh for stills
P-REN-109 | KEEP-HUMAN | - | thruster light judge (raise k_thruster_light_intensity?)
P-REN-111 | KEEP-AUTO | b | scene_light_a_maps.sh, sky_a_sun.sh (bright side faces disc, drop bright)
P-REN-112 | KEEP-AUTO | b | scene_light_a_maps.sh per map; judge items human
P-REN-113 | KEEP-AUTO | b | scene_light_b_entities.sh (named in step)
P-REN-114 | KEEP-HUMAN | - | DECISION star level 0.4 on arx
P-REN-115 | KEEP-AUTO | b | shadow direction/edge per map is objective in stills
P-REN-116 | KEEP-AUTO | b | shadow length vs tan(elevation), attached at foot
P-REN-117 | KEEP-AUTO | b | another agent's buckler: buckler_a_pose.sh, buckler_b_dome.sh, buckler_c_block_flash.sh (--agent); else (e) two-client harness
P-REN-118 | KEEP-HUMAN | - | REWRITE: "Expected until the firing field is narrowed: a flame toward the toe passes through the boot" is outdated (k_heel_fire_cone 55 deg, thruster_firing_test.cc:675-715; P-REN-120)
P-REN-119 | KEEP-HUMAN | - | carved heels in stride
P-REN-120 | KEEP-AUTO | d | cone logic covered (thruster_firing_test.cc:675-715 ThrusterForbiddenHeelTest; boot_form_test.cc:374-419 HeelConeCarveTest); only the slow-sweep flicker is left: add a sweep test
P-REN-121 | KEEP-HUMAN | - | kill-cam zoom-out grid fade; map-select veil (b)
P-REN-122 | KEEP-AUTO | b | items 3-4 (map-select dots, field outline width) via ui_d_map_select.sh; zoom-out brightness human
P-REN-129 | KEEP-AUTO | d | upper mains lit through a forward lean = firing-state sweep over exhaust direction (thruster firing tests)
P-REN-130 | KEEP-HUMAN | - | slid orbs in motion; judge cut-out
P-REN-131 | KEEP-AUTO | d | which orbs fire for forward-down / back-up exhaust is thrusterForbidden logic
P-REN-132 | KEEP-HUMAN | - | spine foot art
P-REN-133 | KEEP-HUMAN | - | heavy bends; taste item
P-REN-134 | KEEP-AUTO | b | outline_a_maps.sh (named in step)
P-REN-135 | KEEP-HUMAN | - | judge pod vs arm pad in projection

---

## Triage of PLAYTEST.md sections HUD (lines 1083-1314, incl. P-REN-136..148) and PERF (lines 2870-3165, incl. P-MAP-26..83)
## ID | verdict | route (KEEP-AUTO) | evidence / reason
## Routes: (a) scene_trace  (b) scene_viewer + art-critic  (c) scene_replay/route_replay/bench  (d) unit/smoke test  (e) new capability:
##   E1 headless client+server loopback harness with scripted input and UI-state assertions
##   E2 input injection into the real ImGui frame (clicks, held keys, text fields, combos)
##   E3 scene_viewer staging gaps (match summary screen, hit marker, map-change panel, ffa score/flag column, spot pings, role tags in score rows, mid-run backend swap)
##   E4 headless-browser/JS test harness for the config page and map editor (maps/tools/editor/*.js has no tests)
##   E5 GPU frame-time capture on the target and iGPU boxes with a regression threshold (live --profile-out run)
##   E6 Windows CI runner
##   E7 CI job with perf/valgrind running tools/profile.sh and checking the reports
##   E8 scene_viewer A/B render with culling disabled + image diff at screen edges
## Global setup fact: /force map only reaches listed maps; ubdev_rolling_hills, ubdev_testbed, ubdev_tilt_park, ubdev_carve_slope, ubdev_pipe_park, ubd_tutorial are internal (maps/internal_maps.txt; server/chat_commands_test.cc:1567 ForceMapCannotReachAnInternalMap) -> use /dev_test_map.
## Global key fact: F8 (spectate) and F1-F5 team keys were removed in 8534e1b (2026-11-22); spectate/team are funnel digits (8, 1-4). N = match summary, L/F2 = loadout screen.

P-REN-136 | KEEP-AUTO | (b) | stills exist (thruster_preaim_a.sh); bullets 1-3,5 frame sequences; "Judge heavy waist flames as beam" is a DECISION -> human
P-REN-137 | KEEP-AUTO | (e) E1 | crash/black world/stale trails/stdout "renderer rebuild ... failed" (app/main.cpp:1626) objective; setup `/force map ubdev_rolling_hills` refused (internal) -> /dev_test_map
P-REN-138 | KEEP-HUMAN | - | stills already taken; residual is clutter judgment (DECISION) and moving view
P-REN-139 | KEEP-AUTO | (b) | (a)-(e) are fixed-camera screenshots (cutaway_test/cutaway_smoke_test cover logic); the three "also judge" items are DECISIONS
P-REN-140 | KEEP-HUMAN | - | art taste on skin; stills exist; known issues 26-12-01-01..04 open; motion unphotographed
P-REN-141 | KEEP-HUMAN | - | art taste; "say whether medium chevrons too squat" = DECISION; issue 26-12-01-05 open
P-REN-142 | KEEP-HUMAN | - | art taste; explicitly decides fourth-stripe follow-up in ISSUE 26-12-05-05 (DECISION)
P-REN-143 | KEEP-HUMAN | - | art taste; stills exist; arms in motion unphotographed
P-REN-146 | DROP-COVERED | - | step has no Correct/Wrong since creation (241c2d8); behaviour (beam from fire origin live and ended) asserted in src/unbound/overview/beams_test.cc:96,:114; setup map refused (internal)
P-REN-145 | KEEP-AUTO | (b) | hue at near/far distance, no halo: flag_a_stand_third_person.sh style shots; replay path is .replay.ubd but local file is .ubreplay (rename d94c885)
P-REN-144 | KEEP-AUTO | (c) | capture frames at 25 % judged per frame; "beads texture or noise" is human; known issues 26-12-06-11..13 open
P-REN-147 | KEEP-AUTO | (b) | fixed camera heights series (ground, 50 m, 400 m, 600 m) on raindance_t1/katabatic_t2
P-REN-148 | KEEP-AUTO | (b) | camera placed inside a jetting suit (--camera-at); objective: no floating orbs/trunks
P-HUD-01 | KEEP-AUTO | (b) | hud_a_minimap.sh; bullet `range=200 ... outside is background` contradicts clamp (status/presentation.md:35, minimap_layout_test.cc:714) and is covered by P-HUD-48; "F8 alive" key removed (8534e1b); "Also check" list unspecific
P-HUD-02 | KEEP-AUTO | (b) | bullet 1 covered (render/hud_layout_test.cc:1237, serve/config_server_test.cc:1203); follow/2D gating covered (render/crosshair_gate_test.cc:67,79,85); per-weapon shapes and no-default-rows remain
P-HUD-03 | KEEP-AUTO | (b)+(e) E4 | spectator HUD via --spectator-hud; browser editor part needs E4; "three new elements" is history-relative wording
P-HUD-04 | DROP-COVERED | - | columns: ui/scoreboard_layout_test.cc:224,:238 (CAP/RET only in ctf, SCORE last); weights: world/score_rules_test.cc:16,:25,:55; Tab board in host+client still exercised by P-HUD-46/66
P-HUD-05 | KEEP-AUTO | (b) | line text covered (ui/event_log_test.cc:164,:257,:268,:502,:513); plate padding/width needs staged event-log screenshot
P-HUD-06 | KEEP-AUTO | (b) | FOV wedge fade covered (render/minimap_layout_test.cc:479); colours/markers/bar captions screenshots (color_a_rail_vs_mortar.sh); "dash works at the marker" -> (a)
P-HUD-07 | KEEP-AUTO | (b) | hurt_ring_*.sh, color_c_overcharge.sh; the "Over:" judgments stay human
P-HUD-08 | KEEP-AUTO | (d) | notice text/timing covered (shell/loadout_notice_test.cc:22,:72-94); keypad gating -> shell/routing_test; "Watching (F8)" key removed (8534e1b); placement (b)
P-HUD-09 | KEEP-AUTO | (b) | ui_c_loadout_screen.sh/ui_f_*; card text and deltas covered (app/loadout_panel_model_test.cc:286,:311,:386,:808); "distinguishable without red/green?" answered by P-HUD-64 triangles; browser-vs-native (e) E4
P-HUD-10 | KEEP-AUTO | (e) E2 | combo picks and save/reopen in the loadout screen
P-HUD-11 | KEEP-AUTO | (e) E2 | hold-Esc repeat covered (shell/routing_test.cc:462); combo-list/name-field Esc needs ImGui input
P-HUD-12 | KEEP-AUTO | (d) | one flag toggles both (shell/cameras_test.cc:215); start-hidden state in app; F8 key removed (8534e1b)
P-HUD-13 | KEEP-AUTO | (e) E2 | held-key bullet covered (shell/routing_test.cc:490,:501); "hold F5 while watching: one team request" obsolete (F5 is debug spectate, teams are digits since 8534e1b); panel click-through needs E2
P-HUD-14 | KEEP-AUTO | (e) E1 | debug spectate follow/free fly/freeze on F6; whole-body drawn part (b)
P-HUD-15 | KEEP-AUTO | (e) E1 | online debug spectate, kill-cam exit
P-HUD-16 | KEEP-AUTO | (b) | rect overlap at 1366x768/1280x1024/2560x1080 covered (render/hud_layout_test.cc:2151) and scale (render/ui_scale_test.cc:37-48); rendered-text overflow/off-screen remains
P-HUD-17 | KEEP-AUTO | (e) E2 | click offsets at scale
P-HUD-18 | KEEP-AUTO | (b) | layering screenshots; "enemy nameplate behind announcement lines acceptable?" = DECISION
P-HUD-21 | KEEP-AUTO | (b) | veil timing covered (shell/funnel_test.cc:911, shell/frame_assembly_test.cc:663); grey/outline look in 3D and 2D
P-HUD-22 | KEEP-AUTO | (b) | --debug-panel without --profile-fixture shows start state; restart persistence (d)
P-HUD-23 | KEEP-AUTO | (b) | outline_a_maps.sh; tutorial/skatepark/katabatic_t2 at two sizes
P-HUD-20 | KEEP-AUTO | (b) | --hud with the tiny bar line; keycaps whole
P-HUD-24 | KEEP-AUTO | (b) | --backend 2d --hud default at each size
P-HUD-25 | KEEP-AUTO | (e) E3 | needs a mid-run backend swap in the scene viewer (or E1)
P-HUD-26 | KEEP-HUMAN | - | real mouse/OS cursor in a real window
P-HUD-27 | KEEP-HUMAN | - | scale factors covered (render/ui_scale_test.cc:24-27); residual readability + "4K wants 125 %?" = DECISION; menu row could be (b) --menu config
P-HUD-28 | KEEP-AUTO | (e) E4 | storage covered (serve/first_start_test.cc:515, serve/config_server_test.cc PostSetupDisplaySaves...); option list/preselect is HTML
P-HUD-29 | KEEP-AUTO | (b) | keymap grid screenshots; bullet "keep bind_ski_down = Space" wrong premise: default is empty (configs/default.input.cfg:16) -> "set"
P-HUD-30 | KEEP-AUTO | (e) E3 | open/close/no-reopen/N-toggle covered (shell/match_summary_test.cc:50,:69,:103,:199); layout needs a summary-screen staging; mouse-grab human/E1
P-HUD-31 | DROP-COVERED | - | ui/match_summary_layout_test.cc:93 (ctf columns Role..Spotted,Score), :128 (never "Flag"), :191 (role cell), :460 (no accuracy in ctf), :667/:678 (grab speed unit, m:ss.t)
P-HUD-32 | DROP-COVERED | - | ui/match_summary_layout_test.cc:422/:431 (two cards "SET n"), :447/:454 ("MAP OVER" one table), :388 (winner flagged)
P-HUD-33 | KEEP-AUTO | (e) E1 | "replay not available" tooltip untested (app/match_summary_screen.cpp:227); replay passive covered (shell/match_summary_test.cc:187)
P-HUD-34 | KEEP-AUTO | (e) E1 | third client spectating
P-HUD-35 | KEEP-AUTO | (e) E1 | highlights after rebuild on two machines
P-HUD-37 | KEEP-AUTO | (e) E3 | scene viewer cannot draw the hit marker (step says so)
P-HUD-38 | KEEP-AUTO | (b) | hud_b_layout.sh per suit and map; "gap reads as wasted space" human
P-HUD-39 | KEEP-AUTO | (b) | no-file == shipped covered (configs/shipped_hud_test.cc:51); F3 widget placement via --debug-overlay
P-HUD-40 | KEEP-AUTO | (d) | line formats covered (ui/event_log_test.cc:164,:200,:230,:243,:257,:268,:354,:379,:415,:636,:690); residual: server emits plausible midair distance (game_host_*_test) + long-name note (issue 26-11-11-00)
P-HUD-42 | KEEP-AUTO | (e) E4 | offset-less parse/serialize covered (render/hud_layout_test.cc:3113,:3164); browser drag remains
P-HUD-43 | KEEP-AUTO | (e) E3 | scene viewer cannot stage a map switch (step says so)
P-HUD-44 | KEEP-AUTO | (e) E3 | viewer stages no ffa scores/flag; light team-0 fill judgment tracked by ISSUE 26-10-30-00
P-HUD-45 | KEEP-AUTO | (b) | crosshair states covered (render/crosshair_weapon_test.cc:42-109); residual hurt ring in swing, 2D cursor, config preview (E4)
P-HUD-41 | KEEP-AUTO | (e) E1 | three clients, vote/ready panel; "Spectate (F8)" key removed (8534e1b)
P-HUD-46 | KEEP-AUTO | (e) E3 | viewer score rows carry no role (step says so); E1 for tags after map change/team switch
P-HUD-47 | KEEP-AUTO | (b) | frame logic covered (render/minimap_layout_test.cc:665-791); drop/katabatic_ta/skatepark shots
P-HUD-48 | KEEP-AUTO | (b) | heading-up/clamp logic covered (minimap_layout_test.cc:578,:714,:727); seams while turning; setup `/force map ubdev_rolling_hills` refused
P-HUD-49 | KEEP-AUTO | (b) | hud_a_minimap.sh with bots of each suit; size floor covered (minimap_layout_test.cc:138-209)
P-HUD-50 | KEEP-AUTO | (e) E3 | viewer cannot show pings (status/presentation.md:35); shell/spot_pings_test covers part; setup map refused
P-HUD-51 | KEEP-AUTO | (e) E2 | bullets 1-4 covered (ui/chat_history_test.cc:91,:99,:110; ui/chat_completion_test.cc:132,:154); residual: Tab-with-field-open scoreboard + ImGui wiring
P-HUD-55 | KEEP-HUMAN | - | line 1 now `<version>_<commit>_<os>` (0a0a7a7, app/build_stamp_text_test.cc:20) -> rewrite; map/note strings covered (build_stamp_text_test.cc:30-95), origin covered (render/build_stamp_layout_test.cc:63); residual readability + "note over log acceptable?" DECISION
P-HUD-56 | KEEP-AUTO | (e) E1 | texts covered (shell/loadout_notice_test.cc:28,:38,:46); red colour/placement/server refusal end-to-end remain
P-HUD-53 | DROP-COVERED | - | keys always spelled out and round-trip: render/hud_layout_test.cc:601,:619,:652; shipped line configs/default.hud.cfg:15; in-game zoom/turn is P-HUD-48
P-HUD-54 | DROP-COVERED | - | ui/spectator_camera_test.cc:933 (floor stop), :944 (slide), :955 (wall stop), :968 (wall slide), :979 (ceiling); wired inside the camera step (ui/spectator_camera.cpp:308)
P-HUD-57 | KEEP-AUTO | (b) | vgs_menu.sh pages V, VB, VRWS at two sizes
P-HUD-58 | KEEP-AUTO | (b) | --poll/--voice-menu with team style; config-page colour edit (E4)
P-HUD-59 | DROP-COVERED | - | ui/session_derivations_test.cc:538 (16 bot joins -> one line), :567 (single join keeps the ordinary line)
P-HUD-63 | DROP-COVERED | - | newest last: ui/session_derivations_test.cc:471; wording: ui/event_log_test.cc:257 (own blast "blew themselves up"), :268 (K "k'ed out")
P-HUD-64 | KEEP-AUTO | (b) | cooldown line and delta direction covered (app/loadout_panel_model_test.cc:311,:482-485); triangles drawn -> --menu loadout; "N for the loadout screen" wrong key (L/F2; N = match summary, configs/default.input.cfg:59-60); browser part E4
P-HUD-65 | KEEP-AUTO | (b) | --match-banner staging; advent 04 capture check (c)
P-HUD-66 | KEEP-AUTO | (b) | fit logic covered (ui/scoreboard_layout_test.cc:643,:688); --scoreboard with 32 agents at the three sizes

P-MAP-26 | KEEP-HUMAN | - | "Can you see the gaps / tell which floor" are judgments; closed block covered by maps/ubd_tutorial_source/gen_tutorial_test.py:277; pipe bullet "open quarter sometimes under you" contradicted by P-MAP-60 (gen_tutorial.py:1201-1211, gen_tutorial_test.py:313)
P-MAP-27 | KEEP-AUTO | (a) | groove ride without stop and ski-lock above the floor are speed/contact traces; rim look and 2D cave (accepted) human
P-MAP-28 | KEEP-AUTO | (b) | bullet 1 covered (render/slice_ground_test.cc:98); bowl/house contact and 2D cave ceiling remain
P-MAP-29 | KEEP-AUTO | (b) | sign legibility shots near/far; issue 26-10-27-10 open
P-MAP-30 | KEEP-AUTO | (a) | river ride and crater-wall ride (no teleport) are traces; waterfall judge bullet cites closed issue 26-10-28-01 (deleted 1b162b6)
P-MAP-31 | KEEP-AUTO | (b) | niche at 35 m (gen_tutorial.py NICHE_*)
P-MAP-32 | KEEP-AUTO | (d) | band membership/bot spread testable in rules; "corner towers easy to pick" human
P-MAP-33 | KEEP-AUTO | (d) | bullet 1 covered (tutorial/course_test.cc:173); booth popup via tutorial/director_test
P-MAP-59 | KEEP-AUTO | (c) | reach wall and A per suit with full energy (route_search/route_replay); two Judge items human
P-MAP-60 | KEEP-AUTO | (a) | W+ski ride: no fall before the hole (floor closed: gen_tutorial_test.py:313); judge 9 o'clock opening human
P-MAP-61 | KEEP-AUTO | (a) | exit speed, no stall/bump, no ceiling hit; ramp outline judge (issue 26-11-18-10)
P-MAP-62 | KEEP-AUTO | (b) | border look; skiability of last 50 m (a); judges (ISSUE 26-11-14-18 (h))
P-MAP-63 | KEEP-AUTO | (b) | junction shapes from fixed cameras
P-MAP-64 | DROP-SUPERSEDED | - | "further in than before" one-off; P-MAP-54 checks spheres reachable inside the bounds with a grapple swing
P-MAP-65 | KEEP-AUTO | (d) | same hills/flags per pair is a heightfield/objective comparison; facets look (b); map list misses t1_rollercoaster/t1_scarabrae/t1_stonehenge/t2_scarabrae
P-MAP-66 | DROP-COVERED | - | dist/classic_layout_test.py:28 (zip entries exactly maps/<file>), :48 (packs disjoint from //maps:default); dist/linux_layout_test.py:25,:45 (tarball maps exactly //maps:default under unbound/maps/); discovery world/map_catalog_test.cc; "four t2_ maps" now five
P-MAP-67 | KEEP-AUTO | (c) | floating bases reachable within one jet bar (route_search); step text truncated ("For each of ...: Also on")
P-MAP-68 | DROP-SUPERSEDED | - | no criterion since creation (0ff0cd1, ends "For each of ...:"); T2 bases checked by P-MAP-75, P-MAP-76, P-MAP-80
P-MAP-77 | KEEP-HUMAN | - | comparison against memory of TA
P-MAP-78 | KEEP-AUTO | (e) E5 | frame time vs katabatic_t2; ISSUE 26-11-22-04 open
P-MAP-80 | KEEP-HUMAN | - | comparison against the originals; item 2 (bases identical block for block) automatable (d); item 5 frame rate E5
P-MAP-81 | KEEP-AUTO | (a) | ski the S without jet: no stall (scene_trace/route_replay); gap look human
P-MAP-82 | KEEP-HUMAN | - | flag bases vs the original; tunnel pass-through could be (a)
P-MAP-83 | KEEP-HUMAN | - | shape reading vs the original; known issues 26-11-23-04..07 open
P-MAP-70 | KEEP-HUMAN | - | "the way the original engine repeated it"
P-MAP-71 | KEEP-AUTO | (b) | faces/grid/mirror on tilt_park exhibits
P-MAP-72 | KEEP-AUTO | (a) | gentle vs steep support covered (physics/tilt_collision_test.cc:423,:508,:529); creep, overhang clearance, spawn on ramp remain
P-MAP-73 | KEEP-AUTO | (b) | --backend 2d slice shots of each exhibit
P-MAP-74 | KEEP-AUTO | (e) E4 | bake range error covered (world/map_compile_tilt_test.cc:33); editor UI behaviour needs E4
P-MAP-75 | KEEP-HUMAN | - | mostly judgments (gate reads, pits matter, missing gates matter, blockiness) = DECISIONS; issue 26-11-19-12 open
P-MAP-76 | KEEP-AUTO | (a) | ramp/bridge walk without steps; flicker and clutter judges human
P-MAP-34 | KEEP-AUTO | (b) | ui_g_map_select_skatepark.sh; zone fill on dangerous_crossing_t2
P-MAP-35 | DROP-OBSOLETE | - | Rabbit Hole v1 description (one halfpipe square south, one grey wall north, trench mouths): v2 has four skate squares at the hill corners and floating walls north and south (maps/ubd_rabbit_hole_source/gen_rabbit_hole.py:5-10, :73-77); v2 is checked by P-MAP-54, mouths by P-MAP-58
P-MAP-36 | DROP-OBSOLETE | - | v1 trench side walls ("Wrong: a trench with no walls"); the v2 mouth step P-MAP-58 says the opposite ("Wrong: vertical walls along the approach")
P-MAP-37 | KEEP-AUTO | (b) | rim seams from fixed cameras (skatepark, cave, rabbit_hole)
P-MAP-38 | KEEP-AUTO | (b) | wall/terrain contact shots
P-MAP-39 | DROP-COVERED | - | server/chat_commands_test.cc:1561 (/map needle on internal matches nothing), :1567 (/force map cannot reach internal), :1590 (/dev_test_map reaches it); world/map_catalog_test.cc:135 (listed = all minus internal); host tab from listed (serve/config_server_test.cc:3766); maps/internal_maps.txt lists ubdev_pipe_park
P-MAP-40 | KEEP-HUMAN | - | flag-run timing, reachability feel, canyon-end stub judge (ISSUE 26-11-09-14) = DECISION
P-MAP-41 | KEEP-AUTO | (e) E4 | editor checkbox/save
P-MAP-42 | KEEP-AUTO | (e) E4 | editor stars toggle; file is ubd_rabbit_hole.json, not rabbit_hole.json
P-MAP-43 | KEEP-AUTO | (b) | marker/fill placement shots; "roof-only minimap acceptable?" = DECISION
P-MAP-44 | KEEP-AUTO | (b) | holes/flicker shots + (a) fall-through; setup `/force map tutorial|testbed` refused (internal)
P-MAP-45 | KEEP-AUTO | (b) | crater wall lighting shots
P-MAP-46 | KEEP-AUTO | (a) | mouth sill/no snag (a) + seams (b); `/force map ubd_tutorial` alternative refused
P-MAP-47 | KEEP-AUTO | (a) | apron continuity walk (a) + ceiling band (b)
P-MAP-48 | KEEP-AUTO | (e) E4 | server round trip covered (maps/tools/map_editor_server_test.py:229); JS save path not
P-MAP-49 | KEEP-AUTO | (a) | door/east wall/jet-out are collision traces; z-fighting (b); setup `/force map ubdev_carve_slope` refused
P-MAP-50 | KEEP-AUTO | (e) E4 | editor carve keys
P-MAP-51 | KEEP-AUTO | (a) | floor to wall, no step (a); ground line look (b); `/force map ubd_tutorial` alternative refused
P-MAP-52 | KEEP-AUTO | (a) | belt level to wall (a); slit look (b)
P-MAP-53 | KEEP-AUTO | (a) | reach wall / lock / grenade rolls to wall are numeric traces; setup `/force map ubd_tutorial` refused
P-MAP-54 | KEEP-HUMAN | - | v2 overall read and scale feel; judge (ISSUE 26-11-14-04); individual items (b)
P-MAP-55 | KEEP-HUMAN | - | skiing feel "at least as smooth as before"; frame rate part E5
P-MAP-56 | KEEP-AUTO | (a) | suit fits tunnel mouths, no bump at pipe joins; slits (b)
P-MAP-57 | KEEP-AUTO | (c) | "known ski route still works" = route_replay; look human
P-MAP-58 | KEEP-AUTO | (b) | mouth shape shots; judge (ISSUE 26-11-18-04 (a),(b)) = DECISION
P-PERF-01 | KEEP-AUTO | (b) | window layout via --debug-panel --profile-fixture --debug-tab timing; live cadence (knowledge every 100 ms) needs E5
P-PERF-02 | KEEP-AUTO | (e) E5 | JSON/nesting/warmup logic covered (unbound/profile/capture_json_test.cc:79, thread_profile_test.cc:45,:219); live run + quit after N s needs a GPU/offscreen run
P-PERF-03 | KEEP-AUTO | (e) E5 | client/server bench frame kinds covered (tools/bench/bench_runner_test.cc:263,:292); live replay A/B reproducibility remains
P-PERF-04 | KEEP-AUTO | (e) E7 | symbols/frame pointers in tools/profile.sh perf output
P-PERF-05 | KEEP-AUTO | (e) E7 | callgrind determinism (CPU only)
P-PERF-06 | KEEP-AUTO | (c) | tools/bench/scenarios/skatepark_laser.sh for cost; smoothness/beam lag human; "the old frame drop" history-relative
P-PERF-07 | KEEP-AUTO | (c) | vanish->debris covered (tools/bench/client_frame_work_test.cc:288); bench skatepark_debris.sh; death_debris_a_blast_kill.sh (b); live toggle human
P-PERF-08 | KEEP-AUTO | (e) E5+E6 | fps vs cap/vsync on Linux and Windows
P-PERF-09 | DROP-SUPERSEDED | - | P-PERF-10 measures the same scene (16 CORE heavies, facing vs back-turned, mesh vs body level) with more scopes; its "if not, detail levels are the next plan" was overtaken: render/detail_level.hpp added 7c02443 (2026-11-10)
P-PERF-10 | KEEP-AUTO | (e) E5 | agent cull figures on target + iGPU
P-PERF-11 | KEEP-AUTO | (e) E5 | compare vs fixed pre-tube-skin baseline; fold with P-PERF-10/12 into one current-state measurement
P-PERF-12 | KEEP-AUTO | (e) E5 | needs "a build without instanced entity draws" (pre-531cabf, no toggle exists) -> rewrite as current-state figures; visual sameness (b)
P-PERF-13 | KEEP-HUMAN | - | DECISION: sets the local_lights default (configs/default.graphics.cfg:13 = 32, unmeasured); measurement itself E5
P-PERF-14 | KEEP-AUTO | (e) E8 | culling pop at screen edges (c516c76)
P-PERF-15 | KEEP-HUMAN | - | OS window minimize, CPU monitor, second machine

---

## Triage: FUNNEL, NET, SHELL, AUD, VGS (138 steps; FUNNEL heading also holds P-REP-37..65)
ID | verdict | route | evidence/reason
P-AUD-01 | KEEP-HUMAN | - | placement/pan perception; level-vs-distance part could be (e) audio WAV render
P-AUD-02 | KEEP-HUMAN | - | Doppler feel, tuning k_doppler_exaggeration
P-AUD-03 | KEEP-HUMAN | - | spin sound character; wind-up timing could be (e) WAV
P-AUD-04 | KEEP-HUMAN | - | mix audibility; crackle/dropout part (e) WAV
P-AUD-05 | KEEP-AUTO | e: impairment shim + sound event log | thump at once / pling one RTT later is event timing; "clean onset" human
P-AUD-06 | KEEP-HUMAN | - | severity harshness; "oomph not hit sound" is (d) event kind
P-AUD-07 | KEEP-AUTO | d: session_sounds tests | one tock per bounce, silent when rolling = event count; loudness human
P-AUD-08 | KEEP-HUMAN | - | hum continuity/tuning k_attach_work_reference_mm_s
P-AUD-09 | KEEP-HUMAN | - | flag cues by ear
P-AUD-10 | KEEP-AUTO | e: audio render to WAV under scripted replay playback | silence on pause/jump, no doubled sounds, reversed swells are measurable; "bends" human
P-AUD-11 | KEEP-HUMAN | - | taste ("punchy", speaker type); no chaingun audio change since 10-29
P-AUD-12 | KEEP-HUMAN | - | mix; cue presence (d)
P-AUD-13 | KEEP-AUTO | e: loopback harness | remote swing cue emitted on joiner and in replay
P-AUD-14 | KEEP-AUTO | e: impairment shim | blast cue at visible impact, never doubled
P-AUD-15 | KEEP-AUTO | d: unit test listener pose = death-zoom camera | objective
P-AUD-16 | KEEP-HUMAN | - | taste
P-AUD-17 | KEEP-HUMAN | - | cue kinds/positions are (d) (c9827da tests); "Judge for the developer" bullet = DECISION
P-AUD-18 | KEEP-HUMAN | - | by ear; objective "below and unlike" already tested (803aa1f)
P-AUD-19 | KEEP-AUTO | e: audio WAV render (loops); burst part d | burst regression pinned by SoundDifferTest.PassingThePruneThresholdNeverResoundsWhatIsStillOffered (5f956b3)
P-VGS-07 | KEEP-AUTO | b: vgs_menu.sh | logic covered (voice_menu_test, ShellVoiceRoleTest no R row/role page closes); residual digit row inside box = capper_to/defense shots
P-VGS-08 | KEEP-AUTO | b: vgs_menu.sh | W Ready/Unready + ballots covered (VoiceMenuViewTest, ShellPollTest, poll_panel_test); residual long bind name fits box
P-VGS-09 | KEEP-AUTO | b: vgs_menu.sh (add offense/defense/on-flag pages) | labels logic in VoiceMenuLabelTest; fit at 2 sizes visual
P-VGS-10 | KEEP-HUMAN | - | voice by ear
P-VGS-11 | DROP-COVERED | - | voice_samples_test.cc:199 (pack fills, rest standin), :215 absent->standin, :220 invalid->standin; .gitignore:138-139; voice_pack "(restart)" by config_menu.cpp:60
P-VGS-12 | KEEP-HUMAN | - | needs T2 assets + Windows zip
P-VGS-13 | KEEP-AUTO | b: vgs_timers.sh + d | box layout shots exist; newest-two/replace logic unit
P-NET-01 | KEEP-HUMAN | - | real-link feel
P-NET-02 | KEEP-HUMAN | - | tuning by feel; REWRITE: constants are in session/correction_smoother.hpp:33, not main.cpp
P-NET-03 | KEEP-AUTO | e: impairment shim | shot counts/no doubles objective
P-NET-04 | KEEP-AUTO | e: loopback harness | no stray rounds after map change; cursor/mouselook human
P-NET-05 | KEEP-AUTO | d: game_host loopback | joiner arm in spawned agent
P-NET-06 | KEEP-AUTO | d | chat routing covered by RoutingTest chat tests; team line by backlog tests; fade pace human
P-NET-07 | KEEP-AUTO | d | fold/rejoin rows in game_server_test (AUidReconnectFolds...); embedded QUESTION "does a match stall after a duelist quits?" -> investigate/Decide
P-NET-08 | KEEP-AUTO | d | departed-row logic tested; grey readability human
P-NET-09 | KEEP-AUTO | d | remote_explosion_feed_test.cc:66, visuals_test.cc:127; residual visual
P-NET-10 | KEEP-HUMAN | - | real router
P-NET-11 | KEEP-AUTO | e: loopback harness w/ remote presentation dump | flash/shell/hook flags; visual residual
P-NET-12 | KEEP-AUTO | e: loopback harness | no snap-back on rubber
P-NET-13 | KEEP-HUMAN | - | Internet, two networks
P-NET-14 | KEEP-AUTO | d | RefusesAJoinPastMaxPlayers (game_host_test.cc:3049), messages_test.cc:75, connect_progress_test; layout + --configure query residual
P-NET-15 | KEEP-AUTO | d | KickingAJoinerRefusesItAndAnnouncesItsDeparture; REWRITE command: `/kick <name>` (host bare) per KEYS.md, not `/force <name> kick`
P-NET-16 | KEEP-HUMAN | - | field readability/shift; logic in chat_rate_test
P-NET-17 | DROP-COVERED | - | game_host_test.cc:3624 ATeammateGetsTheTeamLineAfterItsId..., :3633 AnotherTeamNeverGetsTheTeamLine
P-NET-18 | KEEP-HUMAN | - | remote look reading (issue 26-10-29-16 accepted)
P-NET-19 | KEEP-AUTO | e: loopback harness | plume direction from replicated controls
P-NET-20 | KEEP-AUTO | e: loopback harness | kill-cam pose = killer view
P-NET-21 | KEEP-AUTO | e: dedicated + 2 headless clients | repeats 18-20
P-NET-22 | KEEP-AUTO | d: visibility/game_server | relay independent of facing
P-NET-23 | KEEP-HUMAN | - | LAN/Internet browser panel
P-NET-24 | KEEP-AUTO | e: impairment shim soak | "as before" baseline; Wrongs (freeze/baseline loss) measurable
P-NET-25 | KEEP-AUTO | e: impairment shim soak | same
P-NET-26 | KEEP-AUTO | e: loopback harness | remote countdowns monotonic across snapshots
P-NET-27 | KEEP-AUTO | e: impairment shim | lost clicks / snap-back counts
P-NET-28 | KEEP-AUTO | e: impairment shim | residual decode vs base
P-NET-29 | KEEP-AUTO | e: impairment shim (loss) | parts complete, no jumps
P-NET-30 | KEEP-AUTO | e: impairment shim | sag-and-snap numeric; "Also judge... acceptable" = DECISION (26-10-29-16); minimap tick bullet (d)
P-NET-31 | KEEP-AUTO | e: loopback harness | remote flag arc vs host
P-NET-32 | KEEP-AUTO | e: impairment shim + reconnect | loadouts present after reconnect
P-NET-33 | KEEP-AUTO | e: impairment shim | trails reconstructed
P-NET-34 | KEEP-HUMAN | - | own prediction feel at 80 ms (snap counts could be e)
P-NET-35 | KEEP-AUTO | e: dedicated + 2 clients | round_ids_smoke_test partial
P-NET-36 | KEEP-AUTO | e: loopback harness | settled_mine_linger_smoke_test partial
P-NET-37 | KEEP-AUTO | e: loopback harness | beam start = muzzle numeric
P-NET-38 | DROP-COVERED | - | serialization_test.cc:2388 FlagTeamZeroRoundTrips + :2416 TeamZeroFlagSeededFromAMapObjectiveRoundTrips; drop_merc_flag_smoke_test (MERC flag grab)
P-NET-39 | DROP-COVERED | - | game_host_map_switch_test.cc:332 countdown lines, :357 vote passed then countdown w/ mode, :203 newer map replaces, :438 joiner smoke
P-NET-40 | KEEP-AUTO | e: GPU capture memory logger | REWRITE fixture: generated/routes/kata_high.replay.ubd absent (only .ubreplay, refused by replay_codec.cpp:77-88); misfiled (PERF)
P-NET-41 | DROP-COVERED | - | game_host_commands_test.cc:1759,1770,1827,1860 (commands answered, no cooldown advance, uid keeps cooldown through reconnect); chat_rate_test.cc:37 doubling; shell_test.cc:488
P-NET-43 | DROP-COVERED | - | client_session_test WarmupPollTest.ARespawnInWarmupKeepsTheReadyPanel, SmokeAMapChangeInWarmupShowsTheReadyPanelAndNoSwitch (f95ade2); game_host_poll_test.cc:792; also uses non-existent `/kill`
P-NET-44 | KEEP-HUMAN | - | real router
P-NET-45 | KEEP-HUMAN | - | spawn hitch/sky; REWRITE `/kill` -> K (no such chat command)
P-NET-46 | KEEP-AUTO | e: N headless clients vs ./play --serve | buffer log line, no dropped-datagram line
P-NET-47 | DROP-COVERED | - | game_host_commands_test.cc:1276,1297 (vote-call cooldown), :1256 (same ballot/poll gate), :1308 (admin attempts); game_host_test.cc:739 (reserve-only rate limit), :696 (roster no uid)
P-NET-48 | KEEP-AUTO | e: loopback w/ simulated ping | cause pinned by authored_actions_test CheckAuthoredActionsTest.AJumpFromADeployablesTop...
P-NET-49 | KEEP-AUTO | e: two-process serve+client smoke | log format TickLoadLineTest; profile files
P-NET-50 | KEEP-AUTO | d | nearly covered: GameHostVersionTest (game_host_test.cc:3151-3230), ConnectProgressSmokeTest (client_session_test.cc:1139), connect_progress_test.cc:133-173; residual: real cross-build
P-SHELL-01 | DROP-OBSOLETE | - | "Correct: identical to before" the 10-31 shell extraction; routing since reworked (6beff3b Enter, 1bb5477 F1/F2, a1bfde6); per-key behaviour pinned by routing_test.cc (chat :149-230, Escape :367-400, view/F5/F3 :490-572)
P-SHELL-02 | KEEP-AUTO | d | killcam_test.cc classification/gate/skip-delay, RoutingTest.KillCamCameraKeyInteracts; residual: camera restored after
P-SHELL-03 | KEEP-AUTO | d | hot_reload_test; 2D pick
P-SHELL-04 | DROP-SUPERSEDED | - | P-REP-37 (speed/HUD keys) + ReplayStartCameraTest (shell_test.cc:1003 first-person follow) + replay_free_fly_smoke_test (seek, keys once)
P-SHELL-05 | KEEP-HUMAN | - | one-frame flicker perception
P-SHELL-06 | DROP-SUPERSEDED | - | (a) by P-SHELL-07(c)/P-SHELL-09(b) [and its "3 s countdown" in local play is wrong: local_commands.cpp:137 applies at once], (b) by P-SHELL-10(b), (c) by P-SHELL-07(b)
P-SHELL-07 | KEEP-AUTO | e: scene_viewer map-load box staging | (a),(c) duplicate P-SHELL-09(a),(b); keep (b); `/vote skatepark ctf` lacks `map`
P-SHELL-08 | KEEP-HUMAN | - | desktop taskbar icon
P-SHELL-09 | KEEP-AUTO | e: scene_viewer load-box staging + stdout line count | unphotographed
P-SHELL-10 | KEEP-AUTO | e: two-process/CLI smoke (exit codes, [load] lines) | box visual residual
P-SHELL-11 | KEEP-AUTO | b: art-critic on app_icon_preview PNGs | taskbar/Alt+Tab part human
P-SHELL-12 | DROP-COVERED | - | frame_assembly_test NoFollowAnnouncementWhileAModalScreenHasFocus; spectator_camera_test SetFollowViewWhileAwaitingChangesTheRememberedView, NextInTeamTest.ADeadCurrentOnTheTeamWalksOnFromItsOwnId (a1bfde6)
P-REP-37 | KEEP-AUTO | d + b | keys pinned by SpectatorSpeedHudKeysTest (routing_test.cc:687-699), shell_test.cc:347; HUD-hide visual; REWRITE fixture (replay .replay.ubd absent, .ubreplay unreadable on main)
P-REP-38 | DROP-COVERED | - | replay_free_fly_smoke_test.cc:175 (W from follow, C back), :199 (Left seeks), :281 (debug spectate drives body); fly_keys_test.cc:44-109; also fixture unreadable, bullets misplaced after P-REP-40
P-REP-39 | KEEP-HUMAN | - | video; 02 and 04 parts superseded by redo steps P-REP-49/P-REP-52
P-REP-40 | KEEP-HUMAN | - | video; REWRITE "coming soon" -> ad card (7456881, P-REP-48); tagline now "in Unbound" (33a807a)
P-REP-41 | DROP-OBSOLETE | - | "standing (the default)" wrong: series.json 03 gameplay = gameplay_fast.mp4 (96d62fc, 03/GAMEPLAY.md:6); fast lance redone after step (96d62fc 21:52 > step 13:13), checked by P-REP-51
P-REP-42 | DROP-OBSOLETE | - | written 12-07 12:51 before 03 redo: raindance burst now on wall beside door (2adea13, 03/FEATURE.md:27), katabatic disc first then chaingun (09f3ac3), DC dumb fire/heavy POV (295af76); P-REP-51 checks redo
P-REP-43 | KEEP-AUTO | d | replay_info highlights margin vs award (flag_denial tests); hover labels visual
P-REP-47 | KEEP-HUMAN | - | lettering vs approved boards (art-critic possible)
P-REP-46 | KEEP-HUMAN | - | video + Decide (hold/fade ms)
P-REP-48 | KEEP-HUMAN | - | ad card + Decide
P-REP-49 | KEEP-HUMAN | - | video
P-REP-50 | KEEP-AUTO | b | minimap/compass in replay follow; debris landing
P-REP-51 | KEEP-HUMAN | - | video
P-REP-52 | KEEP-HUMAN | - | video + Decide (ROUND OVER)
P-REP-53 | KEEP-AUTO | c: scene_replay | beam at fire tick; fixture runnable only in advent worktree
P-REP-54 | KEEP-HUMAN | - | video
P-REP-58 | KEEP-HUMAN | - | video + Decide
P-REP-57 | KEEP-HUMAN | - | video + Decide
P-REP-44 | KEEP-HUMAN | - | pov bullets superseded by P-REP-54 (dca115b, d433903); series already uses pov (bef206c); only long/arx alternates remain -> Decide
P-REP-45 | KEEP-HUMAN | - | shots (2),(4) and "Wrong: heavy looking away" contradicted by 43c6b49 (heavy looks down valley first), checked by P-REP-52; (1),(3), Decides remain
P-REP-59 | KEEP-AUTO | d | suffix/naming; REWRITE "this build is 2650A" -> 2650B (f086013)
P-REP-60 | DROP-COVERED | - | live_spool_test PublishLiveOrSpooledTest.AKillCamShowsTheLiveChatNotTheRecordedOne; frame_assembly_test AHighlightGetsTheSpectatorHudEvenWithABody
P-REP-61 | KEEP-AUTO | d | session_replay_test ClientReplayKeyLineTest (failure lines); success lines residual
P-REP-62 | KEEP-AUTO | e: scripted UI driver (browser panel) | durations equal; refresh closes preview
P-REP-63 | KEEP-AUTO | e: loopback harness w/ host restart | client recording follows new body
P-REP-64 | KEEP-AUTO | c: scene_replay + replay key-cap test | caps timing objective; capture check b
P-REP-65 | DROP-SUPERSEDED | - | P-REP-68 (whole video 06 via lesson.py: title, n/N panels, grids, summary, fades) and P-REP-70 (title card) confirmed and deleted (bc5de27, 1593bcd); its "in unbound" wording stale (33a807a)
P-FUNNEL-01 | KEEP-AUTO | b | scene_viewer --funnel-stage team --funnel-hover; logic frame_assembly_test.cc:663,674
P-FUNNEL-02 | KEEP-AUTO | b + d | counts logic (ChooseLoadoutRefusesASuitWhoseCap...); brightness overlaps P-FUNNEL-13
P-FUNNEL-03 | KEEP-AUTO | b + d | funnel_test.cc:767 drag facing, :879-936 veil; grey visual
P-FUNNEL-04 | DROP-COVERED | - | funnel_test.cc:1048 MapKeyWithALiveBody...KeepingTheBody, :1084 MapEditPickReservesWithoutARespawn, :1280 live loadout pick no repick; shell_smoke_test.cc:340 reopen closes on pick
P-FUNNEL-05 | DROP-SUPERSEDED | - | P-FUNNEL-17(b)(c) + P-FUNNEL-24(2); also shell_smoke_test.cc:398,456 + funnel_test.cc:1123
P-FUNNEL-06 | DROP-COVERED | - | shell_smoke_test.cc:357-367 (auto_close off: stays after pick, Escape returns); read per frame (funnel.cpp:334); game tab live (config_menu.cpp:62)
P-FUNNEL-07 | KEEP-AUTO | b | logic funnel_test.cc:1833,1893,1917; reopen-stage visual
P-FUNNEL-08 | KEEP-AUTO | e: scripted UI driver | loadout edit -> row label
P-FUNNEL-09 | KEEP-AUTO | b | shell_smoke_test.cc:389; glow visual
P-FUNNEL-10 | KEEP-AUTO | b | --size 1920x1080 --backend 2d
P-FUNNEL-11 | KEEP-AUTO | e: scene_viewer funnel staging (four-team, teamless, full suit, nag, forfeit, long names) | unphotographed
P-FUNNEL-12 | KEEP-AUTO | b | --scoreboard with many agents
P-FUNNEL-13 | KEEP-AUTO | b | brightness levels
P-FUNNEL-14 | KEEP-AUTO | b | ui_c_loadout_screen.sh + loadout stage; unphotographed parts (e)
P-FUNNEL-15 | KEEP-AUTO | e: multi-client loopback | marker identity game_host_test.cc:916-924, funnel_test.cc:686-748
P-FUNNEL-16 | KEEP-AUTO | d | zone serving on ubdev_rolling_hills
P-FUNNEL-17 | KEEP-AUTO | e: loopback harness | client requests shell_smoke_test.cc:398-495; server body swap residual
P-FUNNEL-18 | KEEP-AUTO | e: scene_viewer role-step staging | logic ShellSmokeTest.CtfTeamThenRolePickReachesTheLoadoutStep
P-FUNNEL-19 | KEEP-AUTO | b | ui_g_map_select_skatepark.sh/ui_d; bullets misplaced after P-FUNNEL-23
P-FUNNEL-20 | KEEP-AUTO | d | funnel_test.cc:292-335,1767 cover; REWRITE: local play has no 3 s hold (local_commands.cpp:137)
P-FUNNEL-21 | DROP-COVERED | - | funnel_test.cc:246 ModeChangeCtfToTdmKeepsTeamTwo, :261 TdmToFfaDropsTheTeam, :350 ModeChangeToDuelDropsTheTeam
P-FUNNEL-22 | KEEP-AUTO | b | (8) stale for F1/F2 (now bind_map/bind_loadout_screen, default.input.cfg:58-59); Taste bullet = DECISION
P-FUNNEL-23 | DROP-COVERED | - | F1/F2 are second keys of bind_map/bind_loadout_screen (default.input.cfg:58-59); RoutingTest.KillCamMapKeyGivesMapKeyEvenBeforeDelay, TutorialWithoutTheMapScreen..., TutorialWithTheMapScreenRoutesMapAndLoadoutKeys
P-FUNNEL-24 | DROP-COVERED | - | routing_test.cc:1015 EnterOnSpawnScreenIsTheRespawnKey; funnel_test.cc:992,1012,1101,1123; routing_test PressOnTheFunnelColumnStartsNoMapPickOrPan + funnel_panels_test ColumnBounds...

---

## Triage: MOD, CFG, WIN (PLAYTEST.md lines 1587-1755, 2336-2509, 3166-3184)
ID | verdict | route | evidence / reason
P-NET-42 | KEEP-AUTO | (c) scene_replay: projectile spawn vs drawn-muzzle distance | REWRITE: named replays/*.replay.ubd do not exist (local untracked copies are .ubreplay) and were recorded 12-01/02, before the header carried the game version (71e0248) -> decode refuses ("recorded by a build without a game version", replay/codec_test.cc:181). Needs fresh recordings.
P-MOD-01 | KEEP-HUMAN | - | two machines. REWRITE: "after warmup the round goes live" now needs /ready (ready gate, status/modes.md:7). Last bullet ("held body during intermission acceptable?") is a DECISION.
P-MOD-02 | KEEP-AUTO | (e) client+server loopback harness | REWRITE: "F1-F4" wrong: F1 map, F2 loadout, F3 debug overlay; teams are top-row 1-4 (KEYS.md:47,48,111,121).
P-MOD-03 | KEEP-AUTO | (b) scene_viewer M screen on ubd_slice_valley | layout/circle brightness visual; map contract tested (command_rules_test MapHostsSliceWarsTest).
P-MOD-04 | KEEP-AUTO | (d) game_host loopback slice-wars rounds | front/turret/capture rules objective; slice_wars refusal on testbed in command_rules_test.cc:229-236.
P-MOD-05 | KEEP-AUTO | (d) | capture/own-flag-away rule covered physics/flag_step_test.cc:875,:911; remaining: score_limit end, "captures at once without re-touching".
P-MOD-06 | KEEP-AUTO | (b) HUD score row fit | overtime logic covered game_server_test.cc:4299-4428 (GameServerOvertimeTest); row text fit at 720p/1080p is visual.
P-MOD-07 | KEEP-AUTO | (e) client harness | server side covered (server_clamp_test, game_host_test.cc:1268-1338 slice-view announcements); client camera/key reaction not.
P-MOD-08 | DROP-OBSOLETE | - | bare `/mode` now answers "usage: /mode <mode> [<map>]" (chat_commands.cpp:255), listing moved to `/list modes` with 6 offered modes not nine; `/force mode td` now ambiguous (tdm, ftdm; P-MOD-79(6)); `/force <name> kick` refused (chat_commands_test.cc:812 APlayerNameFirstIsAnUnknownCommand). `/force restart` bullet covered by game_host_commands_test.cc:620 SmokeBotSpawnTeamMoveRestartAndKick (stats zero, teams kept, joiner not refused); `/force mode tdm` flow kept in P-MOD-43.
P-MOD-09 | KEEP-AUTO | (d) | PARTIAL: bullets 2-4 and `/force bot_light kick` use player-first syntax now refused (chat_commands_test.cc:781,:812); "F2 rejoins team 2" wrong (F2 = loadout screen); their behaviour is covered (game_host_commands_test.cc:311,:347,:620; chat_command_rights_test.cc:467; ResolvePlayerTest :257; BotCommandTest :620-:652). Keep bullet 1 (roster across map/mode change) and local-roster-after-respawn.
P-MOD-10 | KEEP-AUTO | (d) tutorial director tests | PARTIAL: main bullet obsolete (pistol -> revolver, steps.hpp:379-380; "3 plain blocks at entrance 1" -> one box per entry) and superseded by P-MOD-14/P-MOD-88; "current pistol tuning" -> P-MOD-88(1). Keep grant-then-switch, 1 s respawn without kill-cam, sanitizeLoadout keep-first.
P-MOD-11 | KEEP-AUTO | (b) 2D boss volley still | question about front-facing fire is answerable from tutorial/boss.hpp:50-77.
P-MOD-12 | KEEP-AUTO | (e) scripted front-end driver | Escape vs dialog key routing.
P-MOD-13 | DROP-SUPERSEDED | - | P-MOD-55 (both /ready, ROUND WON, score, set end, next warmup) + P-MOD-47 (duel 3-2-1 then ROUND 1); its "after warmup the round starts" is obsolete under the ready gate; duel cycle also in match_smoke_test.cc:77.
P-MOD-14 | KEEP-HUMAN | - | whole course play, "read as targets?". REWRITE: "room 1 gives the pistol" -> revolver (steps.hpp:380).
P-MOD-15 | KEEP-HUMAN | - | REWRITE: leg E "orbs 1,2,3" -> one orb (gen_tutorial.py:14, status/modes.md tutorial bullet); leg B disc-jump now lands via the catch tube (P-MOD-88). Developer bullet = tuning.
P-MOD-29 | KEEP-AUTO | (b) scene_viewer --match-banner match_won/match_lost/draw at 2 sizes | ffa winner logic in rules/match_test.
P-MOD-30 | DROP-COVERED | - | game_host_test.cc ~5002 CtfCaptureSmokeEveryJoinerReceivesTheMapSummary asserts fed==1 k_match_summary on the record feed; replay_recording_smoke_test.cc:143 feed -> decodable file.
P-MOD-31 | KEEP-AUTO | (d) loopback lives + (b) "No lives left" panel | text ui/funnel_panels.hpp:216.
P-MOD-49 | KEEP-AUTO | (d) session local_respawn test | slice follows new spot.
P-MOD-32 | KEEP-AUTO | (d) 3-peer loopback duel sets/forfeit/map limit | FORFEIT box visual (b).
P-MOD-33 | KEEP-AUTO | (d) | flag home + arm item at go-live covered game_server_test.cc:6042; arm widget 2 sizes (b); carrier-kill credit.
P-MOD-34 | KEEP-AUTO | (b) funnel " full" greying | server cap covered game_host_test.cc:5507-5569 (GameHostSuitCapTest).
P-MOD-50 | KEEP-AUTO | (d) loopback rejoin at 0 lives | objective.
P-MOD-51 | KEEP-AUTO | (e) client harness | host funnel without body.
P-MOD-52 | KEEP-AUTO | (d) event-log lines + (b) | objective strings.
P-MOD-53 | KEEP-AUTO | (d) | air catch covered flag_catch_smoke_test.cc:67; intercept/self-catch lines not.
P-MOD-54 | KEEP-AUTO | (d) | pass record covered longest_pass_smoke_test.cc:44; self-catch-counts + summary clip (b).
P-MOD-35 | KEEP-AUTO | (b) loadout panel at 2 sizes | heavy cap covered game_host_test.cc:5599-5650.
P-MOD-36 | KEEP-AUTO | (d) | core covered laser_spotting_smoke_test.cc:71; teammate over-correction case missing.
P-MOD-37 | KEEP-AUTO | (e) front-end driver + process-level | quit confirm, window closes, no browser tab.
P-MOD-38 | KEEP-AUTO | (e) front-end driver | completion popup, flag on disk.
P-MOD-39 | KEEP-AUTO | (d) tutorial key-name substitution | default keys in KEYS.md:24,31 match.
P-MOD-40 | KEEP-HUMAN | - | includes "Judge ... acceptable?" = DECISION (silent side-arm loss); booth logic itself (d).
P-MOD-41 | KEEP-HUMAN | - | props unseen by scene_viewer.
P-MOD-42 | KEEP-AUTO | (b) chat panel at 720p/1080p | PARTIAL: "11 private lines" -> 23 (server/chat_commands.hpp:98); "/map lists the maps" -> bare /map is usage, list is /list maps; prefixes and "!!!" covered chat_commands_test.cc:1384,:1395; lines <=48 bytes :1049.
P-MOD-43 | KEEP-AUTO | (e) client harness (screens back to CHOOSE YOUR TEAM) | PARTIAL: `/force <joiner> core|merc|spec|kick` and `/force <bot> deep` are now word-first; "`/mode tdm`, `/kick x`: no effect" wrong for the host (bare words run: game_host_commands_test.cc:1427; /kick is a command). Server effects covered (:311,:347,:620; chat_command_rights_test.cc:484).
P-MOD-44 | KEEP-AUTO | (d) | PARTIAL: `/map` listing -> `/list maps`; list/force refusal/dev_test_map covered (chat_commands_test.cc:1561-1590, game_host_commands_test.cc:747). Keep: session starts on an internal map via map_path.
P-MOD-45 | KEEP-AUTO | (e) process-level fresh config + loopback | default duel on drop, no bots (status/modes.md:6).
P-MOD-46 | DROP-COVERED | - | game_host_commands_test.cc:818 (tally line to both, on/off), :851 (CORE before DEEP), :870 ("ready is only in warmup" private), :892 ("only players on a team ready up"); local_commands_test.cc:615 ("local play starts without ready").
P-MOD-47 | KEEP-AUTO | (b) banners 3/2/1/GO, ROUND 1 at 2 sizes | gate covered game_host_commands_test.cc:941 SmokeBothTeamsReadyUpThroughChat.
P-MOD-48 | DROP-COVERED | - | syntax obsolete (`/vote drop duel`, `/vote <B> spec` -> `/vote map drop duel`, `/vote spec B`); every criterion in GameHostVoteTest game_host_commands_test.cc:1022 (local passes at once), :1042 (call broadcast), :1054 (two no fail at once), :1072/:1121 (silence fails), :1095 (re-cast ballots), :1133 (second call refused), :1166 (map change cancels).
P-MOD-55 | KEEP-AUTO | (d) | host-wins-round covered match_smoke_test.cc:125; set end keeps host on ladder via loopback.
P-MOD-56 | KEEP-HUMAN | - | two machines, respawn feel; logic covered GameHostGoLiveTest game_host_test.cc:6530-6805.
P-MOD-57 | DROP-COVERED | - | bare `/mode` listing now `/list modes`, covered chat_commands_test.cc:320 (every offered mode named, ffa incl.); `/vote map drop ffa` accepted :1154; "arena" absent from code.
P-MOD-58 | KEEP-AUTO | (e) headless browser driver | host tab dropdown + hidden mode kept on save.
P-MOD-59 | DROP-COVERED | - | chat_commands_test.cc:320 (offered list), :437 (roughball/control -> "no mode matches"), :1146 (vote with control refused), :500 (running hidden mode named first, not offered). Its bare `/mode` and `/vote drop control` syntax is obsolete.
P-MOD-60 | KEEP-AUTO | (d) 4-peer loopback shootout | "Not yet expected" line is a note.
P-MOD-61 | KEEP-AUTO | (d) | drain/intermission/spectate objective.
P-MOD-62 | KEEP-AUTO | (b) match_a_shootout_board.sh / match_b_shootout_strip.sh / match_c | + (d) line data.
P-MOD-63 | KEEP-AUTO | (b) match_b_shootout_strip.sh with 32-char names at 2 sizes | objective fit.
P-MOD-64 | KEEP-AUTO | (d) | bodiless losers in intermission.
P-MOD-65 | KEEP-AUTO | (e) client harness (spectator follow camera) | "Not yet there ... say if missed" is a DECISION prompt.
P-MOD-66 | DROP-OBSOLETE | - | plain ffa seeds no MERC flag: status/modes.md flag-presence bullet ("rabbit_hole shows its cavern flag and stand only in flag-scoring modes"); P-MOD-80(4) expects "no cavern flag" in ffa. MERC pickup covered drop_merc_flag_smoke_test.cc:59 under rabbit; re-home the drop/catch/return checks under `/mode rabbit` if wanted.
P-MOD-67 | KEEP-AUTO | (d) rules/match_test (rabbit preset end conditions) | match_test.cc:4765 covers hold+kills to limit.
P-MOD-68 | KEEP-AUTO | (d) | ftdm lives costs (status/modes.md flag scoring).
P-MOD-69 | KEEP-AUTO | (b) Tab board at 2 sizes | + (d) SCORE rule.
P-MOD-71 | KEEP-AUTO | (b)/(d) | STRUCTURE: its bullets sit after P-MOD-88 (lines 1750-1754). Last bullet obsolete (replay versioning now by game version, 71e0248; covered codec_test.cc:181). Column-fit judge tied to open ISSUE 26-10-29-21.
P-MOD-74 | KEEP-AUTO | (d) | chat gates covered local_commands_test.cc:715-786 (tutorialCommandReply); F5 gate in tutorial not covered.
P-MOD-75 | KEEP-AUTO | (d) tutorial director/steps tests | PARTIAL: "Here is a pistol" -> "Here is a revolver" (steps.hpp:380).
P-MOD-76 | KEEP-AUTO | (d) | covered for resetAgent path flag_respawn_drop_smoke_test.cc:58; M-pick path + event line + return timer not.
P-MOD-77 | DROP-COVERED | - | game_host_commands_test.cc:1405 (force needs admin, then runs), :1458 (everyone hears "<name> is admin", /list players number), :1436 (vote restart queues), :1427 (host bare /restart), :274 (kick joiner); chat_command_rights_test.cc:501 (number addresses the player).
P-MOD-78 | DROP-COVERED | - | GameHostMuteTest game_host_commands_test.cc:1584-1708 (announced, muted line reaches nobody + told, voice blocked, unmute, host/bots never muted, muted commands still run, mute/kickban votes); GameHostKickBanTest :1514-1574 (banned uid refused on rejoin); ban_list_test.cc:25-40 (10-min window).
P-MOD-79 | KEEP-AUTO | (d) | mostly covered chat_rule_settings_test.cc (list, next-map storage, bare/vote/force forms, preset names); "applies on next map, ends at 3 kills" not. Bullet 6 is a DECISION (ambiguous /mode td, Tab on /ma).
P-MOD-80 | KEEP-AUTO | (b) stand on drop's sphere apex | pickup under rabbit / none under duel covered drop_merc_flag_smoke_test.cc:59,:90.
P-MOD-81 | KEEP-AUTO | (d) | host as named winner (status/modes.md:7 winner_agent).
P-MOD-82 | DROP-COVERED | - | go_live_mine_smoke_test.cc:126 (mine gone, pouch full), rules/match_test.cc:3199 (ClearDeployables before ResetFlags at go-live), game_server_test.cc:7402 (TDM score 0 after go-live), :5293 (match table empty).
P-MOD-83 | KEEP-AUTO | (d) | TDM spot score covered laser_spotting_smoke_test.cc:127; CTF capper-spot value not.
P-MOD-85 | KEEP-AUTO | (a) scene_trace: deployable placed in flight falls/lands | (c) client smoothness human; judge on open ISSUE 26-11-28-13.
P-MOD-86 | KEEP-AUTO | (d) | mostly covered flag_mode_gate_smoke_test.cc:146-209, chat_commands_test.cc:361-408; roam re-seed missing.
P-MOD-87 | KEEP-AUTO | (d) tutorial popups/greeting | 720p fit needs tutorial staging in scene_viewer.
P-MOD-88 | KEEP-HUMAN | - | difficulty/feel and "reads as a catch wall"; open ISSUE 26-12-06-32 referenced.
P-CFG-01 | KEEP-HUMAN | - | "feel right".
P-CFG-02 | KEEP-AUTO | (b) ui_b_config_menu.sh + (e) browser | fieldShownInMenu tested (config_menu_test); "sections" now tabs (P-CFG-42).
P-CFG-03 | KEEP-AUTO | (e) scripted front-end driver | PARTIAL: bullet 2 obsolete: without active.cfg ./play opens the first-start wizard (first_start_test.cc:112; P-CFG-09); global "Save" -> per-tab save (status/config.md).
P-CFG-04 | KEEP-AUTO | (e) headless browser driver | bullet "Edit on default, Start, Cancel" superseded by P-CFG-58.
P-CFG-05 | KEEP-AUTO | (e) headless browser driver | drag/scroll/selection.
P-CFG-06 | KEEP-AUTO | (e) headless browser driver | loadout tables API covered config_server_test.cc:1365-1870.
P-CFG-07 | KEEP-AUTO | (d) shell controls test (FOV-scaled mouse) | objective ~40 %.
P-CFG-08 | KEEP-AUTO | (b) ui_c_loadout_screen.sh | bind_spawn_now sentence covered game_config_test.cc:1025.
P-CFG-09 | KEEP-AUTO | (e) process-level ./play flags | needed-logic covered first_start_test.cc:108-128.
P-CFG-10 | KEEP-AUTO | (b) HUD at 1280x720 | overlap partly covered first_start_test.cc:504-541.
P-CFG-11 | KEEP-HUMAN | - | "Judge: is 1.5x too big?" = DECISION; font softness.
P-CFG-12 | KEEP-AUTO | (a) scene_trace with simplified binds | bind set covered first_start_test.cc:562.
P-CFG-13 | KEEP-AUTO | (e) process-level + front-end | no extra set covered config_server_test.cc:3203.
P-CFG-14 | KEEP-AUTO | (e) headless browser driver | nameplate switch.
P-CFG-15 | KEEP-AUTO | (d) | default guard covered config_server_test.cc:2826-2841; in-game path.
P-CFG-16 | KEEP-AUTO | (b) model viewer renders judged by art-critic | "Known ... (issue 26-10-19-11)" stale: issue file gone; parser message cases in model_shot_spec_test.
P-CFG-17 | KEEP-AUTO | (e) process-level (defunct child) | "no GPU" message covered app/launch_test.cc:234.
P-CFG-18 | KEEP-AUTO | (e) headless browser driver | range text covered config_server_test.cc:3046.
P-CFG-19 | KEEP-AUTO | (d) loadout tables per chassis | + (b) loadout screen.
P-CFG-20 | DROP-OBSOLETE | - | migration of a pre-split personal set: moved-key warnings and auto-created game/sound/recording files no longer exist (a key in another domain is now an error, game_config.cpp:542; legacy conversion removed 6beff3b, ae2c230; tracked tester set already has nine files). Bullet 3's section order superseded by P-CFG-42 tabs; master_volume live covered config_menu_test.cc:108.
P-CFG-21 | KEEP-AUTO | (e) headless browser driver + screenshots | open ISSUE 26-10-28-03 referenced.
P-CFG-22 | KEEP-HUMAN | - | logo art; "say which, if any, should change" = DECISION.
P-CFG-23 | KEEP-HUMAN | - | icon art judge ("reads as a letter and a button") = DECISION; settings bullets automatable (e).
P-CFG-24 | KEEP-AUTO | (e) headless browser (390 px scroll) | rows covered by info_page_table_test.py; mortar TTK "right for the page?" = DECISION.
P-CFG-25 | KEEP-AUTO | (d) | L default covered default_input_keys_test.cc:56,:112; tutorial text key substitution.
P-CFG-26 | KEEP-AUTO | (e) process-level (children closed) | page markup covered config_server_test.cc:701-739.
P-CFG-27 | KEEP-AUTO | (e) headless browser + process | stale tab refresh.
P-CFG-28 | KEEP-AUTO | (a) scene_trace movement with default binds | bindings covered default_input_keys_test.cc:56.
P-CFG-29 | KEEP-HUMAN | - | OS/browser back-forward interference with a real mouse.
P-CFG-30 | KEEP-AUTO | (e) headless browser driver | interactive chart.
P-CFG-31 | DROP-SUPERSEDED | - | P-CFG-37 arm-picker bullet checks the same lists; its "none" expectation is obsolete (status/config.md: picker offers railgun + small weapons, no "none"; other values show and save as railgun).
P-CFG-32 | KEEP-AUTO | (e) headless browser driver | link targets, SA cells.
P-CFG-33 | KEEP-AUTO | (e) headless browser + screenshot | story cards.
P-CFG-34 | KEEP-AUTO | (e) headless browser driver | marks/suit toggles.
P-CFG-35 | KEEP-AUTO | (e) headless browser driver | static shape covered info_page_shape_test.py:123-253 (nav, home mark, stats order, no table on equipment, about chapters).
P-CFG-36 | KEEP-HUMAN | - | blog content judgement.
P-CFG-37 | KEEP-AUTO | (e) headless browser driver | PARTIAL: map bullet expects `map_path = maps/ubd_cave.map.ubd` and stems "drop, cave"; now bare stem `ubd_cave` (status/config.md; P-CFG-51(1) calls the file form wrong).
P-CFG-38 | KEEP-AUTO | (d) | toggle logic covered shell/controls_test.cc:559 MeleeDeployToggleRaisesLowersAndFollowsASimDrop; sim drops (a).
P-CFG-41 | KEEP-AUTO | (e) scripted front-end driver (ImGui) | PARTIAL: "loadout screen N" -> L (KEYS.md:48; P-CFG-25).
P-CFG-39 | KEEP-AUTO | (e) headless browser + front-end | PARTIAL: bullet 1 obsolete (one-time conversion; "1" now warns and keeps default, game_config_test BoolKeyTest.AnyOtherValueKeepsTheDefaultAndWarns; tracked sets read `true`); death_debris=false at low covered first_start_test.cc:323.
P-CFG-40 | KEEP-AUTO | (e) headless browser driver | static classes covered config_server_test.cc:3848.
P-CFG-42 | KEEP-AUTO | (b) ui_b_config_menu.sh at 2 sizes | restart tags covered config_menu_test.cc:538.
P-CFG-43 | KEEP-AUTO | (b) local_lights_a_world.sh | menu row placement (b).
P-CFG-44 | KEEP-AUTO | (b) | grid distance visual.
P-CFG-45 | KEEP-AUTO | (d) | login covered game_host_commands_test.cc:1326-1350; restart-to-apply via (e).
P-CFG-46 | KEEP-AUTO | (e) headless browser driver | "could you write an element from the dictionary alone?" stays human.
P-CFG-47 | KEEP-AUTO | (e) headless browser driver | veteran flag covered first_start_test.cc:642-675.
P-CFG-48 | KEEP-HUMAN | - | animation smoothness in two browsers; ISSUE 26-12-01-15 open.
P-CFG-49 | KEEP-AUTO | (e) headless browser driver | API covered config_server_test.cc:2633-2759; headless shots already made ad hoc.
P-CFG-50 | KEEP-AUTO | (d) | mostly covered config_server_test.cc:3154-3216 (TutorialLoadoutsSetupTest); --tutorial dialog path (e).
P-CFG-51 | KEEP-AUTO | (d) | stem resolution covered common/file_kinds_test.cc:26, game_config_test.cc:2052; panel + load-failure line (e).
P-CFG-59 | KEEP-AUTO | (e) headless browser + (b) | placement covered config_server_test.cc:372, info_page_shape_test.py:149.
P-CFG-60 | KEEP-AUTO | (e) headless browser driver | answers covered config_server_test.cc:430,:443,:1997,:2008; Connect greying is page JS.
P-CFG-52 | KEEP-AUTO | (d) | window-mode key write / unchanged save (domainSaveAction).
P-CFG-53 | KEEP-AUTO | (d) | "(restart)" covered config_menu_test.cc:538; ping feel human.
P-CFG-54 | KEEP-AUTO | (b) 10/170 deg stills | bounds covered game_config_test.cc:747.
P-CFG-55 | KEEP-AUTO | (d) | P binding covered default_input_keys_test; screenshot file written.
P-CFG-56 | KEEP-AUTO | (e) process-level: start leaves hud file byte-identical | shipped HUD elements covered configs/shipped_hud_test.cc:51,:60.
P-CFG-57 | KEEP-AUTO | (d) | radius_mm in /loadout_tables; canvas (e).
P-CFG-58 | KEEP-AUTO | (e) headless browser driver | start-time per-domain save.
P-WIN-01 | KEEP-HUMAN | - | Windows audio latency.
P-WIN-02 | KEEP-HUMAN | - | Windows perf; "add scale-mail LOD if it hurts" = DECISION.
P-WIN-03 | KEEP-HUMAN | - | Windows keyboard NumLock.
P-WIN-04 | KEEP-HUMAN | - | Edge file://.
P-WIN-05 | KEEP-AUTO | (e) Windows CI runner | build without python3.
P-WIN-06 | KEEP-HUMAN | - | Sticky Keys OS prompt.
P-WIN-07 | KEEP-AUTO | (e) Windows CI runner | no init warning.
P-WIN-08 | KEEP-AUTO | (e) docker packaging CI job | PARTIAL: superseded by P-WIN-11 (two tarballs, floors, ldd, OK) except "./play still starts, bazel-bin untouched".
P-WIN-09 | KEEP-HUMAN | - | fresh desktop VM, cross-OS join.
P-WIN-10 | KEEP-AUTO | (e) Windows CI runner | zip README once.
P-WIN-11 | KEEP-AUTO | (e) docker packaging CI job | output lines objective (tools/package-linux.sh:42-62).
P-WIN-12 | KEEP-AUTO | (e) docker packaging CI job + loopback client | headless server tarball.
P-WIN-13 | KEEP-AUTO | (e) docker packaging CI job | SDL backend lines.
P-WIN-14 | KEEP-HUMAN | - | Wayland desktop, pointer capture.
P-WIN-15 | KEEP-AUTO | (e) Windows CI runner | PARTIAL: expected stamp now `<version>_<8 hex>_win` + `drop_tdm` (app/build_stamp_text.hpp:9-12), not `<8 hex>_win drop_tdm`.
P-WIN-16 | KEEP-HUMAN | - | Windows 11 taskbar; ISSUE 26-11-25-21 open.
P-WIN-17 | KEEP-AUTO | (e) Windows CI runner | Explorer association part human.
P-WIN-18 | KEEP-HUMAN | - | two machines, Windows timing.
