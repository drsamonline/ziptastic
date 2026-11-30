# Changelog

Every release, and what actually changed. Written from the commits rather than from memory, because
release notes reconstructed at the end of a session are how a project ends up with a version that
claims something it did not ship.

The authority for any number quoted here is [`docs/FINDINGS.md`](docs/FINDINGS.md). This file is the
short version: what changed, and what it cost.

---

## 1.5.0 — 2026-11-30

### Added

- **A WebAssembly build.** The engine compiles to `wasm32` with Emscripten and exposes a C ABI
  (`zt_compress` / `zt_decompress`) over buffers, so a browser or Node host owns the I/O and the
  engine stays a pure function of its input. Round-trips are byte-identical: 93,232 bytes of
  markdown to 27,516 (29.5%) and back; a ZIP of three markdown files to 73.2% at `-9`, where
  level 0 leaves it at 100.2% — the Layer 0 precompressor unpacks the DEFLATE streams inside the
  container in wasm, which is the part worth having. Streams begin `43 48 43 45 08`, so a native
  binary reads what the browser writes.
  **Two flavours.** The default is single-threaded: every thread site runs its worker inline, so
  it needs no `SharedArrayBuffer` and loads on a host that cannot set headers (GitHub Pages).
  `-DCHCE_WASM_THREADS=ON` gives the pthread build, which is faster and needs COOP/COEP. Both
  produce identical bytes.
  **What it cost.** Four thread sites needed a `CHCE_WASM_SERIAL` path, inert in native builds;
  preflate's `support/task_pool.h` needed the same, plus `std::result_of` → `std::invoke_result_t`
  because current libc++ has removed the former. The CLI and the plugin loader do not port and
  are not built: one is a filesystem program, the other is `dlopen`. It is **2–5× slower than
  the native binary**, and the serial build caps at 2 GB. Full notes: [`docs/WASM.md`](docs/WASM.md).

### Not a claim

- The wasm module has been exercised on text, SVG and deflate containers. It has not been run
  against the full corpus in `docs/TEST_CORPUS.md`, and the wasm build does not run `ctest` —
  the suite is a native build. That is the honest scope of the evidence behind the numbers above.

---

## 1.4.5 — 2026-11-18

### Added

- **LZ4 salvage.** An `.lz4` file is now stored as the plaintext it holds, with the frame rebuilt
  on decode by re-encoding and comparing — no parse stored at all. On a text frame produced by the
  same liblz4 this build links: **71,707 bytes against 107,254 with the transform off, +33.1%**,
  byte-exact. The alternative — storing the sequence list — was measured at **+49.7% worse** on the
  same class of file, because our descriptors are three varints per sequence against LZ4's one or
  two bytes.
  **It declines when the producing liblz4 is not the one this build links.** The matcher changed
  between 1.9.4 and 1.10.1, so a frame from the older library is stored unchanged. That is the
  honest scope: the transform's value depends on who wrote the file.
  `--no-lz4` exists because every transform has an off switch.
- **`--no-jpeg` and `--no-gif`.** Every other transform had an off switch and these two did not,
  so their contribution could not be measured and a caller could not exclude them. Found while
  trying to measure what brunsli does inside a PDF — where it turns out to be worth **+23.1%**
  (17,594 vs 22,881 with it off). `test_cli.sh` now asserts that every transform in the chain has
  one.

### Measured, and recorded rather than built

- **zopfli on the PNG fast form: rejected.** 64,905 bytes for the pixel stream in 16.8 s, against a
  65,856-byte *whole* zstd payload in 1.3 s — 13× slower for no size, and dominated by both ends of
  the frontier. 1 → 15 iterations buys 0.5%.
- **The transform table in `FINDINGS.md` §2 ablated as a set**, for the first time: three rows
  produced nothing on a fixture built to match their own description. Two were one cause (base64
  inside a plain `.gz`, which the gate declines correctly); `SQLite` turned out to be worth
  **27.8%** on a large indexed database, four times the figure the table quoted.
- **A four-class PNG corpus**: the −22.9% headline is the *screenshot* case; a photograph is −16%,
  a palette image −18%. The PNG layer fires on all four classes; only the size of its win varies.

