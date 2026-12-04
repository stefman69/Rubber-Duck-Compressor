# R029: narrow internal peak compression

Incremental GitHub source update against R028. Upload the extracted `plugin` directory to the existing repository root in a single commit. No workflows, graphics assets, plugin IDs, or parameter IDs change. Native Windows and macOS builds still need to run.

Internal Peaks uses 161 sixteenth-octave detector cells rather than 81 eighth-octave cells. Detector Q is 14, with two cascaded unity-peak bandpass stages. Local maxima alone trigger a cut; a three-point quadratic fit to reciprocal detector amplitude in log-frequency interpolates the frequency and amplitude of each maximum. A 12 ms center smoother, bounded interpolation inside each cell and the existing attack/release law avoid unbounded retuning. Neighboring cells are evidence of a peak, not automatically extra notches. Independent peaks can be compressed simultaneously. The internal audio filter is a fixed-pole-width notch/shelf blend (Q 18); its attenuation does not broaden as cut depth increases. This changes the internal DSP, not merely the graph. The graph receives actual interpolated center telemetry and uses the matching filter formula. R027 external spectral filter frequencies, coefficients, envelope, weight, and routing remain unchanged; external cells occupy every fourth telemetry index.

Range: a conservative static cascade bound sums the maximum small-signal loss per dB at the endpoints of consecutive actual center/midpoint intervals. This avoids expensive per-point logarithms and bounds the total internal filter cascade in the settled static case. This is not a limiter on the time-varying output after crossover summation, manual focus, mix, other bands, or makeup gain. The existing 90 parameters, full-range mode, automatic learning, and copy/paste protection remain. The automatic threshold learner has not been recalibrated in this revision. Manual focus retains its existing DSP.

## Comparison at 48 kHz

Screenshot-inspired synthetic fixture: crossovers 120/927/4000 Hz; band 2 threshold -39 dB, ratio 20:1, knee 6 dB, attack 38.3 ms, release 100 ms, range 103.9 dB. Input seven steady tones at 464/510/545/580/615/650/696 Hz, peak amplitude 0.45 at 580 Hz, all other amplitudes 0.003. Correlation measurement on last two seconds of 3 s render, relative to ratio=1 reference. Not measured from user's actual music.

| Hz | R028 dB | R029 dB |
|---|---:|---:|
|464|-15.7583|-0.0612|
|510|-25.5248|-0.1780|
|545|-19.0422|-1.3617|
|580|-17.1091|-15.8416|
|615|-15.7151|-0.3239|
|650|-15.0080|-0.2502|
|696|-15.3067|-0.0946|

New regression runs at 44.1/48/96/192 kHz, two independent peaks at 580/740 Hz, quiet neighbors, full-range mode and a genuinely inactive threshold. Existing R028 static range tests now read actual interpolated centers and use the internal response formula; the original tolerances remain. Existing R027 external/ordinary/manual tests remain unchanged.

CPU smoke benchmark (Linux GCC -O3, two seconds of deterministic stereo-identical broadband input, 48 kHz, -60 dB threshold, ratio 8:1, Range 13.4 dB): R029 ~0.305 s CPU wall time per second audio in 1-band mode and ~0.215 s in 4-band mode; R028 ~0.249/0.135 s in the same fixture. Timing is machine/load dependent, not a DAW CPU guarantee. Native real-music listening and multiple-instance stress remain required. Finite resolution, filter skirts, crossover bleed, modulation and closely spaced or unequal peaks can limit isolation. No added block/lookahead latency or audio-thread allocation.

## Final regression results

```text
Internal ctest changing into directory: /tmp/rd29/build
Test project /tmp/rd29/build
      Start  9: mb4_r013
      Start 18: mb4_r027
      Start  6: mb4_focus
      Start 17: mb4_r025
      Start 19: mb4_r028
 1/20 Test #18: mb4_r027 .........................   Passed   16.34 sec
      Start  7: mb4_r009
 2/20 Test #19: mb4_r028 .........................   Passed   23.40 sec
      Start  3: mb4_learn
 3/20 Test #17: mb4_r025 .........................   Passed   26.78 sec
      Start  4: mb4_r006
 4/20 Test  #7: mb4_r009 .........................   Passed   10.51 sec
      Start  1: mb4_dsp
 5/20 Test  #1: mb4_dsp ..........................   Passed    3.15 sec
      Start 20: mb4_r029
 6/20 Test  #4: mb4_r006 .........................   Passed    5.37 sec
      Start 15: mb4_r022
 7/20 Test  #3: mb4_learn ........................   Passed   10.20 sec
      Start 13: mb4_rounded_focus
 8/20 Test #20: mb4_r029 .........................   Passed    3.95 sec
      Start 12: mb4_flat_focus
 9/20 Test #12: mb4_flat_focus ...................   Passed    1.48 sec
      Start 16: mb4_r023
10/20 Test #15: mb4_r022 .........................   Passed    4.00 sec
      Start 11: mb4_r019
11/20 Test #16: mb4_r023 .........................   Passed    1.20 sec
      Start 14: mb4_r021
12/20 Test #14: mb4_r021 .........................   Passed    0.49 sec
      Start  8: mb4_auto
13/20 Test  #8: mb4_auto .........................   Passed    0.37 sec
      Start  2: mb4_telemetry
14/20 Test  #2: mb4_telemetry ....................   Passed    0.44 sec
      Start  5: mb4_ui_contract
15/20 Test  #5: mb4_ui_contract ..................   Passed    0.02 sec
      Start 10: mb4_brand
16/20 Test #10: mb4_brand ........................   Passed    0.02 sec
17/20 Test #13: mb4_rounded_focus ................   Passed    4.39 sec
18/20 Test #11: mb4_r019 .........................   Passed    2.49 sec
19/20 Test  #9: mb4_r013 .........................   Passed   39.53 sec
20/20 Test  #6: mb4_focus ........................   Passed   42.90 sec

100% tests passed, 0 tests failed out of 20

Total Test time (real) =  42.91 sec
test_native_write_contract (__main__.Tests.test_native_write_contract) ... ok
test_no_old_revision_lookup (__main__.Tests.test_no_old_revision_lookup) ... ok
test_staging_and_registration (__main__.Tests.test_staging_and_registration) ... ok

----------------------------------------------------------------------
Ran 3 tests in 0.033s

OK
.
----------------------------------------------------------------------
Ran 1 test in 0.001s

OK
```
