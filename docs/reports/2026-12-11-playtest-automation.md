Next: D2, O1

# Playtest automation series

Runway: PLAN-RUNWAY-playtest-automation. Pieces in the runway's order, starting with PA-1 (PLAN-playtest-check) and PA-2 (PLAN-scene-trace-expect).

## Decisions

- D1: no runway piece was planned when the series started; the orchestrator drafted PA-1 and PA-2 through two planner subagents in parallel (disjoint files: scripts/check_docs_refs.py vs tools/scene_viewer), each told to set `Status: ready` only when no decision is the developer's.

## Open points

## Plans

## Points of attention