## 1.4.4 — 2026-11-18

### Added

- **`--png-fast`.** The PNG transform can compress the image's pixels *inside* the transform
  instead of handing 3.4 MB of them to the block loop, which runs at 131 KB/s. On the 93 KB
  screenshot fixture: **62,618 bytes in 1.3 s**, against 51,822 in 17.6 s for the default and
  86,626 in 0.5 s for `--no-precomp`. That is 7% smaller than 1.4.3 in a fourteenth of its time.
  A choice, not a default: a caller who has not asked for speed still gets the ratio.
  Measured on a four-class corpus (2026-11-18), this form wins only on flat-colour images —
  on a photograph, a palette image and a line drawing the Tier-0 guard keeps the stored form and
  the transform declines, so the numbers above are the screenshot case. `docs/PNG_MEASUREMENT.md`.
- **A PNG inflate ceiling** of 256 MiB. The transform had none while zstd, xz and brotli all cap
  theirs. The cap is absolute rather than proportional because deflate's own maximum expansion is
  ~1032:1, so the 4096x ratio rule the others use can never fire on a PNG — a ratio cap here
  would have been decoration.

### Fixed

- **PNG screenshots compress 22.9% smaller.** The transform always compressed the bytes a PNG
  stores — each row's filter byte and its deltas against the row above — which is the right input
  for *deflate* and the wrong one for a context-mixing model. It now builds both forms and keeps
  the one a 64 KiB trial over the *pixel streams* prefers: **67,217 → 51,822 bytes** on
  `docs/shot.png`, byte-exact, at no time cost. Photographic PNGs are unchanged, because the trial
  keeps the filtered form for them; unfiltering is +49.7% there.
- **`vendor-check` is green again.** HCS synced to `f44ff8d` (15 files, one new gitlink, 333
  upstream build artifacts skipped, nothing deleted). It had been blocked on a real defect in the
  vault: its brunsli glue called a 3-argument `BrunsliEncodeJpeg` while the library it drives
  defines four, so syncing it did not compile. Fixed upstream in HCS#17.

---

## 1.4.3 — 2026-11-17

### Fixed

- **A valid 16-bit PCM WAV killed the process.** `ziptastic -9 any-valid.wav` died with SIGSEGV
  on every file of 256 bytes or more, mono or stereo. Not the transform: `wav_pack()` round-tripped
  every shape the tests covered. The accept/reject trial that decides whether to keep the transform
  ran the whole pipeline with the wav stage still enabled, so it contained itself —
  `base64_pays() → actual_cost() → compress() → wav stage → base64_pays()` — and the stack ran out.
  A truncated WAV never reached the trial, which is why a corpus of malformed samples called the
  engine healthy. The trial now switches off every stage that gates on it, and `trial_reentries()`
  makes a recurrence a test failure rather than a crash. The issue's own 2,044-byte reproducer is
  1,000 bytes now. `FINDINGS.md` §6g.
- **`vendor-check` printed a remedy that cannot run.** `git subtree pull --prefix=vendor/hcs` fails
  with "was never added" — the directory came in as one plain merge commit. The gate now says what
  is true and points at `scripts/vendor-diff.sh`, which counts what a sync consists of.

### Added

- **`scripts/vendor-diff.sh` and `scripts/vendor-sync.sh`.** The first counts a sync (files to
  copy, gitlinks to record, artifacts to skip); the second performs it. Applying the sync is
  currently blocked upstream: HCS `main`'s brunsli calls a 3-argument `BrunsliEncodeJpeg` while its
  own header declares four, so syncing it does not compile. The build caught it; the sync was
  reverted.
- **A Windows release asset.** `ziptastic-<version>-windows-x86_64.exe` with `SHA256SUMS-windows`,
  built and round-tripped on `windows-latest`. The job existed since 2026-11-16 but no tag had been
  pushed since, so the only published release (1.4.2) carried Linux alone. The job also now
  declares `needs: build-and-publish`, because it uploads to a release that the Linux job creates.

---

## 1.4.2 — 2026-11-12

