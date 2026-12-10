#!/usr/bin/env node
// fx_rows.mjs: the job demo's FX rows, kept only where the module takes them (GUI-78). build.py generates every row a
// module's manifest declares (<out>/fx-rows-raw.json); this drives each one through the same HORDE_FX the worklet runs,
// at its default, and writes <out>/fx-rows.json with the rows the adapter accepted. A refused row is a control that would
// do nothing in the page, so it is left out and listed (<out>/fx-rows.json `refused`), never drawn dead. A module key
// named `mix` on a slot the host mixes (Weir) becomes the host's mix.
import { homedir } from 'node:os';
import { readFileSync, readdirSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { createRequire } from 'node:module';

const here = dirname(fileURLToPath(import.meta.url)), build = process.argv[2] || process.env.HORDE_DEMO_OUT || join(homedir(), '.cache', 'horde-demo');
const FX = createRequire(import.meta.url)(join(here, 'fx-chain.js'))();
const mods = {};
for (const f of readdirSync(join(build, 'wasm'))) mods[f.replace('.wasm', '')] = new WebAssembly.Module(readFileSync(join(build, 'wasm', f)));
const ENGINE_FACTORY = new Function(readFileSync(join(build, 'sluice-engine.js'), 'utf8') + '\nreturn ENGINE_FACTORY;')();
const raw = JSON.parse(readFileSync(join(build, 'fx-rows-raw.json'), 'utf8'));
const chain = FX.makeChain(mods, ENGINE_FACTORY, 48000, null);
const hostMix = Object.fromEntries(FX.SLOTS.map(s => [s.id, !s.ownMix]));
const moduleValue = r => r.law === 'step' ? r.fx_values[r.default_index] : r.default_x;
const keep = [], refused = [];
for (const r of raw.rows) {
  if (r.fx_host) { keep.push(r); continue; }
  if (chain.set(r.fx_slot, r.fx_key, moduleValue(r))) { keep.push(r); continue; }
  if (r.fx_key === 'mix' && hostMix[r.fx_slot]) { keep.push(Object.assign(r, { fx_host: 'mix' })); continue; }
  refused.push(r.key);
}
const kept = new Set(keep.map(r => r.key));
const groups = raw.groups.map(g => Object.assign({}, g, { keys: g.keys.filter(k => kept.has(k)) }));
writeFileSync(join(build, 'fx-rows.json'), JSON.stringify({ rows: keep, groups, refused }));
console.log(`fx_rows: ${keep.length} rows kept, ${refused.length} refused${refused.length ? ': ' + refused.join(' ') : ''}`);
