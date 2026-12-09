# R092 — Rendered intensity correction

Base: gluey commit dac36c4c8c23ce303ec0c585c8f9ea0d09c571e1 (R091 plus both hotfixes).

The limiter calibration reused the old reduced target even at maximum strength. Both limiters now use measured peak/body references and explicit five-rank targets; maximum targets are 30 dB on loud windows and at least 22 dB at the measured body, subject to parameter bounds. The limiter guard and its algorithm are unchanged. Upward learning previously deliberately set ratio to 1:1 and range to zero. It now combines learned downward control with adaptive time-domain Lift; manual pure upward remains available via ratio 1 or range 0. No additional saved parameter or latency. VCA and Parallel have wider strength separation, including a 94% wet floor for Heavy Parallel. No changes to spectral processing, sidechain calibration, the graph, native validation or artwork.

The new editor integration fixture is a sustained twelve-harmonic vibrato phrase with a quiet bass component. It exercises actual analysis samples, narrow-detector telemetry, instrument hint, selection, output review, host-mock writes and re-rendering from applied parameters. Master trim is +21.7 dB and first-band makeup +2 dB, matching the reported conditions. Pre-master-trim energy is measured from Engine::compressionSignal, the graph tap; the final peak guard is not included in those measurements. There are 55 normal-level cases, plus 15 cases at -18.06 dB input for the two limiters and Upward. Each adjacent rank must produce >0.5 dB more RMS attenuation and Heavy >10 dB on this fixture. Weak can show slight net boost from the deliberately retained manual makeup gain. These are synthetic tests, not the user's original recording or a subjective listening test.

Results on normal input, signed net pre-trim RMS change (dB):

| Style | Weak | Light | Moderate | Aggressive | Heavy |
|---|---:|---:|---:|---:|---:|
| Sample-peak limiter | +1.28 | -0.35 | -5.46 | -13.72 | -25.71 |
| True-peak limiter | +1.28 | -0.35 | -5.46 | -13.72 | -25.71 |
| Upward | -0.51 | -1.60 | -4.61 | -9.60 | -17.60 |
| VCA | +1.88 | +1.15 | -0.98 | -5.32 | -12.88 |
| Parallel | +0.20 | -0.66 | -2.91 | -8.26 | -17.56 |

All 70 new editor cases passed with GCC in targeted runs. R080, R081, R088, and R091 DSP suites passed. The editor contract and R091/R092 rendered signal suite also passed with Clang. The complete portable build attempt exceeded the execution limit; the full historical suite and native VST3 build remain unverified for R092. The output-review fallback and manual edit protection remain in force. Real-world results depend on audio and manual settings; neither the graph nor the tests are artificially scaled to show more bubbles.