### Fixed

- **The whole-stream CM block wrote the wrong sizes when a Layer 0 transform fired.** The block header
  took `original_size` and `true_size` from the input the user handed over instead of the
  post-transform stream, so with a transform in play the header disagreed with the payload and reading
  the archive failed with *declared size does not match payload*. The LZMA2 fallback next door has
  always written `data.size()`, which is why the bug never showed there. Latent in `--max-ratio` (it
  needs a case where a transform fires *and* the CM block wins, which no corpus produced) and fatal
  in `--cm-auto`, where the gate changes which path wins. 37 suites pass; `--max-ratio` still
  round-trips on every fixture tried.

### Added

- **A release workflow.** `PROJECT_OVERVIEW.md` said tagging "triggers the release workflow"; there was
  none, and 1.4.1's binary was built and uploaded by hand — which is why `heavenzip`'s `bin/` sat
  empty for a week after a release that did happen. A tag now builds, runs the suite, packages
  `ziptastic-<version>-linux-x86_64` with `SHA256SUMS` and publishes it, refusing a tag that
  disagrees with `CMakeLists.txt`. `workflow_dispatch` does the same build and keeps the asset as an
  artifact, publishing nothing.
- **A vendor-currency gate.** `check-vendor.sh` proved the pins materialise; nothing noticed the vault
  moving. `scripts/check-vendor-current.sh` compares `vendor/hcs/SOURCES` with HCS `main` and runs on
  every merge to main, on demand, and weekly on a schedule.
- **`docs/README.md`**, an index marking which of the sixty-odd documents are current, historical or
  superseded, and the Silesia run recorded in `FINDINGS.md` §6a — the first row anyone else can check.

### Changed

- **Scope closed, with the measurements kept as the reason.** Audio other than WAV is out (MP3 and
  FLAC dropped), and PDF is out as a transform target: four measurements, including a forced repack
  chain and the JBIG2 bound, all lost to the Flate already in the file. QLFC closed itself — `libbsc`
  *is* QLFC, and the better post-coder the paper describes already exists here as the CM backend.
  ALP buys 0.9% on the shape it exists for, so there is no float transform.
- **`vendor/hcs` pulled forward** to HCS 1.0.0: `SOURCES` 148 → 183 lines, carrying the licence
  corrections and the submodule-mapping record.
- **CI repaired.** The workflow had a step with no `run:` and a step with two `run:` keys, so GitHub
  rejected it and every push from 9 November ran zero jobs while the commit page showed green ticks.
  The claim-table check and the suite ran for the first time since.

### Not done

- **`--cm-auto` stays unbuilt.** It was implemented, measured from the CLI, and reverted on a
  library-level failure that turned out to be a stale `libchce_core.a` — the depfile trap in
  `BUILD.md`. It needs the CM-wins-with-a-transform fixture that the fix above also wants; marked
  `TODO(audit-2026-11-08)` in the compressor.

---

## 1.4.1 — 2026-11-08

### Fixed

- **The compressor had no inflate cap of its own.** The three container transforms capped inflation
  at a flat 4 GiB and the compressor allocated up to it, while the decompressor has always used a
  relative cap. A 28,971-byte `.zst` inflating to 900 MB took the old build down; it now declines and
  stores the stream opaquely, peaking at ~524 MB instead of asking for 4 GiB. The cap is
  `max(input × 4096, 256 MiB)` in all three — the decoder's policy with a floor, so a 6 KB stream
  inflating to 200 MB (a tar of zeros) still transforms. (`FINDINGS.md` §6c)
- **Base64 offered itself on a binary scanned PDF.** The detector accepted any single run of 32
  alphabet bytes, and a PDF dictionary supplies one; on a 7.4 MB scan that produced `layers 0x10` and
  a wasted trial. It now requires the alphabet to cover at least 1/64 of the file, so a real base64
  file still fires and a 32-byte accident in 7 MB does not.
- **A short encode now reports itself.** `brotli_wrap` and `zstd_wrap` relied on the re-encode
  verifier to notice a stream that never reached FINISH. Both now say so where the cause is known.
