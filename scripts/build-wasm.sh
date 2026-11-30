#!/usr/bin/env bash
# build-wasm.sh — build the WebAssembly module from this tree.
#
#   ./scripts/build-wasm.sh                 # both flavours into ./dist-wasm
#   ./scripts/build-wasm.sh --serial-only   # just the one that runs anywhere
#
# Needs cmake, ninja and an Emscripten SDK. If EMSDK is not already in the
# environment this clones and activates emsdk beside the build directory.
#
# Why a script rather than a make target: the toolchain is 1.5 GB and is not
# something a C++ build should fetch by surprise. See docs/WASM.md.
set -euo pipefail

cd "$(dirname "$0")/.."
ROOT="$PWD"
OUT="${OUT:-$ROOT/dist-wasm}"
EMSDK_DIR="${EMSDK_DIR:-$ROOT/.emsdk}"
SERIAL_ONLY=0
[ "${1:-}" = "--serial-only" ] && SERIAL_ONLY=1

# --- toolchain -------------------------------------------------------------
if ! command -v emcc >/dev/null 2>&1; then
  [ -d "$EMSDK_DIR" ] || git clone --depth 1 https://github.com/emscripten-core/emsdk.git "$EMSDK_DIR"
  ( cd "$EMSDK_DIR" && ./emsdk install latest && ./emsdk activate latest )
  # shellcheck disable=SC1091
  source "$EMSDK_DIR/emsdk_env.sh"
fi
echo "emcc: $(emcc --version | head -1)"

mkdir -p "$OUT"

# --- one flavour -----------------------------------------------------------
# $1 = build dir, $2 = output stem, rest = cmake options
build() {
  local dir="$1" stem="$2"; shift 2
  emcmake cmake -S "$ROOT" -B "$dir" -G Ninja -DCMAKE_BUILD_TYPE=Release "$@" >/dev/null
  cmake --build "$dir" -j "$(nproc)" --target ziptastic_wasm
  # Not renamed to .mjs: emscripten's pthread worker resolves the main script by
  # its own filename, so a rename breaks the threaded build's worker path.
  cp "$dir/wasm/ziptastic.js" "$OUT/$stem.js"
  cp "$dir/wasm/ziptastic.wasm" "$OUT/$stem.wasm"
  echo "built $OUT/$stem.wasm ($(stat -c%s "$OUT/$stem.wasm") bytes)"
}

# No -pthread: this flavour must run without SharedArrayBuffer.
build "$ROOT/build-wasm" "ziptastic" -DCHCE_WASM_THREADS=OFF

if [ "$SERIAL_ONLY" -eq 0 ]; then
  build "$ROOT/build-wasm-mt" "ziptastic-mt" \
    -DCMAKE_C_FLAGS="-pthread" -DCMAKE_CXX_FLAGS="-pthread" \
    -DCHCE_WASM_THREADS=ON
fi

# The demo page and the Node CLI live in wasm/ and are copied beside the module.
cp "$ROOT/wasm/demo.html" "$ROOT/wasm/ziptastic-cli.mjs" "$ROOT/wasm/package.json" "$OUT/"
echo "done: $OUT"
