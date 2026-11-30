#!/usr/bin/env node
// ziptastic-cli.mjs — the engine, from a shell, with no native binary.
//
//   node ziptastic-cli.mjs c <input> <output.dr> [0|1|2]
//   node ziptastic-cli.mjs d <input.dr> <output>
//   node ziptastic-cli.mjs i <input.dr>
//
// level 0 = engine defaults, 1 = -9 (Layer 0 precompression), 2 = --max-ratio.
import { readFileSync, writeFileSync, statSync } from 'node:fs';
import createZiptastic from './ziptastic.js';

const [cmd, src, dst, lvl] = process.argv.slice(2);
if (!cmd || !src) {
  console.error('usage: c <in> <out> [level] | d <in.dr> <out> | i <in.dr>');
  process.exit(64);
}

const M = await createZiptastic();
const input = new Uint8Array(readFileSync(src));
const p = M._malloc(Math.max(input.length, 1));
M.HEAPU8.set(input, p);

const take = () => {
  const q = M._zt_out_ptr();
  const n = M._zt_out_len();
  return new Uint8Array(M.HEAPU8.subarray(q, q + n));
};

if (cmd === 'c') {
  const t0 = Date.now();
  const rc = M._zt_compress(p, input.length, Number(lvl ?? 0));
  if (rc !== 0) { console.error('compress failed, code ' + rc); process.exit(1); }
  const out = take();
  writeFileSync(dst, out);
  console.log(`${src} ${input.length} -> ${dst} ${out.length} (${(100 * out.length / input.length).toFixed(1)}%) in ${Date.now() - t0} ms`);
} else if (cmd === 'd') {
  if (M._zt_is_stream(p, input.length) !== 1) { console.error('not a CHCE stream (no CHCE magic)'); process.exit(2); }
  const t0 = Date.now();
  const rc = M._zt_decompress(p, input.length);
  if (rc !== 0) { console.error('decompress failed, code ' + rc); process.exit(1); }
  const out = take();
  writeFileSync(dst, out);
  console.log(`${src} ${input.length} -> ${dst} ${out.length} in ${Date.now() - t0} ms`);
} else if (cmd === 'i') {
  if (M._zt_is_stream(p, input.length) !== 1) { console.error('not a CHCE stream'); process.exit(2); }
  const v = M.HEAPU8[p + 4];
  console.log(`CHCE stream, format v${v}, ${input.length} bytes on disk`);
} else {
  console.error('unknown command: ' + cmd);
  process.exit(64);
}
