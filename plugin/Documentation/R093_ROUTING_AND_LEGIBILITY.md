# R093 — conventional defaults, explicit relearning, spectral artifact mitigation, larger text

Base: gluey commit 3297f7bdb638c8e1da0a02c15f74d9c84bcff7ee (R092). The modified original files were matched to Git blob IDs and the R092 distribution manifest was verified. Apply this changed-files-only archive over R092.

## Routing and automation

- New instances and explicitly selected emulations default to conventional band compression. Adaptive no longer uses narrow-detector calibration for conventional compression. Named model detector and gain-control character are retained, as are R092 intensity targets. Both limiters and combined Upward remain conventional. External sidechain defaults to conventional band ducking, without automatically layering a narrow focus cut; select spectral sidechain to opt in to frequency-local processing and its automatic focus analysis.
- Peak compression remains an explicit per-band option, calibrated against the narrow detector where applicable. Explicitly selecting peak mode permits comparisons across intensity selections without silently resetting that route. Selecting an emulation restores the conventional default. Prior sessions restore their stored parameter values; simply loading a project does not force new settings.
- With Auto Apply enabled, reselecting or changing an intensity or emulation explicitly authorizes replacement of older manually edited learned parameters and cuts. A new pass is started/queued, and accepted recommendations replace earlier edits on participating bands. Manual edits made after the pass begins are protected. Manual Learn retains the previous explicit focus-preserving behavior. Master trim/mix, manual per-band makeup, output protection and oversampling remain user-controlled (limiter models retain their existing guard behavior). Existing parameter IDs and enum ranges are unchanged.

## Spectral processing

External peaking EQ formerly replaced direct-form recursive coefficients every 16 samples as cut depth changed. The new topology-preserving transform (TPT) state-variable bandpass subtraction implements the same steady-state peaking response, with a continuous 20 ms gain smoothing stage and smoothly varying damping. This retains the depth/bandwidth law rather than weakening the cut to hide artifacts. The internal peak bank's gain smoothing is 3 ms rather than 1 ms. No FFT latency or lookahead added. External spectral attack and release can be slower in practice because of smoothing. Extreme moving or rapidly modulated narrow cuts may still produce audible artifacts; no claim of distortion-free processing on real music. Manual/fixed focus processing is unchanged.

Controlled two-tone steady trigger, 48 kHz, 60 Hz target, 1777 Hz unrelated tone, threshold -65 dB, ratio 20:1, range 60 dB, attack 0.1 ms, release 5 ms:

| Metric | R092 | R093 |
| --- | ---: | ---: |
| 60 Hz attenuation | -35.94 dB | -35.93 dB |
| 1777 Hz attenuation | -0.014 dB | -0.015 dB |
| Residual energy relative to input energy (excluding the two fitted tones) | -48.01 dB | -52.77 dB |

New regression tests measure residual energy and preserve deep attenuation at 60, 85 and 500 Hz, at 44.1, 48, 96 and 192 kHz. This is an objective synthetic test, not a listening evaluation. The revised response is still frequency-selective; nearby frequencies may be altered by the filter's shoulders.

## Interface

Logical text sizes are larger at every editor scale: most custom captions start 26% larger, fitted to the available width and height with iPlug2's text-measurement API. Knob labels/values are 15/16 in 1–3-band layouts and 14/15 in 4-band layouts (formerly 12/13 and 10/11); master/secondary controls use 16/16. Long four-band labels have compact abbreviations. Existing visual geometry, art and tile backgrounds retained. Mock tests cover text fit at 50%, 75%, 100% and 125%, not actual Windows glyph rasterization or FL Studio window behavior.

## Verification

The GCC editor contract, 65-case real analysis-to-application matrix, all 55 sustained-harmonic intensity cases plus 15 quieter-input cases, and five manually chosen FET peak intensity cases passed. A pre-existing manual ratio edit and frequency cut were explicitly overwritten after a new intensity selection. Targeted GCC DSP suites r027/r028/r029/r031/r035/r040/r045/r053/r054/r057/r059/r060/r061/r062/r082/r084/r091/r093 passed; the new test was rerun after the final per-band metering calculation cleanup. The editor and new spectral tests also passed with Clang before that equivalent metering cleanup. The complete historical suite and native VST3 builds have not been rerun. Actual FL Studio and Waveform listening/visual checks remain required.
