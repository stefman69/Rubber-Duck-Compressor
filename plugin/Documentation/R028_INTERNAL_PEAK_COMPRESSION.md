# R028: internal peak compression

Upload the entire extracted plugin folder to the root of the existing GitHub repository in one commit. This is an incremental tracked-source update against R027, not a standalone package. No GitHub workflow, resource art, or plugin IDs have been changed.

- Internal Band (detector ID 0) is now labeled Internal Peaks. Its ordinary threshold, ratio, attack, release, knee, Range and wet/dry controls govern local frequency attenuation derived from the main input. The external Spectral SC preference is not consulted in this mode. Internal Full Range (ID 1) remains the existing scalar whole-band compressor triggered by the full main signal. Existing projects selecting ID 0 intentionally receive the new behavior; use ID 1 for conventional full-input-triggered compression. Parameter count remains 90.
- Internal has an independent 81-cell eighth-octave detector/EQ bank; external retains 41 quarter-octave cells, its original detector/weighting/cut behavior and its toggle. Internal uses a one-ms control period, skips unneeded detector neighborhoods and disables processing when ratio is unity or Range is zero. No audio-thread allocation or added block latency. Both banks share the wet/dry and manual focus stages but never share detector histories. The graph consumes the combined frequency-dependent gain telemetry. The existing copy/restore protection and auto-learning remain in place; internal learning still uses its existing band-level threshold calibration, which may require tuning for complex spectra.
- Internal Range now limits the combined static peaking-filter cascade, using a conservative response bound over adjacent frequency intervals and a single-pass scale rather than limiting each cell independently. It is not a hard ceiling on the final time-varying output after crossover summation, other bands, manual focus, mix and makeup gain. External R027 per-cell Range remains unchanged. Frequency separation is finite, filters have skirts and crossover overlap can reduce the measured depth; this is a dynamic EQ approximation, not a brick-wall frequency-domain limiter. Threshold is the local detector trigger, not a hard output ceiling; finite ratio, knee and attack/release remain effective.
- Synthetic four-band test: 120/1049/2200 Hz crossovers; 250/500/800/3000 Hz input amplitudes 0.012/0.45/0.015/0.012; ordinary threshold -30 dB, ratio 8:1, knee 0, range 24, attack 5 ms, release 80 ms. At 48 kHz final internal peak mode attenuated 0.42/17.08/0.99/0.001 dB respectively; full-range mode 16.13/16.06/9.51/0.11 dB. Threshold -12 dB yielded 3.51 dB at 500 Hz. Range 13.4 yielded 10.28 dB actual attenuation at 500 Hz; dense-grid static cascade limit tests passed. Manual focus adds 12 dB independently; external input unused in internal mode. Verified across 44.1/48/96/192 kHz; off-grid 570 Hz, ratio/range/bypass/mix/master gates and full-range manual focus tested. R027 regression verifies the unchanged external modes and manual focus. Original conventional internal threshold test explicitly selects Internal Full Range in R028. Existing DSP tests retain assertions; five simultaneous Engine fixtures moved to heap to keep 512 KiB stack testing with larger detector state.
- CPU smoke benchmark (Linux GCC -O3, one second stereo-identical synthetic broadband input, 48 kHz, threshold -60 dB, 8:1, Range 13.4, all bands enabled): 1-band internal peak ~0.19 s, 4-band internal peak ~0.10 s, versus 4-band conventional ~0.016 s and spectral external ~0.048 s. Not a DAW performance guarantee. Multi-instance CPU use, dense real music, native Windows/macOS builds, editor, and real host playback remain to be verified.

## Final R028 local test output
internal peaks 250/500/800/3000 -0.419151 -17.1213 -0.986053 -0.00090827 dB
internal full -16.1334 -16.0597 -9.51595 -0.109416 dB
raised threshold -0.0443023 -3.6383 -0.0794927 -0.00016936 dB
stacked manual -0.0498594 -12.0001 -0.116734 -0.00322465 dB
off-grid 570 -0.280619 -15.1185 -1.95549 -0.00118784 dB
internal peaks 250/500/800/3000 -0.41896 -17.0752 -0.988745 -0.00091527 dB
internal full -16.1333 -16.0576 -9.51393 -0.110336 dB
raised threshold -0.0418484 -3.50684 -0.0767747 -4.50846e-05 dB
stacked manual -0.0498786 -11.9999 -0.116803 -0.00322873 dB
off-grid 570 -0.280647 -15.1163 -1.95679 -0.00121854 dB
range-limited internal -0.0396549 -2.41306 -0.0770055 -4.47942e-05 dB
range-limited internal -0.0811684 -4.7752 -0.163462 -0.000107988 dB
range-limited internal -0.197447 -10.2844 -0.430572 -0.000340076 dB
range-limited internal -0.41896 -17.0752 -0.988745 -0.00091527 dB
internal peaks 250/500/800/3000 -0.419152 -17.0534 -0.992087 -0.000970231 dB
internal full -16.1317 -16.0494 -9.50547 -0.114155 dB
raised threshold -0.0422426 -3.52416 -0.0783879 -5.03037e-05 dB
stacked manual -0.0499044 -11.9999 -0.117017 -0.00329603 dB
off-grid 570 -0.280023 -15.107 -1.96013 -0.00128353 dB
internal peaks 250/500/800/3000 -0.419236 -17.0454 -0.993288 -0.000986571 dB
internal full -16.1312 -16.0473 -9.50346 -0.115134 dB
raised threshold -0.0423917 -3.5311 -0.0790949 -5.19106e-05 dB
stacked manual -0.0499084 -12 -0.117069 -0.00331354 dB
off-grid 570 -0.279817 -15.1047 -1.96119 -0.00130187 dB
PASS R028 within-band internal peak suppression and combined range / bypass / mix / focus contracts

