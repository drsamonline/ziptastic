# WebAssembly

The engine, compiled to `wasm32` with Emscripten. Same encoder, same format v8, byte-exact
round trip — the module is not a reimplementation, it is `chce_core` with a C ABI in front of it.

```bash
./scripts/build-wasm.sh                # both flavours, into dist-wasm/
./scripts/build-wasm.sh --serial-only  # the one that runs anywhere
```

Or, if Emscripten is already active:

```bash
emcmake cmake -S . -B build-wasm -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-wasm --target ziptastic_wasm
```

## Two flavours, and why

| | file | threads | runs on |
|---|---|---|---|
| default | `ziptastic.wasm` | serial | any static host, `file://`-adjacent servers, GitHub Pages |
| optional | `ziptastic-mt.wasm` | pthreads | only where the page is cross-origin isolated |

Threads in a browser mean `SharedArrayBuffer`, which means the page must be served with
`Cross-Origin-Opener-Policy: same-origin` and `Cross-Origin-Embedder-Policy: require-corp`.
GitHub Pages cannot send those headers, so the serial build is the default and the pthread one
is opt-in (`-DCHCE_WASM_THREADS=ON`). **Both produce identical bytes** — the serial build runs
the same workers inline instead of on threads.

## The ABI

```c
int  zt_compress(const uint8_t* in, size_t len, int level);  // 0 default, 1 = -9, 2 = --max-ratio
int  zt_decompress(const uint8_t* in, size_t len);
const uint8_t* zt_out_ptr();   size_t zt_out_len();   void zt_out_release();
int  zt_is_stream(const uint8_t* in, size_t len);            // the CHCE magic
int  zt_abi_version();
const char* zt_version();                                    // "1.5.0"; JS: M.UTF8ToString(M._zt_version())
```

Both calls return `0` on success and the engine's `Err` code otherwise. Output goes through one
module-owned buffer — copy it out before the next call.

```js
import createZiptastic from './ziptastic.js';
const M = await createZiptastic();

const p = M._malloc(input.length);
M.HEAPU8.set(input, p);
if (M._zt_compress(p, input.length, 1) !== 0) throw new Error('compress failed');

const out = new Uint8Array(M.HEAPU8.subarray(M._zt_out_ptr(), M._zt_out_ptr() + M._zt_out_len()));
```

`wasm/demo.html` is a working drag-and-drop page over this API, and `wasm/ziptastic-cli.mjs` is
the same thing from a shell (`node ziptastic-cli.mjs c in out.dr 1`).

The module keeps its `.js` name on purpose: Emscripten's pthread worker resolves the main script
by its own filename, so renaming the file to `.mjs` breaks the threaded build in Node. A
`package.json` with `{"type": "module"}` sits beside it so Node treats it as an ES module.

## Measured

Compressed and decompressed inside the module, single-threaded build, one machine:

| input | bytes in | bytes out | ratio | compress | decompress |
|---|---|---|---|---|---|
| `docs/FINDINGS.md` | 93,232 | 27,516 | 29.5% | 0.3–0.8 s | 30–100 ms |
| `README.md` | 5,428 | 2,567 | 47.3% | 13 ms | 3 ms |
| a ZIP of three markdown files, level 1 | 43,278 | 31,664 | 73.2% | 1.1 s | 0.2 s |
| the same ZIP, level 0 | 43,278 | 43,386 | 100.2% | 0.24 s | 1 ms |

Every row round-trips byte-identically. The ZIP row is the point: at level 0 the container is
opaque, at level 1 the Layer 0 precompressor unpacks the DEFLATE streams and recompresses what
is underneath — in wasm, worth 27%. The stream starts `43 48 43 45 08` (`CHCE`, format 8), so a
native `ziptastic` reads what the browser writes.

## What does not port

- **The CLI.** `src/main.cpp` is a filesystem program — directory walks, split archives,
  `--from-block` resume. The host owns the I/O in wasm.
- **Plugins.** `plugin_host.cpp` is `dlopen`/`LoadLibrary`; a single wasm module has no dynamic
  loading. The engine is unaffected; plugins are an optional extension point.

## Caveats

1. **Speed.** Roughly 2–5× slower than the native binary. The ratio is unaffected.
2. **Memory.** `wasm32` caps at 4 GB; the serial build is capped at 2 GB and the pthread build
   at 4 GB, both with growth on. Feed very large inputs in pieces rather than as one buffer.
3. **Two small source changes were needed, both guarded by `CHCE_WASM_SERIAL` and inert in
   native builds:** the three thread sites in the engine run their worker inline, and preflate's
   task pool does the same. The same file had to swap `std::result_of` for
   `std::invoke_result_t`, because current libc++ has removed the former — that one is not
   guarded, because it is correct for every toolchain this project builds on.