- **`expansion_cap` is saturating rather than wrapping.** It multiplies an attacker-supplied
  `true_size`; the old wrap rejected by accident, and now it cannot wrap at all.

### Added

- **A marker convention.** `TODO(name-date): what and why`, documented in `BUILD.md`, and the six
  `catch (...)` blocks that swallow everything are marked with it. There were zero markers in 12,460
  lines before today, which is why the audit found three things a grep should have.

## 1.4.0 — 2026-11-08

### Added

- **A `.zst` transform**, the last of the three opaque containers and the largest gap of them. On a
  542,720-byte tar: a level-3 `.tar.zst` went from 196,091 bytes through the engine to **136,683**
  (−30.3%) and a level-19 one from 167,730 to the same 136,683 (−18.5%), including the **piped**
  framing, which needed the encoder to feed its input in 128 KiB chunks to match a writer's block
  boundaries. Vendors `zstd` (BSD-3-Clause, trimmed, `ZSTD_DISABLE_ASM`). `unit.zstd` in the suite;
  37 suites now.

- **A `.br` transform.** Brotli has no magic number and does not record its quality, so the
  transform decodes, guesses the producing settings from a shortlist of six, and keeps the guess only
  if re-encoding reproduces the stream byte for byte. On a 542,720-byte tar: a quality-11 `.tar.br`
  went from 159,975 bytes through the engine to **136,299** (−14.8%), and a quality-1 one from
  217,005 to the same 136,299 (−37.2%). `unit.brotli` in the suite; 36 suites now.

## 1.3.0 — 2026-11-07

### Added

- **An `.xz` transform.** A `.tar.xz` used to be opaque: the archive came out slightly larger than
  the stream. It is now inflated and the stream is rebuilt from a recipe read out of its own block
  header — dictionary size, integrity type, a preset byte, one `extreme` bit — with nothing of the
  original stored. On a 522,240-byte tar: 156,904 bytes before, **130,449** after, against 130,435
  for the tar itself. Byte-exact, `layers3` reads `0x02`, and it costs one inflate plus one or two
  trial encodes. (`FINDINGS.md` §3h)
- **Nested transforms inside an `.xz`.** The `.xz` stage was not connected to the seven nested gates,
  which still tested for `precomp || gzip`, so a `.tar.xz` holding a CSV or a ZIP was inflated and
  then left alone. Fixed, with a test that fails without the fix.
- **`unknown-transform`.** A stream that uses a Layer 0 bit this build does not know now says so.
  Before, it was `bad-flags` — "invalid header flags" — which reads as corruption in a file that is
  perfectly intact. Confirmed with a 1.2.0 binary against a stream carrying the `.xz` bit. The format
  version stays v8, because the format did not change; the reader's knowledge did. (`FORMAT.md`)

- **The first benchmark row anyone else can check.** Silesia, 211,938,580 bytes: ziptastic `-9` gives
  **43,271,420 (20.42%)** against an `xz -9e` equivalent built from the vendored liblzma at
  **48,456,004 (22.86%)** — 10.7% smaller. `scripts/silesia.sh` regenerates it. (`FINDINGS.md` §6a)

### Measured, not built

- **bzip2**: a `.tar.bz2` costs 9.7% more through the engine than the tar does, and its level is in
  its own header, so the recipe would be one byte — but `libbz2` is not vendored and `.tar.bz2` is
  rarer than `.tar.xz`.
- **zstd and brotli** stay unbuilt: a shortlist must be a (level, framing) pair because a stream
  written to a pipe omits its content size, and `.zst` needs a decoder the tree does not have.

## 1.2.0 — 2026-11-04

**The same archives, less time.** No archive size changed in this release. Format stays **v8**, so
1.1.0 and 1.2.0 read each other's archives.

### Faster

- **The Huffman candidate is gated by a measurement.** It cost 18% of a text run and produced
  byte-identical output there, while winning 0.73% on a seven-symbol file — so it could be neither
  left on nor turned off. A 64 KiB trial now decides, and no archive size changed on six corpora.
  (`FINDINGS.md` §3e)