## All C++ suites
Internal ctest changing into directory: /tmp/rd28/build
Test project /tmp/rd28/build
      Start  6: mb4_focus
      Start  9: mb4_r013
      Start 18: mb4_r027
      Start 17: mb4_r025
      Start  7: mb4_r009
 1/19 Test  #7: mb4_r009 .........................   Passed   10.54 sec
      Start 19: mb4_r028
 2/19 Test #17: mb4_r025 .........................   Passed   14.30 sec
      Start  3: mb4_learn
 3/19 Test #18: mb4_r027 .........................   Passed   15.98 sec
      Start  1: mb4_dsp
 4/19 Test  #1: mb4_dsp ..........................   Passed    2.90 sec
      Start  4: mb4_r006
 5/19 Test #19: mb4_r028 .........................   Passed    8.80 sec
      Start 15: mb4_r022
 6/19 Test  #3: mb4_learn ........................   Passed    5.34 sec
      Start 13: mb4_rounded_focus
 7/19 Test  #9: mb4_r013 .........................   Passed   20.52 sec
      Start 12: mb4_flat_focus
 8/19 Test #15: mb4_r022 .........................   Passed    1.75 sec
      Start 11: mb4_r019
 9/19 Test  #4: mb4_r006 .........................   Passed    2.40 sec
      Start 16: mb4_r023
10/19 Test #13: mb4_rounded_focus ................   Passed    2.10 sec
      Start  8: mb4_auto
11/19 Test #12: mb4_flat_focus ...................   Passed    1.60 sec
      Start 14: mb4_r021
12/19 Test  #8: mb4_auto .........................   Passed    0.41 sec
      Start  2: mb4_telemetry
13/19 Test #11: mb4_r019 .........................   Passed    1.23 sec
      Start  5: mb4_ui_contract
14/19 Test  #5: mb4_ui_contract ..................   Passed    0.02 sec
      Start 10: mb4_brand
15/19 Test #10: mb4_brand ........................   Passed    0.03 sec
16/19 Test #16: mb4_r023 .........................   Passed    1.24 sec
17/19 Test #14: mb4_r021 .........................   Passed    0.41 sec
18/19 Test  #2: mb4_telemetry ....................   Passed    0.39 sec
19/19 Test  #6: mb4_focus ........................   Passed   23.49 sec

100% tests passed, 0 tests failed out of 19

Total Test time (real) =  23.49 sec

## Python packaging and mouse tests
test_native_write_contract (__main__.Tests.test_native_write_contract) ... ok
test_no_old_revision_lookup (__main__.Tests.test_no_old_revision_lookup) ... ok
test_staging_and_registration (__main__.Tests.test_staging_and_registration) ... ok

----------------------------------------------------------------------
Ran 3 tests in 0.008s

OK
.
----------------------------------------------------------------------
Ran 1 test in 0.001s

OK

## Verified R027 Git blob SHA-1 baseline
caaec61cb7a2247b7b2937a82c088b3cf9186771  plugin/CMakeLists.txt
9ea821d09ef95a7ee4c5ba1a471e519bc2a00764  plugin/config.h
223d52696be9db3efe564525cec257351e5d6779  plugin/Tests/test.cpp
7b985c86ef6d584e4b3fc1ca2a24470896f20f86  plugin/Tests/r027.cpp
f1a9d818a220983847c4437a1c512208d93bb90d  plugin/Tests/ui_contract.cpp
a5b9b0099b0e96d725c4f0d88256aef32024bf50  plugin/DSP/Spectral.h
48bdab86f390afc4aa6d2f6d2cb63983737a06dc  plugin/DSP/Engine.h
4f6c3a324ec8cdb27c9cf73f4f14ca95174887bb  plugin/BUILD.py
5033e51f748579239be8afde963e242dfc25e04d  plugin/MB4Dynamics.cpp
b37432fdcb4dd581ccbdddf969a2721f6fc16452  plugin/UI/Editor.h
