// Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Dumps the map data unbound's ta_to_source.py reads from Tribes: Ascend levels, through the Tribes_Ascend_Reborn
// importer (tools/ta-import, Apache-2.0): place this file in that importer's src folder and run
//   node --import tsx tools/ta-import/src/ta_dump.ts <TribesGame/CookedPC> <out dir> <level>...
// For each level it writes <level>.heights.f32 (float32 little-endian metres, index j*resX + i) and <level>.ta.json:
// terrain grid and hole vertices, gameplay entities, and every colliding non-sky mesh instance (meshes deduplicated).
// Everything is in the importer's map frame: metres, y up, map x = UE x / 50, map y = UE z / 50, map z = UE y / 50.
import { mkdirSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { importMap, indexCooked, modeFromFile } from './extract.js';

const [cookedArg, outArg, ...levels] = process.argv.slice(2);
const cooked = resolve(cookedArg);
const out = resolve(outArg);
mkdirSync(out, { recursive: true });
const idx = indexCooked(cooked);
const FORCE_FIELD = /forcefield(?!_base)|shielddome|sunstar_shield$|conduit_field|forcebubble/i;
const r3 = (v: number) => Math.round(v * 1000) / 1000;

for (const level of levels) {
  const file = idx.get(level.toLowerCase());
  const mode = modeFromFile(level);
  if (!file || !mode) {
    console.error(`ta_dump: no level ${level} under ${cooked}`);
    process.exitCode = 2;
    continue;
  }
  const map = importMap([file], mode, { cookedDir: cooked, id: level, name: level, theme: 'alpine' });
  const T = map.terrain;
  writeFileSync(join(out, `${level}.heights.f32`), Buffer.from(T.heights.buffer, T.heights.byteOffset, T.heights.byteLength));
  const holes: number[] = [];
  if (T.holes) T.holes.forEach((h, i) => { if (h) holes.push(i); });
  const meshes = map.meshes ?? [];
  const keep = new Map<number, number>();
  const outMeshes: object[] = [];
  const instances: object[] = [];
  for (const inst of map.instances ?? []) {
    const me = meshes[inst.mesh];
    if (!me || !me.collide || me.sky) continue;
    let k = keep.get(inst.mesh);
    if (k === undefined) {
      k = outMeshes.length;
      keep.set(inst.mesh, k);
      outMeshes.push({ name: me.name, hidden: !!me.hidden, force_field: FORCE_FIELD.test(me.name),
        positions: Array.from(me.positions, r3), indices: Array.from(me.indices) });
    }
    instances.push({ mesh: k, m: Array.from(inst.m, (v) => Math.round(v * 1e6) / 1e6) });
  }
  const doc = {
    level,
    terrain: { res_x: T.resX, res_z: T.resZ, cell_x: T.cellX, cell_z: T.cellZ, origin_x: T.originX, origin_z: T.originZ,
      heights: `${level}.heights.f32`, holes },
    entities: map.entities.map((e) => ({ kind: e.kind, team: e.team, x: e.pos.x, y: e.pos.y, z: e.pos.z, yaw: e.yaw })),
    meshes: outMeshes,
    instances,
  };
  writeFileSync(join(out, `${level}.ta.json`), JSON.stringify(doc));
  console.log(`ta_dump ${level}: terrain ${T.resX}x${T.resZ}, holes ${holes.length}, entities ${map.entities.length}, meshes ${outMeshes.length}, instances ${instances.length}`);
}