- **The LZMA2 fallback is gated with a 20% margin.** It cost 43% of a run on a mixed asset tree and
  won nothing there: 6.6 s → 4.1 s on 1.6 MB, no archive change. The margin is 20% because 5%
  skipped exactly the same corpora and saved nothing more — the safety is free. (`§3f`)
- **The base64 gate got a decisive first pass.** Its full trial costs 2.1–2.3× the whole run; a
  64 KiB pass now settles the obvious cases, 1.76 s → 1.08 s, and leaves ties to the expensive pass.
  (`§3g`)
- **Block digests are checked in the decode workers** instead of after the join. Strictly less serial
  work; too small to measure on this machine, which is why it is described that way.

### Measured, and not built

- **Block size swept at last** (64 KiB–16 MiB, four corpora): 4 MiB stays. 4.3–9.3% smaller than
  256 KiB on homogeneous content, within 0.6% of the best everywhere. (`§3d`)
- **An adaptive block size rejected**, with its mechanism measured: removing BWT widens the 0.6% gap
  to 6.7%, so it is not the selector's freedom alone, and the trial would cost a second encode of
  every block. (`§3d`)
- **Phase 4 opened**: a `.tar.zst` costs 22.7% more through the engine than the tar itself; seeing
  inside zstd/brotli/xz is worth −18.5/−14.7/−16.9%. Recipe recovery settled as a shortlist rather
  than a search, then reordered by a ten-stream corpus: xz needs a header read, zstd needs four
  candidates because a pipe changes the frame. (`§3h`)

### Known limits, stated

- **`--parallel` and `-T` are untested.** The development box reports two cores and delivers one
  core of throughput; every thread claim in `FINDINGS.md` was measured there. (`§0`)
- The LZMA2 fallback's guarantee is now conditional on its 20% trial, and `README.md` says so.

### Checks

34/34 suites, 53 CLI assertions, `scripts/regression-corpus.sh` green. Binary:
`ziptastic-1.2.0-linux-x86_64`, glibc 2.17+, SHA-256 in `SHA256SUMS`.

---

## 1.1.0 — 2026-11-04

**Format v8: addressable blocks.** No header field changed; the trailer grew.

### Added

- **A block offset table in the trailer** — one absolute `u64` per block behind a `ZTOX` tail marker,
  so a reader finds the table by arithmetic from the end of the stream instead of walking the blocks.
- **`ziptastic info`** — header, block table, every block's offset, size and mode, verified against
  the manifest before anything is printed.
- **`ziptastic d --block N`** and **`--from-block N`** — one block on its own, and a decode that
  resumes at a block boundary.
- **`decode_blocks` / `decode_blocks_parallel`** in the library, for a caller holding an index rather
  than a stream.
- **Streamed ZIPs are reached.** A ZIP written to a pipe puts its member sizes in a data descriptor,
  and the scan read only local headers, so every member was skipped: 320,424 bytes → **183,286**
  (−42.8%), and the same ZIP inside a tar 321,197 → **183,454** (−44.0%). This had been recorded as
  "a ZIP inside a plain tar is not reached"; the tar was never the obstacle. (`§3b`)
- **A regression corpus** (`scripts/regression-corpus.sh`) that asserts the property each historical
  bug broke, not merely that the round trip works.

### Changed

- **Archive mode is still sequential**, and `--block` on one is a refusal by design. A partial decode
  of a transformed stream is refused too: the inverse chain needs the whole stream.
- **v7 streams are refused** with `bad-version`. 1.0.0 cannot read v8 archives, and this cannot read
  v7 ones.

### Cost

The table is `8 × blocks + 4` bytes: 0.13% of a 225-block archive, and **1.7% of a 687-byte one** —
recorded as a real cost rather than rounded away. (`§3c`)

---

## 1.0.0 — 2026-11-04

First release: format v7, nine encoders per block, eighteen Layer 0 transforms, 32 suites. On a
realistic mixed asset tree, 20–36% smaller than `xz -9e` at 0.3–0.6 MB/s. `FINDINGS.md` §3 has the
table and the rows where it is level with `xz` rather than ahead.
