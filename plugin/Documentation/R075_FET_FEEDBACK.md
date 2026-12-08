# R075 — round 1 of 10, FET emulation
Base: R074 atop exact gluey 703f60898700739185a28f5d644dcc475caa4f4e.

Partial feedback senses preceding gain, with analytic inverse of the public soft knee to preserve static threshold, ratio and range. Gain history controls release, with bounded loop gain. The existing FET coloration stage is unchanged; further sonic comparison and calibration are pending. Conventional internal only; external/spectral routes remain unchanged. No new parameter IDs or latency.

Tests: r070, r071, r073, r074, r075 compiled with g++ -O2 -std=c++17 and passed. R070 output review accepted 11/11 styles on captured phrases. R075 checks equilibrium across ratios 1–20, knees 0–24 dB, ranges 0–64 dB; rendered static response, stereo link, external isolation and short vs long recovery at 44.1/48/96/192 kHz. After 80 ms, approximately 42.5% vs 69.4% of initial GR remains. Native VST3 build and hardware-reference listening not performed.

Next round: VCA bus model; then optical, variable-mu, tape, parallel/upward, adaptive sidechain, comparative tests and integration review. Keep changes cumulative; deliver changed files only after final round.
