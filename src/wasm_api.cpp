// wasm_api.cpp — a C ABI over the CHCE engine, for the WebAssembly build.
//
// The CLI (src/main.cpp) is a filesystem program: it walks directories, stats
// files and writes outputs. None of that survives a wasm build, and none of it is
// the engine. This file exposes the two calls the engine actually offers —
// compress a buffer, decompress a buffer — so the host (browser, Node, WASI) owns
// the I/O and the engine stays a pure function of its input.
//
// Results come back through one module-owned output buffer: pass the input bytes,
// then read `zt_out_ptr()` / `zt_out_len()`. Copy the result out before the next
// call, because the next call reuses it.
//
// Built only under Emscripten — see docs/WASM.md.
#include <cstddef>
#include <cstdint>
#include <vector>

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#define ZT_EXPORT EMSCRIPTEN_KEEPALIVE
#else
#define ZT_EXPORT
#endif

#include "engine/compressor.hpp"
#include "engine/decompressor.hpp"

namespace {

std::vector<uint8_t> g_out;

}  // namespace

extern "C" {

// Returns 0 (Err::Ok) on success, otherwise the engine's error code.
// `level` mirrors the CLI: 0 = defaults, 1 = -9 (Layer 0 precompression on),
// 2 = --max-ratio (the CM/zpaq candidates: slower, smaller).
ZT_EXPORT int zt_compress(const uint8_t* in, size_t len, int level) {
  if (in == nullptr && len != 0) return -1;
  chce::CompressOptions opt;
  opt.block_size = chce::default_block_size_for(len);
  if (level >= 1) opt.precomp = true;
  if (level >= 2) {
    opt.max_ratio = true;
    opt.cm_stream = true;
  }
  g_out.clear();
  const chce::Err e =
      chce::compress(std::span<const uint8_t>(in, len), g_out, opt, nullptr);
  return static_cast<int>(e);
}

// Returns 0 (Err::Ok) on success. The decoded bytes are checked against every
// per-block SHA-256 and the manifest digest, exactly as the CLI does.
ZT_EXPORT int zt_decompress(const uint8_t* in, size_t len) {
  if (in == nullptr && len != 0) return -1;
  g_out.clear();
  chce::DecompressReport rep;
  const chce::Err e =
      chce::decompress(std::span<const uint8_t>(in, len), g_out, &rep);
  return static_cast<int>(e);
}

ZT_EXPORT const uint8_t* zt_out_ptr() { return g_out.data(); }
ZT_EXPORT size_t zt_out_len() { return g_out.size(); }
ZT_EXPORT void zt_out_release() {
  g_out.clear();
  g_out.shrink_to_fit();
}

// The CHCE magic. Detection is by magic and not by name, in wasm as in the CLI.
ZT_EXPORT int zt_is_stream(const uint8_t* in, size_t len) {
  if (in == nullptr || len < 4) return 0;
  return (in[0] == 'C' && in[1] == 'H' && in[2] == 'C' && in[3] == 'E') ? 1 : 0;
}

ZT_EXPORT int zt_abi_version() { return 1; }

// The engine version, baked in from CMakeLists so the module and the release
// cannot disagree — the same rule the CLI's `version` command follows.
ZT_EXPORT const char* zt_version() {
#ifdef CHCE_VERSION
  return CHCE_VERSION;
#else
  return "unknown";
#endif
}

}  // extern "C"
