# R096 — performance and editor correction

Baseline: `gluey` commit `e29891050c02b0285b3395e41fb35dd470bfa30c` (combined R095). Apply this changed-files overlay at the repository root. No parameter IDs, preset format, intensity calibration or compressor model transfer functions changed. Intentional behavior changes are the learned dynamic focus depth and dormant external bank reset on disconnect. Native VST3 compilation and host CPU/working-set measurements are outstanding.

## DSP and workload

- Retain detector resolution and processing rate. Fuse stereo detector recurrence, reuse coefficients and active-cell lists, skip neutral cells, and use SSE2/AVX (CPU and OS checked) or AArch64 NEON with scalar fallback. No global AVX build requirement. `MB4_DISABLE_AVX` and `MB4_FORCE_SCALAR_DETECTORS` are optional diagnostic definitions.
- Avoid repeated preparation when all Settings fields match exactly. Cache stable gain conversion. Preserve active release tails. Skip disabled saturation and its oversampling, neutral Lift and completed recovery, disabled focus, unneeded glue linking, and inactive spectral routes. An external bank with no connected trigger, or with no non-neutral spectral band, need not run its detector. A fresh connection reinitializes detector history; audible release tails are retained.
- Allocate the effect comparison engine only on explicit audition; it remains allocated after first use to ensure lock-free lifetime. Normal audio processing is not duplicated. Release review and long analysis buffers after learning. Share immutable FFT plans. Keep main/aux activity and output peak meters active when the editor is closed; skip visual-only envelope and FFT capture unless analysis or source tracking needs it. No allocation in the sample loop.
- Learned dynamic focus proposal is 75% of the earlier pre-R094 proposal, subject to existing shared budget and thresholds. No below-threshold persistent cut; explicit Fixed Cut and internal EQ remain available.

## UI

Separate focus and amplitude scale labels, round the lower spectrum edge and shape the porcelain footer, continuous shared surfaces around adjacent lower controls. Preserve bold face, preset controls, artwork and theme. Geometry tests, not native screenshots.

## Measurements

Standalone 12-engine 48 kHz stereo, 2 seconds, blocks of 256, seven mixed peak/band instances, one internal full spectral instance, three external spectral instances, one conventional instance. Same input and parameters. Matched GCC -O3 runs: R095 4.15932 s / R096 2.95612 s with warmth 50% and Lift 40%; R095 3.07272 s / R096 2.14251 s with both off. These are host-independent wall-clock measurements, not DAW CPU readings. Vary with CPU and compiler. Four steady-state configurations matched byte-for-byte against baseline; scalar fallback also matched. The disconnected bank reinitializes on reconnect, so exact equivalence is not asserted for that particular transition. Native Windows/macOS builds and full historical suite not run. Targeted tests include R056, R057, R082, R084, R091, R093, R094, telemetry and UI contract; new dormant external/telemetry tests, GCC/Clang and SSE fallback.

Measured fixed-size objects on local x86-64: Engine 314936 -> 302312 bytes, analysis core 118264 -> 111952, telemetry 886608 -> 788288, unused audit 315040 -> 0 (plus pointer overhead). Combined approximately 432 kB (422 KiB) less fixed storage per unauditioned instance, excluding framework overhead and allocator effects. Long FFT workspace 655400 -> 524320 bytes when allocated; old retained long FFT and review storage is now released at end of learning. Not a measured total process working set.

Reproduce with `g++ -std=c++17 -O3 Tools/BenchR096.cpp -o bench_r096` from plugin directory; run `./bench_r096` or `./bench_r096 --extras-off`. To compare an old source, copy the diagnostic to its Tools directory and compile with identical flags. No runtime performance thresholds are imposed on the regression suite.
